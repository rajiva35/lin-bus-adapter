# BT-Device `govee`: Govee-Thermometer

[🇩🇪 Deutsch](BT_GOVEE.md) | [🇬🇧 English](BT_GOVEE.en.md)

Das BT-Device `govee` liest die Werbepakete von bis zu **8 Govee-Thermometern/Hygrometern** ohne Verbindung und ohne Verbindungsplatz ([BT_DEVICES.md](BT_DEVICES.md)).

> Die Dekoder folgen veröffentlichten Protokollbeschreibungen. Vergleiche die Werte beim ersten Einsatz mit der Anzeige am Gerät oder in der Govee-App.

| | |
|---|---|
| Kennung | `govee` |
| Modelle | H5072, H5074, H5075, H5100, H5101, H5102, H5104, H5174, H5177, H5179 |
| Schalter | `dev.govee` |
| MACs | `govee.mac`: eine bis acht MAC-Adressen, mit Komma getrennt |
| MQTT | `<base>/bt/govee/<Platz>/…` |
| RS485 | **`Ca`**, Adresse **8** (nur Daten) |

## 1. Aktiver Scan

H5179 und manche neuere Modelle senden die Werte nur in der **Scan-Antwort**. Solange `govee` läuft, scannt der Adapter deshalb **aktiv**: Er sendet Scan-Anfragen, verbindet sich aber nicht. Ohne `govee`
hört er nur zu.

## 2. Einschalten

```
bt scan 30                                   MAC suchen (oder in der Govee-App nachsehen)
cfg set govee.mac AA:BB:CC:DD:EE:01,AA:BB:CC:DD:EE:02
cfg set dev.govee on
cfg save
reboot
```

Die Reihenfolge in `govee.mac` legt den Platz 1..8 fest. Solange `govee` noch nicht läuft, zeigt `bt scan` bei manchen Modellen weder Namen noch Markierung.

## 3. Werte

| Topic | Wert |
|---|---|
| `temperature` | Temperatur, °C, eine Nachkommastelle |
| `humidity` | relative Luftfeuchte, %, eine Nachkommastelle |
| `battery` | Batterie, % |
| `rssi` | Signalstärke, dBm |
| `model` | erkanntes Format |
| `bus_fault` | `ON`/`OFF` |

Neue Werte gehen höchstens alle `govee.interval` Sekunden nach MQTT (Standard 10, 1..3600, wirkt nach Neustart). Meldet ein H5072/H5075 oder H510x einen Messfehler, wird das Paket verworfen.

## 4. RS485 (`Ca`, Adresse 8)

Nur Lesen. Funktion = **`0x10 + Platz · 16 + Feld`**, Platz 0..7. Zahlen MSB zuerst.

| Feld | Länge | Inhalt |
|---|---|---|
| `0` | 9 | die Felder 1 bis 6 hintereinander |
| `1` | 2 | Temperatur, int16, 0,01 °C |
| `2` | 2 | Luftfeuchte, uint16, 0,01 % |
| `3` | 1 | Batterie, % |
| `4` | 1 | Signalstärke, int8, dBm |
| `5` | 2 | Alter in Sekunden (höchstens 65534) |
| `6` | 1 | Modell: 1 = H5072/H5075, 2 = H5074, 3 = H510x/H517x, 4 = H5179 |

Fehler: `0x0F` noch nichts empfangen, `0x0E` Platz nicht belegt oder Feld unbekannt.

## 5. Busfehler

Ein Sensor gilt als gestört, wenn **10 Minuten** lang kein gültiges Paket kam.

## 6. Herkunft

Für dieses Projekt neu geschrieben. Die Formate stammen aus [govee-ble](https://github.com/Bluetooth-Devices/govee-ble).

## 7. Simulator

Eine zweite LIN-Bus Adapter Box kann Sensoren nachbilden:

```
tools/sensor_sim/flash.sh <Port>
tools/sensor_sim/flash.sh <Port> back
```

Es sendet nacheinander als Mopeka Pro, Mopeka Standard, Senso4s, Govee H5075, Govee H5179 ([BT_GOVEE.md](BT_GOVEE.md)), und Rotarex DIMES, jeden mit eigener Adresse `C0:51:4D:00:00:01` bis `…:06`. Die Werte des H5179 stehen nur
in der Scan-Antwort. Konsole (115200 Baud): `cfg` zeigt die passenden Zeilen für den Adapter, `0`–`100` setzt den Füllstand, `auto` lässt ihn von 100 % nach 0 % laufen (alle 5 s ein Prozent), `back` startet wieder
den Adapter. Die Govee-Temperatur folgt dem Füllstand (100 % = 30,0 °C).

Der Simulator folgt denselben Protokollbeschreibungen wie die Dekoder. Er prüft den Empfangsweg, nicht, ob echte Sensoren so senden.
