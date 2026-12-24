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

There is no RS485 access for `victron`. The GATT connection of Victron devices is not used.

## Simulator

A second LIN-Bus Adapter Box can act as a Victron device:

```
tools/victron_sim/flash.sh <port>
tools/victron_sim/flash.sh <port> back
```

Console (115200 baud): `1`–`13` selects the device type, `auto` changes every 30 s, `key` shows the matching `cfg` line, `back` starts the adapter again. The key is for the simulator only.

## Sources

Field layouts and reference data: [keshavdv/victron-ble](https://github.com/keshavdv/victron-ble) (Unlicense) and [esphome-victron_ble](https://github.com/Fabian-Schmidt/esphome-victron_ble) by Fabian Schmidt (GPL-3.0). The code is newly written.
