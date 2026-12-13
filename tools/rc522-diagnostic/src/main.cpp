// RC522 diagnostic - ESP32-C3 (Arduino framework)
//
// Finds out WHY an MFRC522 / mini RC522 module does not answer, step by step.
// No RFID library: raw MFRC522 register access, so every step is visible.
//
// Wiring (change the pin constants below for your board):
//   module SDA/NSS -> IO10     module SCK  -> IO7
//   module MOSI    -> IO6      module MISO -> IO5
//   module RST     -> 3V3 (PIN_RST = -1) or a GPIO (set PIN_RST)
//   module VCC     -> 3V3 (NOT 5V)        module GND -> GND
//   module IRQ     -> not connected
//
// Every report line starts with "RC522>". After a PASS the loop prints card
// UIDs and a health line every 2 s. Type a digit 0-7 in the serial monitor to
// change the receiver gain (RFCfgReg = digit << 4), see README.md.

#include <Arduino.h>
#include <SPI.h>

static const int PIN_CS = 10;
static const int PIN_SCK = 7;
static const int PIN_MOSI = 6;
static const int PIN_MISO = 5;
static const int PIN_RST = -1;  // -1 = module RST tied to 3V3; otherwise the GPIO driving RST

// MFRC522 registers
enum : uint8_t {
  CommandReg = 0x01, ComIrqReg = 0x04, ErrorReg = 0x06, Status2Reg = 0x08,
  FIFODataReg = 0x09, FIFOLevelReg = 0x0A, ControlReg = 0x0C,
  BitFramingReg = 0x0D, CollReg = 0x0E, ModeReg = 0x11, TxModeReg = 0x12,
  RxModeReg = 0x13, TxControlReg = 0x14, TxASKReg = 0x15, RFCfgReg = 0x26,
  TModeReg = 0x2A, TPrescalerReg = 0x2B, TReloadRegH = 0x2C,
  TReloadRegL = 0x2D, VersionReg = 0x37,
};
enum : uint8_t { CMD_Idle = 0x00, CMD_Transceive = 0x0C, CMD_SoftReset = 0x0F };

static uint32_t g_spiHz = 1000000;
static uint8_t g_lastErr = 0, g_lastIrq = 0;
static int g_oN = -9; static uint8_t g_oIrq = 0, g_oBits = 0, g_oB0 = 0, g_oB1 = 0;
static uint32_t g_cTimeout = 0, g_cErr = 0, g_cColl = 0, g_cAtqa = 0, g_cUid = 0, g_cBad = 0;

// ---- output to both native USB CDC and UART0 ----
static void out(const char *fmt, ...) {
  char buf[200];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  Serial.print(buf);
  Serial0.print(buf);
}

