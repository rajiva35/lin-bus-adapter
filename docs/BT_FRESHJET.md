# BT-Device `freshjet`: Dometic FreshJet (Dachklimaanlage)

[🇩🇪 Deutsch](BT_FRESHJET.md) | [🇬🇧 English](BT_FRESHJET.en.md)

Der Adapter koppelt, verbindet verschlüsselt, liest die Werte, sendet Befehle und stellt beides über MQTT (mit Home-Assistant-Discovery) und RS485 bereit.

Vorgesehen für FreshJet FJX4, FJX7 und FJZ7. Die Anlage braucht **eine feste Verbindung** (einer von 3 Plätzen, [BT_DEVICES.md](BT_DEVICES.md)). Solange der Adapter verbunden ist, kann die Dometic-App nicht verbinden.

## 1. Einschalten und koppeln

```
bt scan 30                              MAC suchen (Name beginnt mit SHE_)
cfg set freshjet.mac AA:BB:CC:DD:EE:FF
cfg set dev.freshjet on
cfg save
reboot
```

An einer echten Anlage vor dem ersten Verbinden am Bedienteil **+ und − 3 s** halten (Kopplungsmodus). Der Simulator braucht das nicht. Der Schlüssel bleibt im Adapter gespeichert (NVS).
**Kopplung zurücksetzen:** `cfg set freshjet.mac ""` löscht sofort alle gespeicherten Schlüssel (auch ohne `cfg save`, und auch wenn die Adresse schon leer war). `cfg reset freshjet.mac` und `cfg reset all` tun dasselbe.
Die laufende Verbindung wird getrennt, neu gekoppelt wird erst nach einem Neustart:

```
cfg set freshjet.mac ""
cfg set freshjet.mac AA:BB:CC:DD:EE:FF
cfg save
reboot
```

**Automatisch:** Passt der Schlüssel nicht mehr (z. B. Simulator nach `forget`), scheitert das Verschlüsseln mit Ergebnis 573 (MIC failure). Nach dreimal in Folge löscht der Adapter den Schlüssel dieser Anlage und koppelt beim nächsten Versuch neu (eine echte Anlage muss dafür im Kopplungsmodus sein). Meldet die Anlage selbst, dass sie keinen Schlüssel hat, löscht er sofort.

## 2. Was auf der Konsolenausgabe zu sehen ist

`log level debug`, dann:

| Meldung | Bedeutung |
|---|---|
| `FreshJet …: verbunden und verschlüsselt` | Kopplung und Suche der Merkmale sind gelungen |
| `FreshJet …: power=1 … room=23.5 …` | gemeldete Werte, nach Änderungen |
| `Heap FreshJet …` | freier Heap vor dem Koppeln, danach und nach den ersten Werten |
| `FreshJet …: gesicherte Verbindung gescheitert` | die Verbindung wird getrennt und später erneut versucht |
| `Gesicherte Verbindung: Schritt N, Ergebnis R` | Schritt 1 Verschlüsseln, 2 Schreibmerkmal, 3 Meldemerkmal, 4 Deskriptor, 5 Meldungen einschalten; Ergebnis 0 = gelungen |

Werte: `power` 0/1, `mode` 0 Kühlen, 1 Heizen, 2 Lüften, 3 Auto, 4 Trocknen, `fan` 0 niedrig, 1 mittel, 2 hoch, 3 Turbo, 5 Auto, `set` und `room` in °C, `limit` nur FJZ (0..3 = 4..7 A, 7 = unbegrenzt).

## 3. MQTT (`<base>/bt/freshjet/…`, retained)

| Topic | Wert | Befehl `…/set` |
|---|---|---|
| `connected` | `ON`/`OFF` (verschlüsselt verbunden und Status empfangen) | – |
| `power` | `ON`/`OFF` | `ON`/`OFF` |
| `mode` | `off`, `cool`, `heat`, `fan_only`, `auto`, `dry` | ebenso; eine Betriebsart schaltet die Anlage mit ein |
| `target_temperature` | °C | 16 bis 31, ganze Grad |
| `temperature` | Raumtemperatur, °C | – |
| `fan_mode` | `low`, `medium`, `high`, `turbo`, `auto` | ebenso |
| `fan_percent` | Lüfter, % | – |
| `preset` | `none`, `sleep` | ebenso |
| `light_indoor`, `light_outdoor` | `ON`/`OFF` | `ON`/`OFF` |
| `current_limit` | nur FJZ: `4 A`, `5 A`, `6 A`, `7 A`, `unlimited` | ebenso |
| `bus_fault` | `ON`/`OFF`: 90 s keine Meldung; wird auch ohne Verbindung gemeldet | – |

In Home Assistant: Klima, zwei Lichter, Raumtemperatur, Lüfter %, `Connected`, `Bus fault`. **`Current limit` erscheint erst, wenn die Anlage den Wert meldet.**
Ein Befehl gilt als angekommen, wenn die Anlage den Wert zurückmeldet (nach 1 s fragt der Adapter nach). Ohne Bestätigung nach 8 s: Meldung im Log, der alte Stand wird erneut gesendet.

## 4. RS485 (`CA`, Adresse 3)

| Funktion | Inhalt | Schreiben |
|---|---|---|
| `0x10` | Ein/Aus | 0/1 |
| `0x11` | Betriebsart: 0 Kühlen, 1 Heizen, 2 Lüften, 3 Auto, 4 Trocknen (schaltet nicht ein) | 0..4 |
| `0x12` | Sollwert, °C | 16..31 |
| `0x13` | Lüfter: 0 niedrig, 1 mittel, 2 hoch, 3 Turbo, 5 Auto | ebenso |
| `0x14` | Schlafmodus | 0/1 |
| `0x15`, `0x16` | Licht innen, außen | 0/1 |
| `0x17` | Strombegrenzung (nur FJZ): 0..3 = 4..7 A, 7 = unbegrenzt | ebenso |
| `0x18` | Raumtemperatur, 0,1 °C | – |
| `0x19` | Lüfter, % | – |

Meta-Funktionen (Online, Busfehler, Schreibstatus) und Rahmen: [BT_DEVICES.md](BT_DEVICES.md), [RS485.md](RS485.md).

## 5. Simulator

`tools/freshjet_sim` macht aus einem **zweiten Adapter-Board** eine nachgeahmte FreshJet. Board am Tisch betreiben, nicht am LIN- oder RS485-Bus.

```
tools/freshjet_sim/flash.sh /dev/ttyUSB1
```

Aufspielen und Rückweg wie beim [Kühlbox-Simulator](COOLER_SIM.md): nur in den unbenutzten OTA-Slot, **kein `idf.py flash`**. Der Simulator zeigt beim Start seine MAC.

| Befehl | Wirkung |
|---|---|
| `show` | alle Werte und welche abonniert sind |
| `room 19.5` | Raumtemperatur setzen (sonst wandert sie alle 10 s) |
| `set 3 1` | Parameter (hex) auf einen Wert setzen |
| `drop` | Verbindung trennen |
| `model fjx` / `model fjz` | ohne bzw. mit Strombegrenzung (wirkt nach `drop`) |
| `forget` | gespeicherte Kopplung löschen (danach am Adapter zurücksetzen, Abschnitt 1) |
| `back` | Adapter-Firmware starten |

Anders als die echte Anlage nimmt der Simulator jederzeit eine Kopplung an. Er beruht auf denselben Annahmen wie der Adapter und zeigt nicht, ob die echte Anlage so spricht.
