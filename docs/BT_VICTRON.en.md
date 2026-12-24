# BT device "victron" (Victron Instant Readout)

[🇩🇪 Deutsch](BT_VICTRON.md) | [🇬🇧 English](BT_VICTRON.en.md)

Reads up to 8 Victron devices passively from their Bluetooth advertisements. No connection is opened, no connection slot is used and nothing is sent to the device.

## Supported Devices

- Solar charger
- Battery monitor
- Inverter
- DC-DC converter
- SmartLithium
- Inverter RS
- AC charger
- Smart BatteryProtect
- Lynx Smart BMS
- Multi RS
- VE.Bus
- DC energy meter
- Orion XS

## Get the key from VictronConnect

Each device encrypts its data with its own key (32 characters).

1. Open the device in the VictronConnect app, tap the gear at the top right, then **Product info** in the menu.
2. Switch on **Instant readout via Bluetooth** and tap **SHOW** at **Encryption data**.
3. Note **MAC Address** and **Encryption Key**.
4. Disconnect the app from the device: a connected device does not advertise.

<img src="images/victron_1_settings.png" width="200" alt="Settings, Product info"> <img src="images/victron_2_product_info.png" width="200" alt="Instant readout and Encryption data"> <img src="images/victron_3_key.png" width="200" alt="MAC address and key">

