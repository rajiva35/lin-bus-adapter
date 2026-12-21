# BT device `tpms`: tire pressure sensors

[🇩🇪 Deutsch](BT_TPMS.md) | [🇬🇧 English](BT_TPMS.en.md)

The BT device `tpms` reads the advertisements of up to **8 BLE tire pressure sensors** **passively**: no connection, no connection slot, nothing is sent. It runs in every role and next to all other devices
([BT_DEVICES.en.md](BT_DEVICES.en.md)).

> The decoding follows the descriptions of two projects and is only tested with self-made test packets. Compare the values with a pressure gauge when you first use it.
> These TPMS values do not replace checking the tire.

| | |
|---|---|
| Identifier | `tpms` |
| Kind | passive (no connection slot) |
| Switch | `dev.tpms` |
| MACs | `tpms.mac`: one to eight MAC addresses, separated by commas |
| MQTT | `<base>/bt/tpms/<slot>/…` |
| RS485 | **`Ca`**, address **2** (data only) |

## 1. Supported formats

The format is detected for each advertisement; sensors of different formats may be mixed.

| `format` | Sensors | Detection |
|---|---|---|
| `tirecheck` | Comworks TireCheck / SuperSense | service data, UUID `0xFAF0` or `0xEEFD` |
| `tirecheck_mfg` | older TireCheck | company identifier `0x0100`, 16 bytes |
| `generic` | sensors as in the YAML examples of esphome-truma | no identifier: layout and plausible values |

`generic` has no signature. A packet only counts if the length fits, the battery is between 1.5 and 4.0 V, the temperature between −40 and 125 °C and the gauge pressure at most 25 bar. The sign of the
temperature is an **assumption** for this format. With `tirecheck_mfg` the battery voltage is **approximated** from the charge level of the sensor.

## 2. Switching it on

```
bt scan 30                                  find the MACs of the sensors
cfg set tpms.mac AA:BB:CC:DD:EE:01,AA:BB:CC:DD:EE:02
cfg set dev.tpms on
cfg save
reboot
```

Enter the MAC that `bt scan` shows. The sensors rarely send while the vehicle stands and often have no name: bring the adapter close to the tire and make the sensor send (change the pressure or unscrew it
briefly). The **order** in `tpms.mac` defines the slot 1..8. You name the wheel position in Home Assistant.

`bt list tpms` shows for each sensor whether anything was received from the MAC. If something is received but no values appear, the format is unknown or the MAC belongs to another device.

## 3. Values

Under **`<base>/bt/tpms/<n>/…`** (retained):

| Topic | Value | Unit |
|---|---|---|
| `pressure` | gauge pressure, two decimals; also `0.00` | bar |
| `temperature` | temperature, one decimal | °C |
| `battery_voltage` | battery voltage, two decimals | V |
| `rssi` | signal strength at the adapter | dBm |
| `format` | detected format | – |
| `bus_fault` | `ON`/`OFF` | – |

New values go to MQTT at most every `tpms.interval` seconds (default 10, 1..3600, takes effect after reboot).

**Home Assistant:** for each used slot a device “TPMS XXXX” (last two bytes of the MAC) with **Pressure**, **Temperature**, **Battery**, **Signal strength** and **Bus fault**. Without new values they become
“unavailable” after 30 minutes. Set up a pressure warning as an automation in Home Assistant.

## 4. RS485 (`Ca`, address 2)

Read only. Function = **`0x10 + slot · 16 + field`**, slot 0..7. Numbers MSB first, answer `00 02 <function> <length> <data> 0D`.

| Field | Length | Content |
|---|---|---|
| `0` | 10 | pressure (2), temperature (2), battery (2), signal strength (1), age (2), format (1) |
| `1` | 2 | gauge pressure, uint16, 0.01 bar |
| `2` | 2 | temperature, int16, 0.01 °C (`0x8000` = missing) |
| `3` | 2 | battery voltage, uint16, mV (`0xFFFF` = missing) |
| `4` | 1 | signal strength, int8, dBm |
| `5` | 2 | age in seconds (at most 65534) |
| `6` | 1 | format: 1 = `tirecheck`, 2 = `tirecheck_mfg`, 3 = `generic` |

| Request | Meaning | Answer at 2.50 bar |
|---|---|---|
| `#:Ca135424#` | sensor 1, pressure (`0x11`) | `00 02 11 02 00 FA 0D` |
| `#:Ca135168#` | sensor 1, all values (`0x10`) | `00 02 10 0A …  0D` |
| `#:Ca139520#` | sensor 2, pressure (`0x21`) | `00 02 21 02 00 FA 0D` |

Errors: `0x0F` nothing received yet, `0x0E` slot not used or field unknown. At address 0 the device is bit 2.

## 5. Bus fault

A sensor counts as faulty if no valid packet arrived for **30 minutes**, counted from the start as long as none arrived yet. `<base>/bt/tpms/<n>/bus_fault` applies to each sensor; the BT bus fault of the
device is the OR of all slots.
