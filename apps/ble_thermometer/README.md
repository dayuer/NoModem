# ble_thermometer

Lists the Bluetooth LE devices around an ESP32-S3 board with their maker and kind, those of Xiaomi and its partner brands
apart, and reads Xiaomi LYWSD03MMC thermometers (the small square one): temperature, humidity and battery voltage. It uses the chip's normal Bluetooth, none of NoModem's radio code.

- **The list** comes from advertisements alone; the board connects to LYWSD03MMC thermometers only. Phones change their
  address every few minutes and then count as new. Apple's device kinds are known from research, not from Apple.
- **Bluetooth Mesh** devices are marked. Their packets are encrypted and name no maker, so a mesh lamp counts as Xiaomi only
  if it also sends Xiaomi's own data or has an address of theirs. A mesh message may have been passed on by another device.
- It listens nearly all the time and reads the thermometers every three minutes.
- **Original firmware:** the board connects for a moment and takes one reading. No key, no pairing.
- **Community firmware** (pvvx, atc1441 formats): read from the advertisement, without connecting.

```sh
cd apps/ble_thermometer
idf.py set-target esp32s3
idf.py build flash monitor
```

A thermometer takes one connection at a time: close the Mi Home app's page for it first.

The number tables in `main/id_tables.h` are made by `tools/make_tables.py`. The data formats and the recognition are checked on a PC with `tests/decode_test.c` (the command is in its first line).
