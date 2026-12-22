# BT-Devices `cooler_c44` und `cooler_c69`: Truma-Kühlboxen

[🇩🇪 Deutsch](BT_COOLER.md) | [🇬🇧 English](BT_COOLER.en.md)

Der Adapter steuert eine Truma Cooler C44 oder C69 über Bluetooth: Ein/Aus, Solltemperatur, Turbo (nur C44), Innentemperatur. Jede Box braucht **eine feste Verbindung** ([BT_DEVICES.md](BT_DEVICES.md)).
Solange der Adapter verbunden ist, kann sich eine App vermutlich nicht verbinden.

> **Ohne Kühlbox testen:** mit dem [Simulator](COOLER_SIM.md) auf einem zweiten Adapter-Board.
> Ob die Box ohne Pairing antwortet und wie viel Heap die Verbindung kostet, ist offen. Rückmeldungen mit `status` und `bt list` sind willkommen.

| | C44 | C69, C96 |
|---|---|---|
| Kennung | `cooler_c44` | `cooler_c69` |
| Schalter | `dev.cooler_c44` | `dev.cooler_c69` |
| MAC | `cooler_c44.mac` | `cooler_c69.mac` |
| Abfrageabstand | `cooler_c44.poll` | `cooler_c69.poll` |
| RS485 `CA` | Adresse 1 | Adresse 2 |
| Zonen / Turbo | 1 / ja | 2 / nein |

## 1. Einschalten

```
bt scan 30                                  MAC der Kühlbox suchen (App vorher trennen)
cfg set cooler_c44.mac AA:BB:CC:DD:EE:FF
cfg set dev.cooler_c44 on
cfg set cooler_c44.poll 10                  Sekunden, 2..300, Standard 10
cfg save
reboot
```

**Schutz vor zu wenig Speicher:** Der Adapter verbindet frühestens **30 s** nach dem Start und nur, wenn mindestens 20480 Byte Heap frei sind (größter Block 8192). Sonst wartet er und meldet das höchstens
einmal je Minute im Log. Startet der Adapter nach dem Verbinden wiederholt neu, bleiben je Start 30 s für `cfg set dev.cooler_c44 off`, `cfg save`, `reboot`.

## 2. Verhalten

* Ein Befehl gilt als erledigt, wenn eine Statusmeldung ihn zeigt, sonst nach 8 s als gescheitert.
* Ein **Sollwert bei ausgeschalteter Box** wird vorgemerkt und erst nach dem Einschalten gesendet. AUS verwirft ihn.
* EIN an eine laufende Box sendet nichts. Bei der C44 folgt auf EIN ein Turbo-AUS (wie in der Quelle).
* Ohne Verbindung werden Befehle abgewiesen und offene Aufträge verworfen.
* Busfehler (`bus_fault`, MQTT, Home Assistant und RS485): 30 s (bei längerem Abfrageabstand: dreimal der Abstand) ohne gültige Statusmeldung, vom Start an gerechnet, solange noch keine kam.

## 3. MQTT (`<base>/bt/<Kennung>/…`, retained)

| Topic | Wert |
|---|---|
| `connected` | `ON`/`OFF` (verbunden und erster Status empfangen) |
| `power`, `compressor` | `ON`/`OFF` |
| `action` | `off`, `idle`, `cooling` |
| `mode` | C44: `off`/`cool`; C69: `cool` |
| `temperature`, `target_temperature` | C44, °C |
| `zone1/…`, `zone2/…` | C69, je `temperature` und `target_temperature` |
| `turbo` | C44, `ON`/`OFF` |
| `raw` | die letzte Statusmeldung als Hex |
| `bus_fault` | `ON`/`OFF`: 30 s (bei längerem Abfrageabstand: dreimal der Abstand) keine gültige Statusmeldung; wird auch ohne Verbindung gemeldet |

Befehle: `power/set` (`ON`/`OFF`), bei der C44 `mode/set` (`off`/`cool`), `turbo/set` und `target_temperature/set`, bei der C69 `zone1/target_temperature/set` und `zone2/…`. Sollwerte −22 bis 10 °C.

Ohne Verbindung bleiben die letzten Werte im Broker stehen; gültig sind sie nur bei `connected` = `ON`. Home Assistant zeigt die Entitäten dann als nicht verfügbar.

**Home Assistant:** C44: Klima „Cooler“ (Aus/Kühlen, Solltemperatur), Schalter „Turbo“. C69: Schalter „Power“, Klima „Zone 1“ und „Zone 2“. Bei beiden dazu „Compressor“ sowie die Diagnose-Entitäten
**„Connected“** und **„Bus fault“**; diese beiden bleiben auch ohne Verbindung sichtbar.

## 4. RS485 (`CA`)

| Funktion | Inhalt | Schreiben |
|---|---|---|
| `0x10` | Ein/Aus | 0/1 |
| `0x11`, `0x12` | Sollwert Zone 1, Zone 2, °C | int8 |
| `0x13`, `0x14` | Temperatur Zone 1, Zone 2, 0,1 °C | – |
| `0x15` | Kompressor | – |
| `0x16` | Turbo (C44) | 0/1 |
| `0x20` | letzte Statusmeldung, 16 Byte | – |

Dazu kommen wie bei allen BT-Geräten die Meta-Funktionen `0x01` Online (verbunden und Status empfangen), **`0x02` Busfehler (0/1, wie `bus_fault` in MQTT)** und `0x03` Schreibstatus. Online, Busfehler und
Schreibstatus sind auch ohne Verbindung abfragbar. An Adresse 0 steht der Busfehler jedes `CA`-Geräts als Bit (Funktion 1).

Rahmen, Fehlercodes und Schreibstatus: [RS485.md](RS485.md). Ein vorgemerkter Sollwert gilt sofort als angenommen.
