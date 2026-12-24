# BT-Device „victron“ (Victron Instant Readout)

[🇩🇪 Deutsch](BT_VICTRON.md) | [🇬🇧 English](BT_VICTRON.en.md)

Liest bis zu 8 Victron-Geräte passiv aus ihren Bluetooth-Werbepaketen. Es wird keine Verbindung aufgebaut, kein Verbindungsplatz belegt und nichts an das Gerät gesendet.

## Unterstützte Geräte

- Solarladeregler
- Batteriemonitor
- Wechselrichter
- DC-DC-Wandler
- SmartLithium
- Inverter RS
- AC-Ladegerät
- Smart BatteryProtect
- Lynx Smart BMS
- Multi RS
- VE.Bus
- DC-Energiezähler
- Orion XS

## Schlüssel aus VictronConnect holen

Jedes Gerät verschlüsselt seine Daten mit einem eigenen Schlüssel (32 Zeichen).

1. Gerät in der App VictronConnect öffnen, oben rechts das Zahnrad, dann im Menü **Product info**.
2. **Instant readout via Bluetooth** einschalten und bei **Encryption data** auf **SHOW** tippen.
3. **MAC Address** und **Encryption Key** notieren.
4. Die Verbindung der App zum Gerät trennen: Ein verbundenes Gerät sendet keine Werbepakete.

<img src="images/victron_1_settings.png" width="200" alt="Einstellungen, Product info"> <img src="images/victron_2_product_info.png" width="200" alt="Instant readout und Encryption data"> <img src="images/victron_3_key.png" width="200" alt="MAC-Adresse und Schlüssel">

Wird die Bluetooth-PIN geändert oder zurückgesetzt, ändert sich auch der Schlüssel. Den Schlüssel nicht weitergeben.<br />
Bildschirmfotos: aus [esphome-victron_ble](https://github.com/Fabian-Schmidt/esphome-victron_ble) von Fabian Schmidt (GPL-3.0).

## Einrichten

```
bt scan
cfg set victron.mac AA:BB:CC:DD:EE:FF 0123456789abcdef0123456789abcdef
cfg set dev.victron on
cfg save
reboot
```

`bt scan` zeigt Victron-Geräte mit ihrem Typ, auch ohne Schlüssel.

| Befehl | Wirkung |
|---|---|
| `cfg set victron.mac <MAC> <Schlüssel>` | legt das Gerät auf dem ersten freien Platz an, bei bekannter MAC wird der Schlüssel ersetzt |
| `cfg set victron.mac <MAC>` | entfernt das Gerät; die anderen behalten ihren Platz |
| `cfg get victron` | zeigt alle Einstellungen von `victron` (Schlüssel werden nicht angezeigt) |
| `cfg set victron.period <s>` | Sekunden zwischen zwei Meldungen je Gerät (Standard 10) |

Änderungen wirken nach `cfg save` und `reboot`. Die eingetippte Zeile mit dem Schlüssel steht im Terminal; Mitschnitte vor dem Weitergeben bereinigen.

## MQTT und Home Assistant

Topics unter `<base>/bt/victron/<Platz>/`: `status`, `bus_fault`, `rssi` und die Werte des Gerätetyps. Home Assistant legt je Platz ein Gerät an; die Werte erscheinen, sobald das erste Paket entschlüsselt ist. `None` bedeutet: Das Gerät liefert diesen Wert nicht.

| Typ | Werte |
|---|---|
| Solarladeregler | state, error, voltage, current, yield_today, pv_power, load_current |
| Batteriemonitor | voltage, current, soc, consumed_ah, remaining_time, alarm; starter_voltage, midpoint_voltage oder temperature |
| Wechselrichter | state, alarm, voltage, ac_apparent_power, ac_voltage, ac_current |
| DC-DC-Wandler | state, error, input_voltage, output_voltage, off_reason |
| SmartLithium | cell_1 … cell_8, voltage, temperature, balancer_status, bms_flags, error_flags |
| Inverter RS | state, error, voltage, current, pv_power, yield_today, ac_out_power |
| AC-Ladegerät | state, error, output_voltage_1…3, output_current_1…3, temperature, ac_current |
| Smart BatteryProtect | state, output_state, error, alarm, warning, input_voltage, output_voltage, off_reason |
| Lynx Smart BMS | voltage, current, soc, consumed_ah, remaining_time, temperature, alarm, io_status, error_flags |
| Multi RS | state, error, voltage, current, active_ac_in, ac_in_power, ac_out_power, pv_power, yield_today |
| VE.Bus | state, error, voltage, current, active_ac_in, ac_in_power, ac_out_power, alarm, temperature, soc |
| DC-Energiezähler | meter_type, voltage, current, alarm; starter_voltage oder temperature |
| Orion XS | state, error, input_voltage, input_current, output_voltage, output_current, off_reason |

`status`: `ok`, `no data` (noch nichts empfangen), `wrong key` (Schlüssel passt nicht), `unsupported` (unbekannter Gerätetyp). `bus_fault` wird `ON`, wenn 30 s lang kein gültiges Paket kam.

RS485 gibt es für `victron` nicht. Die GATT-Verbindung der Victron-Geräte wird nicht benutzt.

## Simulator

Eine zweite LIN-Bus Adapter Box kann ein Victron-Gerät nachbilden:

```
tools/victron_sim/flash.sh <Port>
tools/victron_sim/flash.sh <Port> back
```

Konsole (115200 Baud): `1`–`13` wählt den Gerätetyp, `auto` wechselt alle 30 s, `key` zeigt die passende `cfg`-Zeile, `back` startet wieder den Adapter. Der Schlüssel gilt nur für den Simulator.

## Quellen

Feldlayouts und Referenzdaten: [keshavdv/victron-ble](https://github.com/keshavdv/victron-ble) (Unlicense) und [esphome-victron_ble](https://github.com/Fabian-Schmidt/esphome-victron_ble) von Fabian Schmidt (GPL-3.0). Der Code ist neu geschrieben.
