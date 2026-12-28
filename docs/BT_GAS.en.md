# BT devices `dimes`, `mopeka`, `mopeka_std`, `senso4s`, `truma_lc`: gas level

[🇩🇪 Deutsch](BT_GAS.md) | [🇬🇧 English](BT_GAS.en.md)

The four devices `dimes`, `mopeka`, `mopeka_std` and `senso4s` read the advertisements of BLE gas level sensors **passively**: no connection, no connection slot, nothing is sent. Each device handles up to **8 sensors**
([BT_DEVICES.en.md](BT_DEVICES.en.md)).

> The decoders follow published protocol descriptions. On first use, compare the values with what is really in the bottle. The reading is not a safety device.

| Id | Sensors | RS485 |
|---|---|---|
| `dimes` | Rotarex DIMES / SRG WAVE | `Ca` 4 |
| `mopeka` | Mopeka Pro Check, Pro Plus, Pro-200, TD40/TD200, Pro Check Universal, Lippert BottleCheck | `Ca` 5 |
| `mopeka_std` | Mopeka Standard (Std Check, XL, eTrailer) | `Ca` 6 |
| `senso4s` | Senso4s bottle scale Basic and Plus | `Ca` 7 |
| `truma_lc` | Truma LevelControl (short connection per measurement, section 1) | `Ca` 9 |

Switch `dev.<id>`, sensors `<id>.mac`, MQTT `<base>/bt/<id>/<slot>/…`.

## 1. Enabling

```
bt scan 30                                   find the MAC; recognised sensors are marked
cfg set mopeka.mac AA:BB:CC:DD:EE:01         11 kg bottle (default)
cfg set mopeka.mac AA:BB:CC:DD:EE:02 6kg
cfg set dev.mopeka on
cfg save
reboot
```

Each call adds or changes **one** sensor. `cfg set mopeka.mac <MAC> off` removes it, `cfg set mopeka.mac ""` removes all. Each sensor keeps its slot 1..8.

| Argument after the MAC | Applies to | Effect |
|---|---|---|
| `6kg`, `11kg`, `14kg` | Mopeka | empty/full height: 38/336, 38/366, 38/467 mm (European steel bottles) |
| `<empty>-<full>`, e.g. `38-254` | Mopeka | other bottles or tanks, heights in mm; no remaining gas in kg |
| `<n>kg`, 1..50 | Senso4s | fill quantity of the bottle, only for the remaining gas in kg |

| Setting | Meaning |
|---|---|
| `dimes.pub`, `mopeka.pub`, `mopeka_std.pub`, `senso4s.pub` | minimum seconds between new values per sensor (default 10, 1..3600) |
| `mopeka_std.lpg` | propane share in % (default 100, rest butane); determines the speed of sound |

Settings and sensors take effect after a reboot.

### Rotarex DIMES

```
cfg set dimes.mac AA:BB:CC:DD:EE:01            tank type camping_cylinder (default)
cfg set dimes.mac AA:BB:CC:DD:EE:02 tank
cfg set dev.dimes on
```

Set **tank type** and **region** as in the ROTAREX DIMES app, otherwise the reading differs. Tank types: `camping_cylinder`, `camping_smart`, `camping_tank`, `cylinder`, `tank`. The region is `dimes.eu` (1 = Europe,
default; 0 = other). `level` is derived from the raw value (`raw_level`):

| Tank type | Europe | other |
|---|---|---|
| `camping_tank` | raw + 1 (100 stays 100) | as Europe |
| `camping_smart` | raw | raw |
| `camping_cylinder`, `cylinder`, `tank` | raw · 0.7 + 14.07, rounded | raw |

In Europe the reading of the last three types therefore ranges from 14 to 84 %. `dimes` provides no remaining gas in kg. Right after a battery change, packets count only from the first measurement on.

### Truma LevelControl

```
cfg set truma_lc.mac AA:BB:CC:DD:EE:01 11kg
cfg set dev.truma_lc on
```

LevelControl sends no values in its advertisements. The adapter therefore connects for every measurement (no pairing), triggers it, reads it after about 3 seconds and disconnects.

- `truma_lc.poll`: seconds between two measurements per sensor (default 600, 60..3600). Each measurement costs sensor battery. After a failure the next attempt follows after 60 seconds.
- All LevelControl sensors together take **one** of the 3 connection slots and are read one after the other.
- The adapter connects at the earliest 30 seconds after start and only with enough free memory ([BT_DEVICES.en.md](BT_DEVICES.en.md)).
- `<n>kg` is optional: it calculates `gas_mass` from the level, otherwise the value of the sensor is used.
- The Truma app cannot connect to the sensor while a measurement is running. If the app connects first, the adapter reports a bus fault after the time limit.
- Bus fault: three missed measurements, at the earliest after 30 minutes.

**Console messages:**