Changing or resetting the Bluetooth PIN also changes the key. Do not pass the key on.<br />
Screenshots: from [esphome-victron_ble](https://github.com/Fabian-Schmidt/esphome-victron_ble) by Fabian Schmidt (GPL-3.0).

## Set up

```
bt scan
cfg set victron.mac AA:BB:CC:DD:EE:FF 0123456789abcdef0123456789abcdef
cfg set dev.victron on
cfg save
reboot
```

`bt scan` shows Victron devices with their type, even without a key.

| Command | Effect |
|---|---|
| `cfg set victron.mac <MAC> <key>` | adds the device in the first free slot; for a known MAC the key is replaced |
| `cfg set victron.mac <MAC>` | removes the device; the others keep their slot |
| `cfg get victron` | shows all `victron` settings (keys are not shown) |
| `cfg set victron.period <s>` | seconds between two updates per device (default 10) |

Changes take effect after `cfg save` and `reboot`. The typed line with the key stays in your terminal; clean logs before sharing them.

## MQTT and Home Assistant

Topics below `<base>/bt/victron/<slot>/`: `status`, `bus_fault`, `rssi` and the values of the device type. Home Assistant creates one device per slot; the values appear once the first packet has been decrypted. `None` means the device does not deliver this value.

| Type | Values |
|---|---|
| Solar charger | state, error, voltage, current, yield_today, pv_power, load_current |
| Battery monitor | voltage, current, soc, consumed_ah, remaining_time, alarm; starter_voltage, midpoint_voltage or temperature |
| Inverter | state, alarm, voltage, ac_apparent_power, ac_voltage, ac_current |
| DC-DC converter | state, error, input_voltage, output_voltage, off_reason |
| SmartLithium | cell_1 … cell_8, voltage, temperature, balancer_status, bms_flags, error_flags |
| Inverter RS | state, error, voltage, current, pv_power, yield_today, ac_out_power |
| AC charger | state, error, output_voltage_1…3, output_current_1…3, temperature, ac_current |
| Smart BatteryProtect | state, output_state, error, alarm, warning, input_voltage, output_voltage, off_reason |
| Lynx Smart BMS | voltage, current, soc, consumed_ah, remaining_time, temperature, alarm, io_status, error_flags |
| Multi RS | state, error, voltage, current, active_ac_in, ac_in_power, ac_out_power, pv_power, yield_today |
| VE.Bus | state, error, voltage, current, active_ac_in, ac_in_power, ac_out_power, alarm, temperature, soc |
| DC energy meter | meter_type, voltage, current, alarm; starter_voltage or temperature |
| Orion XS | state, error, input_voltage, input_current, output_voltage, output_current, off_reason |

`status`: `ok`, `no data` (nothing received yet), `wrong key` (key does not match), `unsupported` (unknown device type). `bus_fault` turns `ON` after 30 s without a valid packet.

The GATT connection of Victron devices is not used.

## RS485

`victron` is a **`Ca`** device (read only) with **address 3**. Frames and error codes: [RS485.en.md](RS485.en.md), section "CA and Ca". **Function = `0x10` + (slot − 1) · 16 + field**, slot as in `bt list` (1..8). All numbers most significant byte first.

| Field | Content | Format | not available |
|---|---|---|---|
| 0 | head: record type (0 = unknown), status (0 ok, 1 no data, 2 wrong key, 3 unsupported), model ID (u16), age of the data in s (u16, `FFFF` = never), RSSI (i8, `80` = never), bus fault (0/1) | 8 bytes | – |
| 1 | all values of the device type (table below) | up to 26 bytes | per value |
| 2 | battery voltage in 0.01 V (DC-DC, Orion XS and AC charger: output or output 1) | i16 | `8000` |
| 3 | battery current in mA (Orion XS and AC charger: output or output 1) | i32 | `80000000` |
| 4 | state of charge in 0.1 % | u16 | `FFFF` |
| 5 | temperature in 0.1 °C | i16 | `8000` |
| 6 | PV power in W | u16 | `FFFF` |
| 7 | AC output power in W | i32 | `80000000` |
| 8 | operating state (Victron number, e.g. 3 bulk, 4 absorption, 5 float) | u8 | `FF` |
| 9 | error code | u8 | `FF` |

Error answers: `0x0E` the slot is free or the device type has no such value, `0x0F` nothing has been decrypted yet (field 0 is always readable for a used slot). After a loss the fields keep the last values: check age and bus fault in field 0.

| Request | Meaning | Answer (example) |
|---|---|---|
| `#:Ca200704#` | slot 1, head | `00 03 10 08 01 00 A0 42 00 03 C4 00 0D` |
| `#:Ca201216#` | slot 1, battery voltage | `00 03 12 02 05 6C 0D` (13.88 V) |
| `#:Ca205824#` | slot 2, state of charge | `00 03 24 02 01 F4 0D` (50.0 %) |

### Layout of field 1

Per value: offset, name (as in MQTT), format; `/100` means divide the number by 100. Not available: all bits set (`u`) or only the highest bit (`i`). `aux`: mode 0 = starter battery (V /100), 1 = midpoint (V /100), 2 = temperature (°C /100), 3 = none.

| Type | Bytes | Values |
|---|---|---|
| `0x01` Solar charger | 14 | 0: state u8, 1: error u8, 2: voltage i16 /100, 4: current i16 /10, 6: yield_today u32, 10: pv_power u16, 12: load_current u16 /10 |
| `0x02` Battery monitor | 21 | 0: remaining_time u16, 2: voltage i16 /100, 4: alarm u16, 6: aux (u8 mode + i32), 11: current i32 /1000, 15: consumed_ah i32 /10, 19: soc u16 /10 |
| `0x03` Inverter | 11 | 0: state u8, 1: alarm u16, 3: voltage i16 /100, 5: ac_apparent_power u16, 7: ac_voltage u16 /100, 9: ac_current u16 /10 |
| `0x04` DC-DC converter | 10 | 0: state u8, 1: error u8, 2: input_voltage u16 /100, 4: output_voltage i16 /100, 6: off_reason u32 |
| `0x05` SmartLithium | 26 | 0: bms_flags u32, 4: error_flags u16, 6: cell_1 u16 /100, 8: cell_2 u16 /100, 10: cell_3 u16 /100, 12: cell_4 u16 /100, 14: cell_5 u16 /100, 16: cell_6 u16 /100, 18: cell_7 u16 /100, 20: cell_8 u16 /100, 22: voltage u16 /100, 24: balancer_status u8, 25: temperature i8 |
| `0x06` Inverter RS | 14 | 0: state u8, 1: error u8, 2: voltage i16 /100, 4: current i16 /10, 6: pv_power u16, 8: yield_today u32, 12: ac_out_power i16 |
| `0x08` AC charger | 17 | 0: state u8, 1: error u8, 2: output_voltage_1 u16 /100, 4: output_current_1 u16 /10, 6: output_voltage_2 u16 /100, 8: output_current_2 u16 /10, 10: output_voltage_3 u16 /100, 12: output_current_3 u16 /10, 14: temperature i8, 15: ac_current u16 /10 |
| `0x09` Smart BatteryProtect | 15 | 0: state u8, 1: output_state u8, 2: error u8, 3: alarm u16, 5: warning u16, 7: input_voltage i16 /100, 9: output_voltage u16 /100, 11: off_reason u32 |
| `0x0A` Lynx Smart BMS | 20 | 0: error_flags u8, 1: remaining_time u16, 3: voltage i16 /100, 5: current i16 /10, 7: io_status u16, 9: alarm u32, 13: soc u16 /10, 15: consumed_ah i32 /10, 19: temperature i8 |
| `0x0B` Multi RS | 17 | 0: state u8, 1: error u8, 2: current i16 /10, 4: voltage u16 /100, 6: active_ac_in u8, 7: ac_in_power i16, 9: ac_out_power i16, 11: pv_power u16, 13: yield_today u32 |
| `0x0C` VE.Bus | 18 | 0: state u8, 1: error u8, 2: current i16 /10, 4: voltage u16 /100, 6: active_ac_in u8, 7: ac_in_power i32, 11: ac_out_power i32, 15: alarm u8, 16: temperature i8, 17: soc u8 |
| `0x0D` DC energy meter | 15 | 0: meter_type i16, 2: voltage i16 /100, 4: alarm u16, 6: aux (u8 mode + i32), 11: current i32 /1000 |
| `0x0F` Orion XS | 14 | 0: state u8, 1: error u8, 2: output_voltage u16 /100, 4: output_current u16 /10, 6: input_voltage u16 /100, 8: input_current u16 /10, 10: off_reason u32 |

## Simulator

A second LIN-Bus Adapter Box can act as a Victron device:

```
tools/victron_sim/flash.sh <port>
tools/victron_sim/flash.sh <port> back
```

Console (115200 baud): `1`–`13` selects the device type, `auto` changes every 30 s, `key` shows the matching `cfg` line, `back` starts the adapter again. The key is for the simulator only.

## Sources

Field layouts and reference data: [keshavdv/victron-ble](https://github.com/keshavdv/victron-ble) (Unlicense) and [esphome-victron_ble](https://github.com/Fabian-Schmidt/esphome-victron_ble) by Fabian Schmidt (GPL-3.0). The code is newly written.
