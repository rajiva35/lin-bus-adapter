# BT-Devices `dimes`, `mopeka`, `mopeka_std`, `senso4s`, `truma_lc`: Gasfüllstand

[🇩🇪 Deutsch](BT_GAS.md) | [🇬🇧 English](BT_GAS.en.md)

Die vier Devices `dimes`, `mopeka`, `mopeka_std` und `senso4s` lesen die Werbepakete von BLE-Gasfüllstandssensoren **passiv** mit: keine Verbindung, kein Verbindungsplatz, kein Senden. Je Device sind bis zu **8 Sensoren** möglich
([BT_DEVICES.md](BT_DEVICES.md)).

> Die Dekoder folgen veröffentlichten Protokollbeschreibungen. Vergleiche die Werte beim ersten Einsatz mit dem tatsächlichen Inhalt der Flasche. Die Anzeige ersetzt keine Sicherheitseinrichtung.

| Kennung | Sensoren | RS485 |
|---|---|---|
| `dimes` | Rotarex DIMES / SRG WAVE | `Ca` 4 |
| `mopeka` | Mopeka Pro Check, Pro Plus, Pro-200, TD40/TD200, Pro Check Universal, Lippert BottleCheck | `Ca` 5 |
| `mopeka_std` | Mopeka Standard (Std Check, XL, eTrailer) | `Ca` 6 |
| `senso4s` | Senso4s Flaschenwaage Basic und Plus | `Ca` 7 |
| `truma_lc` | Truma LevelControl (kurze Verbindung je Messung, Abschnitt 1) | `Ca` 9 |

Schalter `dev.<Kennung>`, Sensoren `<Kennung>.mac`, MQTT `<base>/bt/<Kennung>/<Platz>/…`.

## 1. Einschalten

```
bt scan 30                                   MAC suchen; erkannte Sensoren sind markiert
cfg set mopeka.mac AA:BB:CC:DD:EE:01         11-kg-Flasche (Standard)
cfg set mopeka.mac AA:BB:CC:DD:EE:02 6kg
cfg set dev.mopeka on
cfg save
reboot
```

Jeder Aufruf legt **einen** Sensor an oder ändert ihn. `cfg set mopeka.mac <MAC> off` entfernt ihn, `cfg set mopeka.mac ""` alle. Jeder Sensor behält seinen Platz 1..8.

| Angabe hinter der MAC | Gilt für | Wirkung |
|---|---|---|
| `6kg`, `11kg`, `14kg` | Mopeka | Höhen leer/voll: 38/336, 38/366, 38/467 mm (europäische Stahlflaschen) |
| `<leer>-<voll>`, z. B. `38-254` | Mopeka | eigene Flaschen oder Tanks, Höhen in mm; kein Restinhalt in kg |
| `<n>kg`, 1..50 | Senso4s | Füllmenge der Flasche, nur für den Restinhalt in kg |

| Einstellung | Bedeutung |
|---|---|
| `dimes.pub`, `mopeka.pub`, `mopeka_std.pub`, `senso4s.pub` | Mindestabstand neuer Werte je Sensor in Sekunden (Standard 10, 1..3600) |
| `mopeka_std.lpg` | Propananteil in % (Standard 100, Rest Butan); bestimmt die Schallgeschwindigkeit |

Einstellungen und Sensoren wirken nach einem Neustart.

### Rotarex DIMES

```
cfg set dimes.mac AA:BB:CC:DD:EE:01            Tanktyp camping_cylinder (Standard)
cfg set dimes.mac AA:BB:CC:DD:EE:02 tank
cfg set dev.dimes on
```

Stelle **Tanktyp** und **Region** wie in der ROTAREX-DIMES-App ein, sonst weicht die Anzeige ab. Tanktypen: `camping_cylinder`, `camping_smart`, `camping_tank`, `cylinder`, `tank`. Die Region ist `dimes.eu` (1 = Europa,
Standard; 0 = andere). Aus dem Rohwert (`raw_level`) wird `level`:

| Tanktyp | Europa | andere |
|---|---|---|
| `camping_tank` | Rohwert + 1 (100 bleibt 100) | wie Europa |
| `camping_smart` | Rohwert | Rohwert |
| `camping_cylinder`, `cylinder`, `tank` | Rohwert · 0,7 + 14,07, gerundet | Rohwert |

In Europa reicht die Anzeige bei den letzten drei Typen deshalb von 14 bis 84 %. Einen Restinhalt in kg liefert `dimes` nicht. Direkt nach einem Batteriewechsel zählen die Pakete erst ab der ersten Messung.

### Truma LevelControl

```
cfg set truma_lc.mac AA:BB:CC:DD:EE:01 11kg
cfg set dev.truma_lc on
```

LevelControl sendet keine Werte im Werbepaket. Der Adapter verbindet sich deshalb für jede Messung (ohne Pairing), stößt sie an, liest sie nach etwa 3 Sekunden und trennt wieder.

- `truma_lc.poll`: Sekunden zwischen zwei Messungen je Sensor (Standard 600, 60..3600). Jede Messung kostet Sensorbatterie. Nach einem Fehlschlag folgt der nächste Versuch nach 60 Sekunden.
- Alle LevelControl-Sensoren zusammen belegen **einen** der 3 Verbindungsplätze und werden nacheinander gelesen.
- Verbunden wird frühestens 30 Sekunden nach dem Start und nur bei genügend freiem Speicher ([BT_DEVICES.md](BT_DEVICES.md)).
- `<n>kg` ist optional: Damit wird `gas_mass` aus dem Füllstand berechnet, sonst gilt der Wert des Sensors.
- Während einer Messung kann sich die Truma-App nicht mit dem Sensor verbinden. Verbindet sich die App zuerst, meldet der Adapter nach Ablauf der Frist einen Busfehler.
- Busfehler: drei verpasste Messungen, frühestens nach 30 Minuten.

**Meldungen (Konsole):**

- Nach 3 Fehlversuchen in Folge erscheint einmal die Warnung `LevelControl <MAC> liefert keine Messung (<Grund>)`, nach der nächsten gelungenen Messung `LevelControl <MAC> misst wieder`. Einzelne Aussetzer bleiben bei Stufe `info` still.
- Bei `log level debug` zusätzlich jede Messung (Füllstand, Gas, Batterie, Temperatur) und jeder Fehlversuch mit Grund.
- Ein Sensor, der gar nicht wirbt (aus, außer Reichweite), löst keinen Verbindungsversuch und damit keine Warnung aus; dafür gibt es den Busfehler (Abschnitt 4).

**Status in `bt list truma_lc`:** `letzte Messung vor … s, nächste in … s`, nach einem Fehlschlag `nächster Versuch in … s`, bei fälliger Messung ohne freie Verbindung `Messung fällig, wartet auf die Verbindung`.

## 2. Werte

| Topic | Wert | Vorhanden bei |
|---|---|---|
| `level` | Füllstand in %, eine Nachkommastelle | allen |
| `gas_mass` | Restinhalt in kg | Flaschengröße angegeben; LevelControl immer |
| `battery` | Batterie in % | allen |
| `temperature` | Temperatur am Sensor, °C | Mopeka, LevelControl |
| `height` | Höhe des Flüssiggases, mm | Mopeka |
| `quality` | Messqualität 0..3 (Mopeka Standard: 0 oder 3) | Mopeka, LevelControl |
| `raw_level` | Rohwert 0..100 des Sensors | DIMES |
| `status` | siehe unten | allen |
| `rssi` | Signalstärke, dBm | allen |
| `bus_fault` | `ON`/`OFF` | allen |

Bei **Mopeka** ist `level` der Anteil zwischen den Höhen „leer“ und „voll“. Eine Messung zählt ab Qualität 2; darunter bleiben `level` und `height` auf dem letzten Stand und `status` ist `low quality`.

Bei **Senso4s** ist `level` der Wert der Waage. `status`: `ok`, `not ready` (Waage nullen oder Flasche aufsetzen), `setup error`, `battery empty`, `motion`, `incline`, `temperature`, `disturbed`. Liefert die
Waage keinen Füllstand, bleibt der letzte stehen.

