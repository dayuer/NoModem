# ble_thermometer

Reads Xiaomi LYWSD03MMC Bluetooth thermometers (the small square one) with any ESP32-S3 board, and prints temperature,
humidity and battery voltage about every 40 seconds. It uses the chip's normal Bluetooth, none of NoModem's radio code.

- **Original firmware:** the board connects for a moment and takes one reading. No key, no pairing.
- **Community firmware** (pvvx, atc1441 formats): read from the advertisement, without connecting.

```sh
cd apps/ble_thermometer
idf.py set-target esp32s3
idf.py build flash monitor
```

A thermometer takes one connection at a time: close the Mi Home app's page for it first.

The data formats are checked on a PC with `tests/decode_test.c` (the command is in its first line).
