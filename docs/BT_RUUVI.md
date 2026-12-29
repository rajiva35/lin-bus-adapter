# BT-Device `ruuvi`: Ruuvi-Sensoren

[🇩🇪 Deutsch](BT_RUUVI.md) | [🇬🇧 English](BT_RUUVI.en.md)

Das BT-Device `ruuvi` liest die Werbepakete von bis zu **8 Ruuvi-Sensoren** (RuuviTag) **passiv** mit: Es baut keine Verbindung auf, belegt keinen Verbindungsplatz und sendet nichts. Es läuft in jeder Rolle
und neben allen anderen Geräten ([BT_DEVICES.md](BT_DEVICES.md)). Die Messwerte stehen in MQTT und über RS485 bereit.

| | |
|---|---|
| Kennung | `ruuvi` |
| Art | passiv (kein Verbindungsplatz) |
| Schalter | `dev.ruuvi` |
| MACs | `ruuvi.mac`: eine bis acht MAC-Adressen, mit Komma getrennt |
| MQTT | `<base>/bt/ruuvi/<Platz>/…` |
| RS485 | **`Ca`**, Adresse **1** (nur Daten) |
| Datenformate | 5 (RAWv2, aktuelle Sensoren) und 3 (RAWv1, ältere Firmware); andere Formate werden ignoriert |

## 1. Einschalten

```
bt scan                                     MAC des Sensors suchen (oft ohne Namen; laut Ruuvi-Benennung entsprechen die letzten zwei MAC-Bytes dem Namen „Ruuvi XXXX“ in der Ruuvi-App)
cfg set ruuvi.mac D4:1F:AA:A9:D1:FE         ein Sensor
cfg set ruuvi.mac D4:1F:AA:A9:D1:FE,C1:22:33:44:55:66      mehrere Sensoren
cfg set dev.ruuvi on
cfg save
reboot
```

`bt list ruuvi` zeigt je Sensor, ob schon ein Werbepaket empfangen wurde und wie lange das her ist. Das passive Mitlesen braucht keine Verbindung und stört andere Zugriffe auf den Sensor (zum Beispiel
die Ruuvi-App) nicht.

**Plätze:** Die **Reihenfolge** in `ruuvi.mac` legt den Platz 1..8 fest, unter dem ein Sensor in MQTT, Home Assistant und RS485 erscheint (der erste ist Platz 1). Neue Sensoren daher **hinten anhängen**; wer die
Reihenfolge ändert, vertauscht die Plätze (und damit die Verläufe in Home Assistant). Das Entfernen eines Sensors aus der Mitte rückt die folgenden nach vorn.

## 2. Werte

Je Sensor (Platz `<n>`) veröffentlicht das Gerät unter **`<base>/bt/ruuvi/<n>/…`** (retained, nur gültige Werte; Zahlen mit Punkt):

| Topic | Wert | Einheit |
|---|---|---|
| `temperature` | Temperatur, zwei Nachkommastellen | °C |
| `humidity` | relative Luftfeuchte, zwei Nachkommastellen | % |
| `pressure` | Luftdruck, eine Nachkommastelle | hPa |
| `battery_voltage` | Akkuspannung, drei Nachkommastellen | V |
| `movement_counter` | Bewegungszähler (läuft über), nur Format 5 | – |
| `acceleration_x`, `acceleration_y`, `acceleration_z` | Beschleunigung | mG |
| `tx_power` | Sendeleistung des Sensors, nur Format 5 | dBm |
| `measurement_sequence` | Laufnummer der Messung, nur Format 5 | – |
| `rssi` | Signalstärke am Adapter | dBm |
| `bus_fault` | `ON`/`OFF`: dieser Sensor ist gestört (Abschnitt 4) | – |

* **Drosselung:** Die Sensoren senden etwa jede Sekunde. Je Sensor gehen **höchstens alle `ruuvi.interval` Sekunden** (Standard 10 s, einstellbar 1..3600, wirkt nach Neustart: `cfg set ruuvi.interval 30`) neue Werte nach MQTT, und nur, wenn seitdem ein neues Werbepaket kam. Nach einem (erneuten) Verbinden mit dem Broker
  werden die letzten Werte sofort erneut gesendet, ein Sensor nach dem anderen.
* **Nicht verfügbare Werte** (der Sensor meldet sie als „ungültig“, zum Beispiel bei einem Messfehler) werden nicht veröffentlicht. Format 3 kennt keine Sendeleistung, keinen Bewegungszähler und keine Laufnummer.
* `bus_fault` je Sensor kommt nur bei Änderung (und nach jedem Verbinden).

### Home Assistant

Je belegtem Platz erscheint **ein eigenes Gerät „Ruuvi XXXX“** (XXXX = die letzten zwei Bytes der MAC, wie sie Ruuvi selbst benennt), verbunden mit dem Adapter und mit der Bluetooth-Adresse als Verbindung. Es hat
zehn Entitäten: **Temperature**, **Humidity**, **Pressure**, **Battery** (Diagnose), **Signal strength** (Diagnose), **Movement counter** (Diagnose), **Acceleration X/Y/Z** (in mG, mit Pfeil-Symbol je Achse) und den
Binärsensor **Bus fault** (Problem, Diagnose). Im Gerät steht als Firmware die Version des Ruuvi-Treibers im Adapter. Die Sendeleistung und die Laufnummer gibt es nur in MQTT und RS485. Home Assistant zeigt Sensoren
mit Einheit nicht im Logbuch („Aktivität“); dort erscheint beim Ruuvi nur **Bus fault**, wenn er wechselt. Ein Sensor, der 120 s lang keine Werte mehr liefert, wird in Home Assistant „nicht verfügbar“. Nicht belegte Plätze werden entfernt (leere retained Nachricht).