- After 3 failed attempts in a row the warning `LevelControl <MAC> delivers no measurement (<reason>)` appears once, and after the next successful measurement `LevelControl <MAC> is measuring again`. Single dropouts stay silent at level `info`.
- With `log level debug` every measurement (level, gas, battery, temperature) and every failed attempt with its reason is shown as well.
- A sensor that does not advertise at all (off, out of range) causes no connection attempt and therefore no warning; the bus fault (section 4) covers this.

**Status in `bt list truma_lc`:** `last measurement … s ago, next in … s`, after a failure `retry in … s`, when a measurement is due but no connection is available yet `measurement due, waiting for the connection`.

## 2. Values

| Topic | Value | Present for |
|---|---|---|
| `level` | gas level in %, one decimal | all |
| `gas_mass` | remaining gas in kg | bottle size given; LevelControl always |
| `battery` | battery in % | all |
| `temperature` | temperature at the sensor, °C | Mopeka, LevelControl |
| `height` | height of the liquid gas, mm | Mopeka |
| `quality` | read quality 0..3 (Mopeka Standard: 0 or 3) | Mopeka, LevelControl |
| `raw_level` | raw value 0..100 of the sensor | DIMES |
| `status` | see below | all |
| `rssi` | signal strength, dBm | all |
| `bus_fault` | `ON`/`OFF` | all |

For **Mopeka**, `level` is the share between the “empty” and “full” heights. A reading counts from quality 2; below that `level` and `height` keep the last value and `status` is `low quality`.

For **Senso4s**, `level` is the value of the scale. `status`: `ok`, `not ready` (tare the scale or put the bottle on it), `setup error`, `battery empty`, `motion`, `incline`, `temperature`, `disturbed`. If the scale
reports no level, the last one is kept.

Home Assistant creates one device per used slot. Without new values the measurements become “unavailable” after 30 minutes.

## 3. RS485 (`Ca`, address 4, 5, 6, 7 or 9)

Read only. Function = **`0x10 + slot · 16 + field`**, slot 0..7. Numbers are MSB first.

| Field | Length | Content | unknown |
|---|---|---|---|
| `0` | 14 | fields 1, 2, 3, 4, 5, 6, 7, 8, 9 in a row | |
| `1` | 2 | gas level, 0.1 % | `0xFFFF` |
| `2` | 2 | remaining gas, 0.1 kg | `0xFFFF` |
| `3` | 1 | battery, % | `0xFF` |
| `4` | 2 | temperature, int16, 0.1 °C | `0x8000` |
| `5` | 1 | signal strength, int8, dBm | |
| `6` | 2 | age in seconds (at most 65534) | |
| `7` | 1 | status: 0 `ok`, 1 `low quality`, 2 `not ready`, 3 `setup error`, 4 `battery empty`, 5 `motion`, 6 `incline`, 7 `temperature`, 8 `disturbed` | |
| `8` | 1 | quality | `0xFF` |
| `9` | 2 | height, mm | `0xFFFF` |
| `10` | 1 | DIMES: raw value (not in field `0`) | `0xFF` |

Errors: `0x0F` nothing received yet, `0x0E` slot not used or unknown field.

## 4. Bus fault

A sensor counts as faulty if no valid packet arrived for **30 minutes**. `<base>/bt/<id>/<slot>/bus_fault` is per sensor; the bus fault of the device is the OR of all slots.

## 5. Origin

The decoders were written anew for this project. The protocols come from:

- Rotarex DIMES: [rotarex-dimes-ble](https://github.com/Rotarex-Innovation/rotarex-dimes-ble) by **Rotarex** (MIT): packet layout and conversion
- Truma LevelControl: [HAOS-Truma-Levelcontrol-Integration](https://github.com/cyclemat/HAOS-Truma-Levelcontrol-Integration) by **cyclemat** (GPL-3.0): GATT layout, key and values
- Mopeka Pro: [mopeka-iot-ble](https://github.com/Bluetooth-Devices/mopeka-iot-ble)
- Mopeka Standard: the `mopeka_std_check` component of [ESPHome](https://github.com/esphome/esphome)
- Senso4s: [senso4s_ble](https://github.com/ksanislo/senso4s_ble) by **Ken Sanislo**

## 6. Simulator

A second LIN-Bus Adapter Box can imitate sensors:

```
tools/sensor_sim/flash.sh <port>
tools/sensor_sim/flash.sh <port> back
```

It sends in turn as Mopeka Pro, Mopeka Standard, Senso4s, Govee H5075, Govee H5179 ([BT_GOVEE.en.md](BT_GOVEE.en.md)), Rotarex DIMES and Truma LevelControl (connectable, with GATT service), each with its own address `C0:51:4D:00:00:01` to `…:07`. The values of the H5179 are only in
the scan response. Console (115200 baud): `cfg` shows the matching lines for the adapter, `0`–`100` sets the level, `auto` lets it run from 100 % to 0 % (one percent every 5 s), `back` starts the adapter again. The
Govee temperature follows the level (100 % = 30.0 °C).

The simulator follows the same protocol descriptions as the decoders. It checks the reception path, not whether real sensors send like this.
