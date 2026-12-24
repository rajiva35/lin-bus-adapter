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

Die GATT-Verbindung der Victron-Geräte wird nicht benutzt.

## RS485

`victron` ist ein **`Ca`**-Gerät (nur lesen) mit **Adresse 3**. Rahmen und Fehlercodes: [RS485.md](RS485.md), Abschnitt „CA und Ca“. **Funktion = `0x10` + (Platz − 1) · 16 + Feld**, Platz wie in `bt list` (1..8). Alle Zahlen mit dem höchstwertigen Byte zuerst.

| Feld | Inhalt | Format | nicht verfügbar |
|---|---|---|---|
| 0 | Kopf: Record-Typ (0 = unbekannt), Status (0 ok, 1 keine Daten, 2 falscher Schlüssel, 3 nicht unterstützt), Modell-ID (u16), Alter der Daten in s (u16, `FFFF` = nie), RSSI (i8, `80` = nie), Busfehler (0/1) | 8 Byte | – |
| 1 | alle Werte des Gerätetyps (Tabelle unten) | bis 26 Byte | je Wert |
| 2 | Batteriespannung in 0,01 V (DC-DC, Orion XS und AC-Lader: Ausgang bzw. Ausgang 1) | i16 | `8000` |
| 3 | Batteriestrom in mA (Orion XS und AC-Lader: Ausgang bzw. Ausgang 1) | i32 | `80000000` |
| 4 | Ladestand in 0,1 % | u16 | `FFFF` |
| 5 | Temperatur in 0,1 °C | i16 | `8000` |
| 6 | PV-Leistung in W | u16 | `FFFF` |
| 7 | AC-Ausgangsleistung in W | i32 | `80000000` |
| 8 | Betriebszustand (Zahl wie bei Victron, z. B. 3 bulk, 4 absorption, 5 float) | u8 | `FF` |
| 9 | Fehlercode | u8 | `FF` |

Fehlerantworten: `0x0E` der Platz ist frei oder der Gerätetyp hat diesen Wert nicht, `0x0F` es wurde noch nichts entschlüsselt (Feld 0 ist bei belegtem Platz immer lesbar). Nach einem Ausfall liefern die Felder die letzten Werte: Alter und Busfehler in Feld 0 prüfen.

| Anfrage | Bedeutung | Antwort (Beispiel) |
|---|---|---|
| `#:Ca200704#` | Platz 1, Kopf | `00 03 10 08 01 00 A0 42 00 03 C4 00 0D` |
| `#:Ca201216#` | Platz 1, Batteriespannung | `00 03 12 02 05 6C 0D` (13,88 V) |
| `#:Ca205824#` | Platz 2, Ladestand | `00 03 24 02 01 F4 0D` (50,0 %) |

### Aufbau von Feld 1

Angabe je Wert: Offset, Name (wie bei MQTT), Format; `/100` bedeutet, die Zahl ist durch 100 zu teilen. Nicht verfügbar: alle Bits gesetzt (`u`) bzw. nur das höchste Bit (`i`). `aux`: Art 0 = Starterbatterie (V /100), 1 = Mittelpunkt (V /100), 2 = Temperatur (°C /100), 3 = keiner.

| Typ | Byte | Werte |
|---|---|---|
| `0x01` Solar charger | 14 | 0: state u8, 1: error u8, 2: voltage i16 /100, 4: current i16 /10, 6: yield_today u32, 10: pv_power u16, 12: load_current u16 /10 |
| `0x02` Battery monitor | 21 | 0: remaining_time u16, 2: voltage i16 /100, 4: alarm u16, 6: aux (u8 Art + i32), 11: current i32 /1000, 15: consumed_ah i32 /10, 19: soc u16 /10 |
| `0x03` Inverter | 11 | 0: state u8, 1: alarm u16, 3: voltage i16 /100, 5: ac_apparent_power u16, 7: ac_voltage u16 /100, 9: ac_current u16 /10 |
| `0x04` DC-DC converter | 10 | 0: state u8, 1: error u8, 2: input_voltage u16 /100, 4: output_voltage i16 /100, 6: off_reason u32 |
| `0x05` SmartLithium | 26 | 0: bms_flags u32, 4: error_flags u16, 6: cell_1 u16 /100, 8: cell_2 u16 /100, 10: cell_3 u16 /100, 12: cell_4 u16 /100, 14: cell_5 u16 /100, 16: cell_6 u16 /100, 18: cell_7 u16 /100, 20: cell_8 u16 /100, 22: voltage u16 /100, 24: balancer_status u8, 25: temperature i8 |
| `0x06` Inverter RS | 14 | 0: state u8, 1: error u8, 2: voltage i16 /100, 4: current i16 /10, 6: pv_power u16, 8: yield_today u32, 12: ac_out_power i16 |
| `0x08` AC charger | 17 | 0: state u8, 1: error u8, 2: output_voltage_1 u16 /100, 4: output_current_1 u16 /10, 6: output_voltage_2 u16 /100, 8: output_current_2 u16 /10, 10: output_voltage_3 u16 /100, 12: output_current_3 u16 /10, 14: temperature i8, 15: ac_current u16 /10 |
| `0x09` Smart BatteryProtect | 15 | 0: state u8, 1: output_state u8, 2: error u8, 3: alarm u16, 5: warning u16, 7: input_voltage i16 /100, 9: output_voltage u16 /100, 11: off_reason u32 |
| `0x0A` Lynx Smart BMS | 20 | 0: error_flags u8, 1: remaining_time u16, 3: voltage i16 /100, 5: current i16 /10, 7: io_status u16, 9: alarm u32, 13: soc u16 /10, 15: consumed_ah i32 /10, 19: temperature i8 |
| `0x0B` Multi RS | 17 | 0: state u8, 1: error u8, 2: current i16 /10, 4: voltage u16 /100, 6: active_ac_in u8, 7: ac_in_power i16, 9: ac_out_power i16, 11: pv_power u16, 13: yield_today u32 |
| `0x0C` VE.Bus | 18 | 0: state u8, 1: error u8, 2: current i16 /10, 4: voltage u16 /100, 6: active_ac_in u8, 7: ac_in_power i32, 11: ac_out_power i32, 15: alarm u8, 16: temperature i8, 17: soc u8 |
| `0x0D` DC energy meter | 15 | 0: meter_type i16, 2: voltage i16 /100, 4: alarm u16, 6: aux (u8 Art + i32), 11: current i32 /1000 |
| `0x0F` Orion XS | 14 | 0: state u8, 1: error u8, 2: output_voltage u16 /100, 4: output_current u16 /10, 6: input_voltage u16 /100, 8: input_current u16 /10, 10: off_reason u32 |

## Simulator

Eine zweite LIN-Bus Adapter Box kann ein Victron-Gerät nachbilden:

```
tools/victron_sim/flash.sh <Port>
tools/victron_sim/flash.sh <Port> back
```

Konsole (115200 Baud): `1`–`13` wählt den Gerätetyp, `auto` wechselt alle 30 s, `key` zeigt die passende `cfg`-Zeile, `back` startet wieder den Adapter. Der Schlüssel gilt nur für den Simulator.

## Quellen

Feldlayouts und Referenzdaten: [keshavdv/victron-ble](https://github.com/keshavdv/victron-ble) (Unlicense) und [esphome-victron_ble](https://github.com/Fabian-Schmidt/esphome-victron_ble) von Fabian Schmidt (GPL-3.0). Der Code ist neu geschrieben.