## 3. RS485 (`Ca`, Adresse 1)

Das Gerät hat keine Einstellungen, deshalb `Ca` ([RS485.md](RS485.md), Abschnitt „CA und Ca“): Schreiben wird mit `0x01` abgewiesen. Die Funktion ist **`0x10 + Platz · 16 + Feld`** mit Platz 0..7 (Sensor 1..8) und
dem Feld aus der Tabelle. Die Antwort hat den Rahmen `00 01 <Funktion> <Länge> <Daten> 0D`; alle Zahlen sind MSB zuerst. Fehlt ein Wert („nicht verfügbar“), steht der größte (vorzeichenlos) bzw. kleinste
(vorzeichenbehaftet) Wert: `0x8000` bei 16 Bit mit Vorzeichen, `0xFFFF` bei 16 Bit ohne, `0xFF` bei 8 Bit ohne, `0x80` bei 8 Bit mit Vorzeichen.

| Feld | Länge | Inhalt | Einheit |
|---|---|---|---|
| `0` | 21 | **alle Werte** (Aufbau unten) | |
| `1` | 2 | Temperatur, int16 | 0,01 °C |
| `2` | 2 | Luftfeuchte, uint16 | 0,01 % |
| `3` | 2 | Luftdruck, uint16 | 0,1 hPa |
| `4` | 2 | Akkuspannung, uint16 | mV |
| `5` | 1 | Bewegungszähler, uint8 | |
| `6` | 1 | Signalstärke, int8 | dBm |
| `7` | 2 | Alter: Sekunden seit dem letzten Werbepaket, uint16 (höchstens 65534) | s |
| `8` | 6 | Beschleunigung X, Y, Z, je int16 | mG |
| `9` | 1 | Sendeleistung, int8 | dBm |
| `10` | 2 | Laufnummer, uint16 | |

**Feld 0** liefert alles auf einmal (21 Bytes): Temperatur (2), Luftfeuchte (2), Luftdruck (2), Akku (2), Beschleunigung X, Y, Z (6), Bewegungszähler (1), Laufnummer (2), Sendeleistung (1), Signalstärke (1), Alter (2).

Fehler: `0x0F`: von diesem Sensor kam noch kein Werbepaket, `0x0E`: der Platz ist nicht belegt oder das Feld unbekannt. Adresse 0 ([RS485.md](RS485.md)): Funktion 0 = Bit 1 gesetzt, solange das Gerät läuft, Funktion 1 = Bit 1
gesetzt bei BT-Busfehler. Die **Meta-Funktionen** des Geräts: `0x01` online = mindestens ein Sensor hat Daten geliefert und meldet sich noch, `0x02` Busfehler = mindestens ein Sensor ist gestört.

Beispiele (Sensor 1 mit Temperatur 24,30 °C, 53,49 %, 1000,4 hPa):

| Anfrage | Bedeutung | Antwort |
|---|---|---|
| `#:Ca69888#` | Sensor 1, Temperatur (`0x11`) | `00 01 11 02 09 7E 0D` |
| `#:Ca69632#` | Sensor 1, alle Werte (`0x10`) | `00 01 10 15 09 7E 14 E5 27 14 …  0D` |
| `#:Ca71424#` | Sensor 1, Alter (`0x17`) | `00 01 17 02 00 06 0D` (6 s) |
| `#:Ca73984#` | Sensor 2, Temperatur (`0x21`) | `0F 01 21 00 1B` (noch nichts empfangen) |

## 4. Busfehler

Ein Sensor gilt als **gestört**, wenn **30 s lang kein gültiges Werbepaket** von ihm kam, gerechnet ab dem Start, solange noch keines kam. Ein gültiges Paket löscht den Fehler. Pakete, die sich nicht dekodieren lassen
(andere Formate, Scan-Antworten ohne Messwerte), zählen nicht als Lebenszeichen. Es gibt `<base>/bt/ruuvi/<n>/bus_fault` je Sensor. Der BT-Busfehler des Geräts (`<base>/bt/ruuvi/bus_fault`, `<base>/bt/bus_fault` gesamt, RS485 `CL1`) ist das ODER aller Sensoren: **Ein leerer Akku oder ein Sensor außer Reichweite hält den Fehler und damit die LED dauerhaft an.** Wer das nicht möchte, trägt nur
Sensoren ein, die immer erreichbar sind.

## 5. Grenzen

* Weit entfernte Sensoren oder viele Sensoren in der Nähe können einzelne Werbepakete verlieren; das ist harmlos, solange alle 30 s mindestens eines ankommt.
* Der Scan teilt sich das Funkmodul mit WLAN; er ist deshalb nicht dauernd offen ([BT_DEVICES.md](BT_DEVICES.md), Abschnitt 3).
* Quelle der Datenformate: Ruuvi Innovations, docs.ruuvi.com („Data format 5 (RAWv2)“, „Data format 3 (RAWv1)“).