// ---- register access ----
static uint8_t rd(uint8_t reg) {
  SPI.beginTransaction(SPISettings(g_spiHz, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_CS, LOW);
  SPI.transfer(0x80 | ((reg << 1) & 0x7E));
  uint8_t v = SPI.transfer(0x00);
  digitalWrite(PIN_CS, HIGH);
  SPI.endTransaction();
  return v;
}

static void wr(uint8_t reg, uint8_t val) {
  SPI.beginTransaction(SPISettings(g_spiHz, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_CS, LOW);
  SPI.transfer((reg << 1) & 0x7E);
  SPI.transfer(val);
  digitalWrite(PIN_CS, HIGH);
  SPI.endTransaction();
}

static void setBits(uint8_t reg, uint8_t m) { wr(reg, rd(reg) | m); }
static void clrBits(uint8_t reg, uint8_t m) { wr(reg, rd(reg) & ~m); }

static const char *versionName(uint8_t v) {
  switch (v) {
    case 0x91: return "MFRC522 v1.0 (genuine)";
    case 0x92: return "MFRC522 v2.0 (genuine)";
    case 0x88: return "FM17522 clone";
    case 0x82: return "clone (seen on mini RC522 modules)";
    case 0x12: return "counterfeit chip";
    case 0x00: return "NO ANSWER (MISO always 0)";
    case 0xFF: return "NO ANSWER (MISO always 1 / floating)";
    default: return "unknown";
  }
}

// ---- step 1: is MISO driven by the module at all? ----
static void misoPullTest() {
  SPI.end();  // release pins for GPIO test
  pinMode(PIN_CS, OUTPUT);
  int r[4];
  for (int cs = 1; cs >= 0; --cs) {
    digitalWrite(PIN_CS, cs ? HIGH : LOW);
    pinMode(PIN_MISO, INPUT_PULLUP);
    delayMicroseconds(200);
    r[(1 - cs) * 2 + 0] = digitalRead(PIN_MISO);
    pinMode(PIN_MISO, INPUT_PULLDOWN);
    delayMicroseconds(200);
    r[(1 - cs) * 2 + 1] = digitalRead(PIN_MISO);
  }
  digitalWrite(PIN_CS, HIGH);
  pinMode(PIN_MISO, INPUT);
  out("RC522> [1] MISO pull test: CS=1 up/down=%d/%d  CS=0 up/down=%d/%d\n",
      r[0], r[1], r[2], r[3]);
  out("RC522>     (1/0 = line floating. See README.md for the patterns we saw.)\n");
}

// ---- step 2: hardware reset (RST low 1 ms, wait 50 ms) ----
static void hardReset() {
  if (PIN_RST < 0) {
    out("RC522> [2] RST pin not used (assumed tied to 3V3)\n");
    return;
  }
  pinMode(PIN_RST, OUTPUT);
  digitalWrite(PIN_RST, LOW);
  delay(1);
  digitalWrite(PIN_RST, HIGH);
  delay(50);
  out("RC522> [2] RST pulse sent (IO%d: 1 ms LOW, 50 ms wait)\n", PIN_RST);
}

// ---- step 3: VersionReg at several SPI speeds ----
static uint8_t versionProbe() {
  const uint32_t speeds[] = {100000, 1000000, 4000000};
  uint8_t good = 0;
  for (uint32_t hz : speeds) {
    g_spiHz = hz;
    uint8_t a = rd(VersionReg), b = rd(VersionReg), c = rd(VersionReg);
    out("RC522> [3] VersionReg @%lu kHz: 0x%02X 0x%02X 0x%02X -> %s\n",
        (unsigned long)(hz / 1000), a, b, c, versionName(a));
    if (a == b && b == c && a != 0x00 && a != 0xFF && !good) good = a;
  }
  g_spiHz = 1000000;
  return good;
}

// ---- step 4: init for ISO14443A ----
static void pcdInit() {
  wr(CommandReg, CMD_SoftReset);
  uint32_t t0 = millis();
  while ((rd(CommandReg) & 0x10) && millis() - t0 < 100) delay(1);  // PowerDown bit
  wr(TxModeReg, 0x00);
  wr(RxModeReg, 0x00);
  wr(TModeReg, 0x80);      // timer auto
  wr(TPrescalerReg, 0xA9); // ~40 kHz tick
  wr(TReloadRegH, 0x03);   // 1000 ticks = 25 ms timeout
  wr(TReloadRegL, 0xE8);
  wr(TxASKReg, 0x40);      // 100% ASK
  wr(ModeReg, 0x3D);       // CRC preset 0x6363
  wr(RFCfgReg, 0x40);      // receiver gain 33 dB (48 dB was noisy on our mini modules)
  setBits(TxControlReg, 0x03);  // antenna on (TX1, TX2)
  out("RC522> [4] init: TxControl=0x%02X RFCfg=0x%02X TMode=0x%02X Mode=0x%02X\n",
      rd(TxControlReg), rd(RFCfgReg), rd(TModeReg), rd(ModeReg));
  if ((rd(TxControlReg) & 0x03) != 0x03)
    out("RC522> [4] WARNING: antenna did not turn on (register writes may not work)\n");
}

// returns number of bytes received, -1 timeout, -2 error, -3 collision
static int transceive(const uint8_t *tx, uint8_t txLen, uint8_t *rx,
                      uint8_t rxMax, uint8_t txLastBits, uint8_t *rxLastBits) {
  wr(CommandReg, CMD_Idle);
  wr(ComIrqReg, 0x7F);
  wr(FIFOLevelReg, 0x80);
  for (uint8_t i = 0; i < txLen; ++i) wr(FIFODataReg, tx[i]);
  wr(BitFramingReg, txLastBits);
  wr(CommandReg, CMD_Transceive);
  setBits(BitFramingReg, 0x80);  // StartSend
  uint32_t t0 = millis();
  uint8_t irq;
  for (;;) {
    irq = rd(ComIrqReg);
    g_lastIrq = irq;
    if (irq & 0x30) break;          // RxIRq | IdleIRq
    if (irq & 0x01) return -1;      // TimerIRq
    if (millis() - t0 > 40) return -1;
  }
  clrBits(BitFramingReg, 0x80);
  uint8_t err = rd(ErrorReg);
  g_lastErr = err;
  if (err & 0x13) return -2;        // BufferOvfl | ParityErr | ProtocolErr
  uint8_t n = rd(FIFOLevelReg);
  if (n > rxMax) n = rxMax;
  for (uint8_t i = 0; i < n; ++i) rx[i] = rd(FIFODataReg);
  if (rxLastBits) *rxLastBits = rd(ControlReg) & 0x07;
  if (err & 0x08) return -3;        // collision
  return n;
}

static bool readUid(uint8_t uid[4], uint16_t *atqa) {
  uint8_t buf[8], lastBits = 0;
  clrBits(CollReg, 0x80);
  uint8_t wupa = 0x52;
  int n = transceive(&wupa, 1, buf, sizeof(buf), 0x07, &lastBits);
  if (n == -1) { g_cTimeout++; return false; }
  if (n == -2) { g_cErr++; return false; }
  if (n == -3) { g_cColl++; return false; }
  if (n != 2 || lastBits != 0) {
    g_cBad++; g_oN = n; g_oIrq = g_lastIrq; g_oBits = lastBits;
    g_oB0 = n > 0 ? buf[0] : 0; g_oB1 = n > 1 ? buf[1] : 0;
    return false;
  }
  g_cAtqa++;
  *atqa = buf[0] | (buf[1] << 8);
  uint8_t anticoll[2] = {0x93, 0x20};
  n = transceive(anticoll, 2, buf, sizeof(buf), 0x00, &lastBits);
  if (n != 5) return false;
  if ((buf[0] ^ buf[1] ^ buf[2] ^ buf[3]) != buf[4]) return false;
  g_cUid++;
  memcpy(uid, buf, 4);
  return true;
}

static uint8_t g_version = 0;

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);  // never block when no USB host is listening
  Serial0.begin(115200);
  delay(1500);  // time to open the monitor
  out("\nRC522> ===== RC522 diagnostic (ESP32-C3) =====\n");
  out("RC522> pins: CS=IO%d SCK=IO%d MOSI=IO%d MISO=IO%d RST=IO%d\n",
      PIN_CS, PIN_SCK, PIN_MOSI, PIN_MISO, PIN_RST);

  pinMode(PIN_CS, OUTPUT);
  digitalWrite(PIN_CS, HIGH);
  misoPullTest();
  hardReset();
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, -1);
  g_version = versionProbe();
  if (!g_version) {
    out("RC522> RESULT: FAIL - module does not answer on SPI. Check wires and 3V3.\n");
    return;
  }
  pcdInit();
  out("RC522> RESULT: PASS - module answers (0x%02X). Hold a card near the antenna.\n",
      g_version);
}

