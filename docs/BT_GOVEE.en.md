# BT device `govee`: Govee thermometers

[🇩🇪 Deutsch](BT_GOVEE.md) | [🇬🇧 English](BT_GOVEE.en.md)

The BT device `govee` reads the advertisements of up to **8 Govee thermometers/hygrometers** without a connection and without a connection slot ([BT_DEVICES.en.md](BT_DEVICES.en.md)).

> The decoders follow published protocol descriptions. On first use, compare the values with the display of the sensor or the Govee app.

| | |
|---|---|
| Id | `govee` |
| Models | H5072, H5074, H5075, H5100, H5101, H5102, H5104, H5174, H5177, H5179 |
| Switch | `dev.govee` |
| MACs | `govee.mac`: one to eight MAC addresses, comma separated |
| MQTT | `<base>/bt/govee/<slot>/…` |
| RS485 | **`Ca`**, address **8** (data only) |

## 1. Active scan

H5179 and some newer models send the values only in the **scan response**. While `govee` runs, the adapter therefore scans **actively**: it sends scan requests but does not connect. Without `govee` it only
listens.

## 2. Enabling

```
bt scan 30                                   find the MAC (or look it up in the Govee app)
cfg set govee.mac AA:BB:CC:DD:EE:01,AA:BB:CC:DD:EE:02
cfg set dev.govee on
cfg save
reboot
```

The order in `govee.mac` defines the slot 1..8. While `govee` is not running yet, `bt scan` shows neither name nor mark for some models.

## 3. Values

| Topic | Value |
|---|---|
| `temperature` | temperature, °C, one decimal |
| `humidity` | relative humidity, %, one decimal |
| `battery` | battery, % |
| `rssi` | signal strength, dBm |
| `model` | recognised format |
| `bus_fault` | `ON`/`OFF` |

New values go to MQTT at most every `govee.interval` seconds (default 10, 1..3600, takes effect after reboot). If an H5072/H5075 or H510x reports a measurement error, the packet is dropped.

## 4. RS485 (`Ca`, address 8)

Read only. Function = **`0x10 + slot · 16 + field`**, slot 0..7. Numbers are MSB first.

| Field | Length | Content |
|---|---|---|
| `0` | 9 | fields 1 to 6 in a row |
| `1` | 2 | temperature, int16, 0.01 °C |
| `2` | 2 | humidity, uint16, 0.01 % |
| `3` | 1 | battery, % |
| `4` | 1 | signal strength, int8, dBm |
| `5` | 2 | age in seconds (at most 65534) |
| `6` | 1 | model: 1 = H5072/H5075, 2 = H5074, 3 = H510x/H517x, 4 = H5179 |

Errors: `0x0F` nothing received yet, `0x0E` slot not used or unknown field.

## 5. Bus fault

A sensor counts as faulty if no valid packet arrived for **10 minutes**.

## 6. Origin

Written anew for this project. The formats come from [govee-ble](https://github.com/Bluetooth-Devices/govee-ble).

## 7. Simulator

A second LIN-Bus Adapter Box can imitate sensors:

```
tools/sensor_sim/flash.sh <port>
tools/sensor_sim/flash.sh <port> back
```

It sends in turn as Mopeka Pro, Mopeka Standard, Senso4s, Govee H5075, Govee H5179 ([BT_GOVEE.en.md](BT_GOVEE.en.md)), and Rotarex DIMES, each with its own address `C0:51:4D:00:00:01` to `…:06`. The values of the H5179 are only in
the scan response. Console (115200 baud): `cfg` shows the matching lines for the adapter, `0`–`100` sets the level, `auto` lets it run from 100 % to 0 % (one percent every 5 s), `back` starts the adapter again. The
Govee temperature follows the level (100 % = 30.0 °C).

The simulator follows the same protocol descriptions as the decoders. It checks the reception path, not whether real sensors send like this.
