# Kühlbox-Simulator

[🇩🇪 Deutsch](COOLER_SIM.md) | [🇬🇧 English](COOLER_SIM.en.md)

Eine eigene kleine Firmware (`tools/cooler_sim`), mit der ein **zweites Adapter-Board** eine Truma Cooler C44 oder C69 nachahmt. So lässt sich `cooler_c44`/`cooler_c69` ([BT_COOLER.md](BT_COOLER.md)) ohne
Kühlbox prüfen: Verbindung, Befehle, Heap, Anzeige in Home Assistant, Busfehler.

> **Der Simulator beruht auf denselben Annahmen wie der Client.** Er zeigt nicht, ob die echte Kühlbox so spricht. Er ist noch nicht an Hardware gelaufen.

Board am Tisch betreiben, **nicht am LIN- oder RS485-Bus des Fahrzeugs** (der Simulator bedient diese Anschlüsse nicht).

## 1. Aufspielen

In einer ESP-IDF-Shell, ohne offenen seriellen Monitor:

```
tools/cooler_sim/flash.sh /dev/ttyUSB1
```

Das Skript baut den Simulator, prüft die Partitionstabelle auf dem Board und schreibt **nur** in den unbenutzten OTA-Slot. Die laufende Adapter-Firmware, Bootloader und Konfiguration bleiben. Nur die ältere
Firmware im anderen Slot wird überschrieben. **Kein `idf.py flash`** in `tools/cooler_sim`: das kann Adapter-Slot und Bootloader überschreiben.

**Zurück zum Adapter:** am Simulator `back` eingeben, oder `tools/cooler_sim/flash.sh /dev/ttyUSB1 back`. Geht etwas schief, den Adapter wie gewohnt per USB flashen.

## 2. Testen

Beim Start nennt der Simulator (115200 Baud) seine MAC und prüft die Handles. Steht dort `MISMATCH`, versteht der Adapter ihn nicht: bitte die Zeile melden.

Am Adapter:

```
cfg set cooler_c44.mac <MAC des Simulators>
cfg set dev.cooler_c44 on
cfg save
reboot
```

| Eingabe am Simulator | Wirkung |
|---|---|
| `status` | Zustand zeigen |
| `on`, `off`, `turbo on`, `turbo off` | wie eine Taste an der Box |
| `temp <°C> [Zone]` | gemessene Temperatur setzen |
| `set <°C> [Zone]` | Sollwert an der Box ändern |
| `mute on` / `mute off` | nicht mehr antworten (Busfehler nach 30 s) |
| `drop` | Verbindung trennen (der Adapter verbindet neu) |
| `model c44` / `model c69` | Modell wechseln (vor dem Verbinden) |
| `back` | zurück zur Adapter-Firmware |

Empfangene Befehle des Adapters erscheinen als `command: …`. Nach dem Neustart steht der Simulator wieder auf C44, aus.
