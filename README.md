# LOCCA

**Smart RFID locks for lockers and hidden compartments, with a cloud management platform.**

*Dolaplar ve gizli bölmeler için akıllı RFID kilitler ve bulut yönetim platformu.* ([Türkçe](#türkçe))

LOCCA is an early-stage hardware startup from Kayseri, Türkiye. We build a
family of locker locks and one platform to manage them: who can open which
lock, from a card or a phone, and what happened when.

This repository is the public home of the project. It holds the parts we
release as open source. The product source code stays private.

## The product

- **Smart lock:** opens with an RFID card or from the mobile app, connected to the cloud.
- **Classic lock:** standalone RFID lock, no network needed.
- **Mobile app:** open locks, manage cards and users, see lock status.
- **Management platform:** one place to manage all locks and users.

**Status:** working prototypes, tested on our own devices. No customer
deployments yet.

## Open source in this repository

| Path | What it is |
|---|---|
| [tools/rc522-diagnostic](tools/rc522-diagnostic) | Step-by-step diagnostic for MFRC522 / mini RC522 modules on ESP32-C3, with our field notes on wiring, gain and silent resets. |

More tools will follow.

## License

The code in this repository is released under the [MIT License](LICENSE).

---

## Türkçe

LOCCA, Kayseri'den erken aşama bir donanım girişimi. Dolap kilitlerinden oluşan
bir ürün ailesi ve bunları yöneten tek bir platform geliştiriyoruz: hangi
kilidi kimin açabileceği (kartla ya da telefonla) ve ne zaman ne olduğu.

Bu repo projenin herkese açık yüzü: açık kaynak olarak yayınladığımız parçalar
burada. Ürünün kaynak kodu gizli.

- **Akıllı kilit:** RFID kartla ya da mobil uygulamadan açılır, buluta bağlı.
- **Klasik kilit:** ağ gerektirmeyen, tek başına çalışan RFID kilit.
- **Mobil uygulama:** kilit açma, kart ve kullanıcı yönetimi, kilit durumu.
- **Yönetim platformu:** tüm kilitleri ve kullanıcıları tek yerden yönetme.

**Durum:** kendi cihazlarımızda test edilen, çalışan prototipler. Henüz müşteri
kurulumu yok.

**Açık kaynak:** [tools/rc522-diagnostic](tools/rc522-diagnostic): ESP32-C3
üzerinde MFRC522 / mini RC522 modülleri için adım adım teşhis aracı ve saha
notlarımız.
