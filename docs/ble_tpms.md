# Bluetooth tire sensors (Hyphoon M11-4)

The van's four valve-cap tire sensors broadcast Bluetooth LE advertisements.
No pairing or connection is needed: any BLE observer can read them. This page
records the format, decoded on 2026-12-15 by capturing the sensors with the
scanner's own radio while the Hyphoon app showed the same readings.

## Radio

- Legacy (Bluetooth 4) advertisements, public address. The ID the app shows
  (for example `AA:75:00`) is the first three bytes of the sensor's address.
- The ESP32-P4 has no radio; its ESP32-C6 companion does. Arduino-ESP32 3.3.x
  builds the P4 with NimBLE over ESP-Hosted, so `BLEDevice`/`BLEScan` work
  as-is (tested with an active scan, 100 ms interval, 99 ms window).
- A parked sensor is quiet. It transmits for a while after the pressure
  changes or the wheel turns, then again only occasionally.
- Range is short: from indoors the scanner heard one wheel at about -97 dBm
  and missed the other three; a Bluetooth 4.0 USB dongle at the same spot heard
  none. Inside the van the scanner will be a few metres from each wheel.

| Wheel | App ID |
|---|---|
| Front left | 96:79:00 |
| Front right | FB:7B:00 |
| Rear left | F0:79:00 |
| Rear right | AA:75:00 |

## Advertisement

```
02 01 06                      flags
03 03 B0 FB                   16-bit service UUID 0xFBB0
12 FF AC 00 d0 d1 d2 d3 d4 d5 d6 d7 d8 a5 a4 a3 a2 a1 a0
                              manufacturer data, company id 0x00AC
```

`a5..a0` is the sensor's own address, reversed.

| Byte | Meaning | Decode | Evidence (app reading) |
|---|---|---|---|
| d0 | temperature | `d0 - 154` °C | `AD` 19 °C, `AE` 20 °C |
| d1 | pressure (gauge) | `d1 * 0.4563` psi (about 3.146 kPa per count); `00` means no pressure | `00` 0.0, `57` 39.7, `59` 40.6 psi |
| d2 | battery | `d2 / 100 + 2.21` V | `4A` 2.95 V, `4B` 2.96 V |
| d3 | pressure trend | `00` steady, `01` falling, `02` rising | `00` on parked sensors at 37 and 41 psi; `01` while air was let out (37.4 psi, then 0) |
| d4 | unknown, constant `15` | | |
| d5, d6 | constant `00 FF` | | |
| d7 | transmit reason | `03` periodic, `04` falling, `05`/`06` rising or changed | |
| d8 | constant `0A` | | |

The pressure scale is fitted from readings between 0 and 41 psi on one
sensor; confirm it across all four wheels (36 to 44 psi) before trusting it
for alerts.

## The app's "adjusted" pressure

The app corrects each reading to 20 °C using absolute pressure:

```
adjusted = (psi + 14.7) * 293.15 / (temperature_C + 273.15) - 14.7
```

This reproduces the app exactly (40.6 psi at 19 °C -> 40.8; 35.1 -> 35.3).

## In the scanner

`39_tpms.ino` starts listening 20 s after boot: passive scans in 30 s rounds,
window 30 ms of every 100 ms so Wi-Fi keeps most of the shared radio. Every
sensor in this format is kept (newest 8), and a wheel takes readings from the
sensor whose ID matches the one saved for it (Preferences namespace `tpms`,
keys `FL` `FR` `RL` `RR`). An ID is any 1 to 6 leading bytes of the address,
so the app's three-byte ID is enough.

- Scanner screen: Sensors > Wheels > Tire sensors. Pick a wheel, then tap a
  sensor heard nearby or type the ID. A sensor already on another wheel moves.
  Changes are locked while moving.
- Web app: System > Tire sensors. `GET /api/tpms` returns the wheels and the
  sensors heard nearby; `POST /api/tpms/config` with `fl` `fr` `rl` `rr`
  saves all four (empty clears one).
- Each tire is compared with the one across its axle after the 20 °C
  correction: 3 psi below is Check, 6 psi below or 0 psi is Low.
