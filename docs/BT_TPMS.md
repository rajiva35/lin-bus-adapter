# BT-Device `tpms`: Reifendrucksensoren

[🇩🇪 Deutsch](BT_TPMS.md) | [🇬🇧 English](BT_TPMS.en.md)

Das BT-Device `tpms` liest die Werbepakete von bis zu **8 BLE-Reifendrucksensoren** **passiv** mit: keine Verbindung, kein Verbindungsplatz, kein Senden. Es läuft in jeder Rolle und neben allen anderen
Geräten ([BT_DEVICES.md](BT_DEVICES.md)).

> Die Dekodierung folgt den Beschreibungen zweier Projekte und ist nur mit selbst gebauten Testpaketen getestet. Vergleiche die Werte beim ersten Einsatz mit einem
> Manometer. TPMS-Werte hier ersetzen nicht die Kontrolle am Reifen.

| | |
|---|---|
| Kennung | `tpms` |
| Art | passiv (kein Verbindungsplatz) |
| Schalter | `dev.tpms` |
| MACs | `tpms.mac`: eine bis acht MAC-Adressen, mit Komma getrennt |
| MQTT | `<base>/bt/tpms/<Platz>/…` |
| RS485 | **`Ca`**, Adresse **2** (nur Daten) |

## 1. Unterstützte Formate

Das Format wird je Werbepaket erkannt; Sensoren verschiedener Formate dürfen gemischt werden.

| `format` | Sensoren | Erkennung |
|---|---|---|
| `tirecheck` | Comworks TireCheck / SuperSense | Service-Daten, UUID `0xFAF0` oder `0xEEFD` |
| `tirecheck_mfg` | ältere TireCheck | Herstellerkennung `0x0100`, 16 Byte |
| `generic` | Sensoren wie in den YAML-Beispielen von esphome-truma | keine Kennung: Aufbau und plausible Werte |

`generic` hat keine Signatur. Ein Paket gilt nur, wenn die Länge passt, die Batterie zwischen 1,5 und 4,0 V liegt, die Temperatur zwischen −40 und 125 °C und der Überdruck höchstens 25 bar ist. Das Vorzeichen
der Temperatur ist bei diesem Format eine **Annahme**. Bei `tirecheck_mfg` ist die Batteriespannung aus dem Ladestand des Sensors **angenähert**.

## 2. Einschalten

```
bt scan 30                                  MAC der Sensoren suchen
cfg set tpms.mac AA:BB:CC:DD:EE:01,AA:BB:CC:DD:EE:02
cfg set dev.tpms on
cfg save
reboot
```

Einzutragen ist die MAC, die `bt scan` zeigt. Die Sensoren senden im Stand selten und haben oft keinen Namen: den Adapter nahe an den Reifen bringen und den Sensor zum Senden bringen (Druck ändern oder
kurz abschrauben). Die **Reihenfolge** in `tpms.mac` legt den Platz 1..8 fest. Die Radposition benennst Du in Home Assistant.

`bt list tpms` zeigt je Sensor, ob von der MAC etwas empfangen wurde. Wird etwas empfangen, aber es erscheinen keine Werte, ist das Format unbekannt oder die MAC gehört zu einem anderen Gerät.

## 3. Werte

Unter **`<base>/bt/tpms/<n>/…`** (retained):

| Topic | Wert | Einheit |
|---|---|---|
| `pressure` | Überdruck, zwei Nachkommastellen; auch `0.00` | bar |
| `temperature` | Temperatur, eine Nachkommastelle | °C |
| `battery_voltage` | Batteriespannung, zwei Nachkommastellen | V |
| `rssi` | Signalstärke am Adapter | dBm |
| `format` | erkanntes Format | – |
| `bus_fault` | `ON`/`OFF` | – |

Neue Werte gehen höchstens alle `tpms.interval` Sekunden nach MQTT (Standard 10, 1..3600, wirkt nach Neustart).

**Home Assistant:** je belegtem Platz ein Gerät „TPMS XXXX“ (letzte zwei MAC-Bytes) mit **Pressure**, **Temperature**, **Battery**, **Signal strength** und **Bus fault**. Ohne neue Werte werden sie nach
30 Minuten „nicht verfügbar“. Eine Druckwarnung richtest Du als Automation in Home Assistant ein.

## 4. RS485 (`Ca`, Adresse 2)

Nur Lesen. Funktion = **`0x10 + Platz · 16 + Feld`**, Platz 0..7. Zahlen MSB zuerst, Antwort `00 02 <Funktion> <Länge> <Daten> 0D`.

| Feld | Länge | Inhalt |
|---|---|---|
| `0` | 10 | Druck (2), Temperatur (2), Batterie (2), Signalstärke (1), Alter (2), Format (1) |
| `1` | 2 | Überdruck, uint16, 0,01 bar |
| `2` | 2 | Temperatur, int16, 0,01 °C (`0x8000` = fehlt) |
| `3` | 2 | Batteriespannung, uint16, mV (`0xFFFF` = fehlt) |
| `4` | 1 | Signalstärke, int8, dBm |
| `5` | 2 | Alter in Sekunden (höchstens 65534) |
| `6` | 1 | Format: 1 = `tirecheck`, 2 = `tirecheck_mfg`, 3 = `generic` |

| Anfrage | Bedeutung | Antwort bei 2,50 bar |
|---|---|---|
| `#:Ca135424#` | Sensor 1, Druck (`0x11`) | `00 02 11 02 00 FA 0D` |
| `#:Ca135168#` | Sensor 1, alle Werte (`0x10`) | `00 02 10 0A …  0D` |
| `#:Ca139520#` | Sensor 2, Druck (`0x21`) | `00 02 21 02 00 FA 0D` |

Fehler: `0x0F` noch nichts empfangen, `0x0E` Platz nicht belegt oder Feld unbekannt. An Adresse 0 steht das Gerät als Bit 2.

## 5. Busfehler

Ein Sensor gilt als gestört, wenn **30 Minuten** lang kein gültiges Paket kam, ab dem Start gerechnet, solange noch keines kam. `<base>/bt/tpms/<n>/bus_fault` gilt je Sensor; der BT-Busfehler des Geräts ist die
ODER-Verknüpfung aller Plätze.