Home Assistant legt je belegtem Platz ein Gerät an. Ohne neue Werte werden die Messwerte nach 30 Minuten „nicht verfügbar“.

## 3. RS485 (`Ca`, Adresse 4, 5, 6, 7 oder 9)

Nur Lesen. Funktion = **`0x10 + Platz · 16 + Feld`**, Platz 0..7. Zahlen MSB zuerst.

| Feld | Länge | Inhalt | unbekannt |
|---|---|---|---|
| `0` | 14 | die Felder 1, 2, 3, 4, 5, 6, 7, 8, 9 hintereinander | |
| `1` | 2 | Füllstand, 0,1 % | `0xFFFF` |
| `2` | 2 | Restinhalt, 0,1 kg | `0xFFFF` |
| `3` | 1 | Batterie, % | `0xFF` |
| `4` | 2 | Temperatur, int16, 0,1 °C | `0x8000` |
| `5` | 1 | Signalstärke, int8, dBm | |
| `6` | 2 | Alter in Sekunden (höchstens 65534) | |
| `7` | 1 | Status: 0 `ok`, 1 `low quality`, 2 `not ready`, 3 `setup error`, 4 `battery empty`, 5 `motion`, 6 `incline`, 7 `temperature`, 8 `disturbed` | |
| `8` | 1 | Qualität | `0xFF` |
| `9` | 2 | Höhe, mm | `0xFFFF` |
| `10` | 1 | DIMES: Rohwert (nicht in Feld `0`) | `0xFF` |

Fehler: `0x0F` noch nichts empfangen, `0x0E` Platz nicht belegt oder Feld unbekannt.

## 4. Busfehler

Ein Sensor gilt als gestört, wenn **30 Minuten** lang kein gültiges Paket kam. `<base>/bt/<Kennung>/<Platz>/bus_fault` gilt je Sensor; der Busfehler des Devices ist die ODER-Verknüpfung aller Plätze.

## 5. Herkunft

Die Dekoder sind für dieses Projekt neu geschrieben. Die Protokolle stammen aus:

- Rotarex DIMES: [rotarex-dimes-ble](https://github.com/Rotarex-Innovation/rotarex-dimes-ble) von **Rotarex** (MIT): Paketaufbau und Umrechnung
- Truma LevelControl: [HAOS-Truma-Levelcontrol-Integration](https://github.com/cyclemat/HAOS-Truma-Levelcontrol-Integration) von **cyclemat** (GPL-3.0): GATT-Aufbau, Schlüssel und Werte
- Mopeka Pro: [mopeka-iot-ble](https://github.com/Bluetooth-Devices/mopeka-iot-ble)
- Mopeka Standard: die Komponente `mopeka_std_check` von [ESPHome](https://github.com/esphome/esphome)
- Senso4s: [senso4s_ble](https://github.com/ksanislo/senso4s_ble) von **Ken Sanislo**

## 6. Simulator

Eine zweite LIN-Bus Adapter Box kann Sensoren nachbilden:

```
tools/sensor_sim/flash.sh <Port>
tools/sensor_sim/flash.sh <Port> back
```

Es sendet nacheinander als Mopeka Pro, Mopeka Standard, Senso4s, Govee H5075, Govee H5179 ([BT_GOVEE.md](BT_GOVEE.md)), Rotarex DIMES und Truma LevelControl (verbindbar, mit GATT-Dienst), jeden mit eigener Adresse `C0:51:4D:00:00:01` bis `…:07`. Die Werte des H5179 stehen nur
in der Scan-Antwort. Konsole (115200 Baud): `cfg` zeigt die passenden Zeilen für den Adapter, `0`–`100` setzt den Füllstand, `auto` lässt ihn von 100 % nach 0 % laufen (alle 5 s ein Prozent), `back` startet wieder
den Adapter. Die Govee-Temperatur folgt dem Füllstand (100 % = 30,0 °C).

Der Simulator folgt denselben Protokollbeschreibungen wie die Dekoder. Er prüft den Empfangsweg, nicht, ob echte Sensoren so senden.