void loop() {
  static uint32_t lastHealth = 0, lastCard = 0;
  static uint8_t lastUid[4] = {0};

  if (!g_version) {  // keep retrying so a fixed wire shows up live
    delay(3000);
    hardReset();
    g_version = versionProbe();
    if (g_version) {
      pcdInit();
      out("RC522> RESULT: PASS (on retry) - 0x%02X\n", g_version);
    }
    return;
  }

  while (Serial.available() || Serial0.available()) {
    int c = Serial.available() ? Serial.read() : Serial0.read();
    if (c >= '0' && c <= '7') {
      wr(RFCfgReg, (uint8_t)((c - '0') << 4));
      g_cTimeout = g_cErr = g_cColl = g_cAtqa = g_cUid = g_cBad = 0;
      out("RC522> GAIN: RFCfg=0x%02X, counters reset\n", rd(RFCfgReg));
    }
  }

  uint8_t uid[4];
  uint16_t atqa;
  if (readUid(uid, &atqa)) {
    if (memcmp(uid, lastUid, 4) != 0 || millis() - lastCard > 1500) {
      out("RC522> CARD UID=%02X:%02X:%02X:%02X ATQA=0x%04X\n", uid[0], uid[1],
          uid[2], uid[3], atqa);
      memcpy(lastUid, uid, 4);
    }
    lastCard = millis();
  }

  if (millis() - lastHealth > 2000) {
    lastHealth = millis();
    uint8_t v = rd(VersionReg);
    if (v == 0x00 || v == 0xFF) {
      out("RC522> WARNING: module went silent (VersionReg=0x%02X) -> RST pulse + re-init\n", v);
      hardReset();
      g_version = versionProbe();
      if (g_version) pcdInit();
      return;
    }
    if ((rd(TxControlReg) & 0x03) != 0x03) {
      out("RC522> WARNING: chip reset itself (antenna off) -> re-init\n");
      pcdInit();
    }
    out("RC522> health: VersionReg=0x%02X TxControl=0x%02X | polls: timeout=%lu err=%lu coll=%lu atqa=%lu uid=%lu other=%lu lastErr=0x%02X\n",
        v, rd(TxControlReg), (unsigned long)g_cTimeout, (unsigned long)g_cErr,
        (unsigned long)g_cColl, (unsigned long)g_cAtqa, (unsigned long)g_cUid,
        (unsigned long)g_cBad, g_lastErr);
    out("RC522>   last other: n=%d irq=0x%02X rxBits=%u b0=0x%02X b1=0x%02X | RFCfg=0x%02X\n",
        g_oN, g_oIrq, g_oBits, g_oB0, g_oB1, rd(RFCfgReg));
  }
  delay(100);
}
