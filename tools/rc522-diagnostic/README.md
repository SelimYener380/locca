# RC522 diagnostic for ESP32-C3

A single-file PlatformIO sketch that tells you **why** an MFRC522 / mini RC522
module is not answering, step by step. It talks to the chip with raw register
reads and writes (no RFID library), so every step is visible in the log.

We wrote it while bringing up mini RC522 modules, after an RFID library only
reported "init failed".

## What it checks

| Step | What it does | What it tells you |
|---|---|---|
| 1 | MISO pull test: reads MISO with pull-up and pull-down, with CS high and CS low | Whether the module drives MISO at all |
| 2 | Optional RST pulse (1 ms low, 50 ms wait) | Only if `PIN_RST` is a GPIO |
| 3 | Reads `VersionReg` 3 times at 100 kHz, 1 MHz and 4 MHz | Chip type, or "no answer" (0x00 / 0xFF) |
| 4 | ISO14443A init, antenna on | Whether register writes stick |
| loop | Card UID reads + health line every 2 s | Read reliability, silent chip resets |

If step 3 fails, the sketch retries every 3 s, so you can fix a wire and watch
it turn into a PASS live.

## Build and run

```sh
pio run -t upload
pio device monitor
```

Default pins (change them at the top of `src/main.cpp`):

| Module | ESP32-C3 |
|---|---|
| SDA / NSS | IO10 |
| SCK | IO7 |
| MOSI | IO6 |
| MISO | IO5 |
| RST | 3V3 (`PIN_RST = -1`) or a GPIO |
| VCC | 3V3 (not 5 V) |
| IRQ | not connected |

Output goes to both native USB CDC and UART0 at 115200 baud.

## Reading the result

`VersionReg` values:

| Value | Meaning |
|---|---|
| 0x91 / 0x92 | Genuine MFRC522 v1.0 / v2.0 |
| 0x88 | FM17522 clone |
| 0x82 | Clone, seen on our mini RC522 modules (works fine) |
| 0x12 | Counterfeit chip |
| 0x00 / 0xFF | No SPI answer |

## What we learned (field notes)

These are observations from our own boards and modules, not universal rules.

- **Loose jumper wires caused every one of our bench failures.** The symptom was
  `VersionReg = 0x00` at all speeds. After reseating the wires, the same module
  passed on every reset.
- **MISO pull test patterns we saw.** Healthy: `CS=1 1/0`, `CS=0 1/1`.
  With a loose SCK/MOSI contact: `CS=0 0/0`. With the module not driving MISO
  at all: `CS=0 1/0` (floating).
- **RST tied to 3V3 works.** On our modules, RST did not need a GPIO; with
  firmly seated wires the chip answered after cold power-up and after
  repeated ESP resets.
- **Receiver gain.** At 48 dB (`RFCfgReg = 0x70`) about 45% of polls ended
  early on noise with no card present. At 33 dB (`0x40`) the noise was almost
  gone and cards still read. We did not measure read range.
  Gain codes (type the digit in the monitor): `4` = 33 dB, `5` = 38 dB,
  `6` = 43 dB, `7` = 48 dB (`0`–`3` = 18/23 dB).
- **Silent chip reset.** If `TxControlReg` loses its antenna bits (reads 0x80),
  the chip has reset itself; the sketch re-inits it. We triggered this by
  touching the module with a multimeter probe.
- **Watch the wiring before power-up.** A module that was once powered with
  SCK and MISO swapped never answered again (suspected damage, not proven).

## License

MIT, see [LICENSE](../../LICENSE).
