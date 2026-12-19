# Master-Devices: Registry, Aktivierung, gemeinsamer LIN-Bus

[🇩🇪 Deutsch](MASTER_DEVICES.md) | [🇬🇧 English](MASTER_DEVICES.en.md)

Im Master-Betrieb können mehrere **Master-Devices** (z. B. ein Dometic-Kühlschrank) gleichzeitig am selben LIN-Bus laufen. Dieses Dokument beschreibt,
wie sie in der Firmware verwaltet werden. Wie man ein neues Gerät baut: [MASTER_HOWTO.md](MASTER_HOWTO.md).

Die Master-Devices der Firmware im Überblick (`master list` zeigt dieselbe Tabelle live):

| Kennung (`dev.<id>`) | Name | LIN-Leitung | Frame-IDs | Topic-Bereich |
|---|---|---|---|---|
| `dom_rc10` | Dometic RC 10 | 19200 8N1, enhanced, Break 13.5 Bit | 0x0B 0x0C | `<base>/master/dom_rc10/…` |
| `alde_3020` | Alde Compact 3020 | 19200 8N1, enhanced, Break 13.5 Bit | 0x1A 0x1B | `<base>/master/alde_3020/…` |
| `alde_3030p` | Alde Compact 3030 Plus | 19200 8N1, enhanced, Break 13.5 Bit | 0x1A 0x1B | `<base>/master/alde_3030p/…` |
| `thet_t2000` | Thetford T2000 | 19200 8N1, enhanced, Break 13.5 Bit | 0x00 0x0B 0x0C | `<base>/master/thet_t2000/…` |
| `thet_n4000` | Thetford N4000 | 19200 8N1, enhanced, Break 13.5 Bit | 0x00 0x0B 0x0C | `<base>/master/thet_n4000/…` |
| `dom_rm10` | Dometic RM 10 | 19200 8N1, enhanced, Break 13.5 Bit | 0x0B 0x0C | `<base>/master/dom_rm10/…` |

## 1. Grundsatz

* Ein Master-Device ist **fester Teil der Firmware**. Alles Gerätespezifische steht als `constexpr` im Quelltext des Geräts: Name, Version, die LIN-Leitung
  (Baudrate, Stoppbits, Prüfsumme, Break, Delimiter), die benutzten Frame-IDs und Verhaltenswerte wie der Lesetakt. Zur Laufzeit ist **nichts** davon änderbar.
* Veränderbar ist **genau ein Wert je Gerät**: der Schalter `dev.<id>` (ein/aus), also der Schlüssel selbst. Er liegt im NVS (`cfg save`), überlebt ein OTA und gilt **nach `reboot`**.
  Standard ist **aus**; im NVS steht nur, was vom Standard abweicht.
* Geändert wird er nur über die **USB-Konsole** (`cfg`). Nicht über RS485, nicht über MQTT oder Home Assistant.
* Ein **inaktives** Gerät wird behandelt, als gäbe es es nicht: kein Busverkehr, keine MQTT-Topics, keine Home-Assistant-Entitäten (frühere werden entfernt).

## 2. Geräte auflisten: `master`

```
master                 alle Geräte der Firmware (Kurzform)
master list <id>       ein Gerät mit Einstellung und Scheduler-Zählern
```

Beispiel:

```
6 Master-Gerät(e) in dieser Firmware (Rolle des Adapters: master)
dom_rc10  Dometic RC 10  v0.1.0
  Leitung: 19200 8N1, enhanced, Break 13.5 Bit | Frame-IDs: 0x0B 0x0C
  Zustand: aus
...
```

Zustände: `aus` · `aktiv` · `aktiv, nach Neustart aus` · `an, nach Neustart aktiv` · `an, nicht gestartet (Adapter läuft nicht als Master)` ·
`an, nicht gestartet (Konflikt mit <id>)`. Der Befehl funktioniert in beiden Rollen (es sind Firmware-Angaben). `master list <id>` zeigt bei einem aktiven Gerät die
Zähler des Schedulers (siehe Abschnitt 6) und **setzt sie danach zurück**: Die Zahlen gelten immer für das Intervall seit der letzten Anzeige (die Zeile nennt dessen Länge, z. B.
`Scheduler (letzte 125 s, danach zurückgesetzt): 250 Läufe, 0 fehlgeschlagen, Verspätung zuletzt 1 ms (max 4 ms), längste Busdauer 52 ms`). So bleiben die Werte klein und lesbar. `master` ohne Argument zeigt keine Zähler und setzt nichts zurück.

## 3. Mehrere Geräte: gleiche Leitung, getrennte Frame-IDs

Mehrere Geräte dürfen aktiv sein, wenn

1. ihre **LIN-Leitung übereinstimmt**: Baudrate, Stoppbits, Standard-Prüfsumme, Break-Länge und Delimiter, und
2. sich ihre **Frame-IDs nicht überschneiden** (als 64-Bit-Maske im Descriptor; die Diagnose-IDs 60..63 benutzen alle und zählen nicht).

Echo-Prüfung, Antwortfaktor und Frame-Abstand (`master.echo`, `master.resp`, `master.gap_ms`) gehören dem Adapter und gelten für alle.

Wer ein Gerät einschalten will, das nicht passt, bekommt beim `cfg set` eine Meldung mit der Lösung und der Wert bleibt aus:

```
cfg set dev.aaa on
'aaa' (19200 8N1, enhanced, Break 13.5 Bit) kann nicht aktiviert werden: nicht verträglich mit aktivierten Geräten: bbb (Leitung 9600 8N2, classic, Break 13.5 Bit).
Diese zuerst deaktivieren (cfg set dev.<id> off).
```

Zuerst die störenden Geräte ausschalten (`cfg set dev.bbb off`), dann das neue einschalten, `cfg save`, `reboot`. Ausschalten geht immer.

**Prüfung beim Start:** Dieselbe Regel gilt noch einmal beim Start (z. B. wenn ein Firmware-Update das Profil eines Geräts ändert). Bei einem Konflikt gewinnt das Gerät,
das in der Tabelle `main/master_devices.cpp` zuerst steht; die anderen starten nicht (Warnung im Log, Zustand „Konflikt“ in `master list`). Im NVS wird nichts gelöscht.
Im **Safe Mode** gelten die Standardwerte, also sind alle Geräte aus und der Bus ist für den Debugger frei.

Master-Devices laufen nur, wenn der Adapter als **Master** läuft. Ist `dev.<id>` gesetzt, der Adapter aber Slave (Rolle `slave`, oder der Master wurde beim Start von der
Bus-Prüfung abgelehnt), zeigt `master list` `an, nicht gestartet (Adapter läuft nicht als Master)`.

## 4. USB-Debugger und die LIN-Leitung

* **Ohne aktives Gerät:** `lin baud/brk/cs` und `master.*` stellen die Leitung ein.
* **Mit aktivem Gerät** übernimmt der Debugger die Leitung der aktiven Geräte (alle haben dieselbe). `lin status` zeigt `Leitung vorgegeben von Master-Gerät(en): <Kennungen>`.
  `lin baud`, `lin brk bits|delim` und `lin cs` mit einem Wert werden mit einem Hinweis **abgelehnt** (Abfragen ohne Wert gehen weiter).
  `cfg set master.baud` usw. bleibt **gespeichert**, wirkt aber erst, wenn kein Gerät aktiv ist (Hinweis bei jedem solchen `cfg set`). Die Werte der Geräte werden **nie**
  in `master.*` übernommen, auch nicht durch `lin echo` und `cfg save`.
* `lin echo`, `master.echo`, `master.resp` und `master.gap_ms` bleiben frei.
* Debugger-Frames, die ein aktives Gerät stören können (`lin tx`, `txrx`, `txtx`, `hdr`), werden mit einer Warnzeile gesendet. Lesen (`lin rx`) stört nicht.

## 5. Home Assistant

Der Adapter meldet **nur aktive** Master-Devices. Für **inaktive** Geräte veröffentlicht er bei jedem Verbinden **leere retained Nachrichten** auf den Discovery-Topics
der Entitäten (wie bei `ota.mqtt` aus). So verschwinden früher angelegte Entitäten aus Home Assistant. Jedes aktive Gerät erscheint als eigenes HA-Gerät.
Das Gerät `dom_rc10` bringt 13 Entitäten mit, `alde_3020` 17, `alde_3030p` 14, `thet_t2000` 9, `thet_n4000` 13 und `dom_rm10` 9 (Listen in [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md), Abschnitt 10).

**MQTT-Topics:** Ein Gerät, das Werte veröffentlicht und Befehle annimmt, erbt zusätzlich von `MqttDevice` (`main/master_device_mqtt.h`) und meldet sich im Descriptor (`mqtt_of`). `MasterMqtt` legt
seine Topics unter `<base>/master/<id>/…` an, abonniert die Befehle, reicht sie in die Main-Loop weiter und veröffentlicht die Werte (mit Wiederholung, wenn der Broker nicht annimmt). Das Gerät kennt nur Endstücke wie `state` oder `power/set`.
Schnittstelle und Topics des Kühlschranks: [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md), Abschnitt 10.

**RS485 (`CM`):** Ein Gerät, das sich auch über RS485 bedienen lässt, erbt zusätzlich von `Rs485Device` (`main/rs485_device.h`) und meldet sich im Descriptor mit einer **festen Adresse** `rs485_id` (1..14 ohne 13, eindeutig,
ändert sich nie) und dem Hook `rs485_of`. Der Befehl `CM` ([RS485.md](RS485.md)) adressiert das Gerät über diese Nummer, das Gerät legt seine Funktionen selbst fest. Adressen: `dom_rc10` = 1, `alde_3020` = 2, `alde_3030p` = 3, `thet_t2000` = 4, `thet_n4000` = 5, `dom_rm10` = 6. Master 0 ist der Adapter: `#:CM#` listet die aktiven Master als Bitmaske. Die Slave-Geräte benutzen dieselbe Schnittstelle (`Rs485Device`) mit dem Befehl `CS` und eigenem Adressraum ([SLAVE_DEVICES.md](SLAVE_DEVICES.md)).

**Hinweis:** Läuft im Slave-Betrieb eine Slave-Emulation (`dev.inetbox` an), wird diese Aufräum-Nachricht nicht gesendet. Entitäten, die ein früherer Master-Lauf angelegt hat
(z. B. die des Kühlschranks), bleiben dann stehen, bis der Adapter ohne eingeschaltetes Slave-Device (passiv) oder als Master mit ausgeschaltetem Gerät (`dev.<id>` aus) neu gestartet ist.

## 6. Scheduler

Mehrere Geräte teilen sich einen Bus. Im Master-Task fragt der **Scheduler** (`LinMaster::run_devices`, `components/lin_master/lin_scheduler.cpp`) alle aktiven Geräte mit
`next(now_ms, Slot*)`: Was wollt ihr als Nächstes auf den Bus? Ein **Slot** ist eine Sequenz aus 1..8 Schritten (läuft in **einem** Bus-Auftrag, ohne fremden Verkehr dazwischen),
eine **Priorität** (0 = höchste) und der Zeitpunkt, an dem sie fällig war. Der Scheduler wählt unter den bereiten Slots den mit der kleinsten Priorität (bei Gleichstand reihum), führt
**genau eine** Sequenz aus und meldet das Ergebnis mit `on_done()`. Ein Gerät blockiert nie selbst auf dem Bus.

Je Gerät zählt der Scheduler: ausgeführte Sequenzen, fehlgeschlagene, Verspätung (zuletzt und größte, Start minus Fälligkeit) und die längste Busdauer. Sie erscheinen in
`master list <id>`; damit sieht man am Gerät, ob sich Geräte ins Gehege kommen. Jede Anzeige beginnt die Zähler (und den Zeitraum) von vorn; sie liegen nur im RAM und beginnen auch nach jedem Neustart bei 0.

Bewusst **nicht** gebaut: Fristen, geschätzte Busdauer, Zeitpläne mit vielen Frames. Das Interface (`Slot`) lässt sich später um solche Felder erweitern, ohne die Geräte umzuschreiben.
Der Debugger ruft `execute()` weiter direkt auf (Bus-Mutex) und ist kein Gerät der Registry.

## 7. Aufbau im Code

| Datei | Inhalt |
|---|---|
| `main/master_registry.*` | Descriptor (`MasterDeviceDesc`), Verträglichkeit, Schreibwächter `check_master_enable`, Auswahl `resolve_master_devices`, Zustände, Discovery (reine Logik) |
| `main/master_devices.*` | Tabelle der Geräte in dieser Firmware (Reihenfolge = Vorrang bei Konflikten) |
| `main/master_device_mqtt.h` | `MqttDevice`: MQTT-Schnittstelle eines Geräts (Befehls-Endstücke, Befehl annehmen, Werte liefern) |
| `main/rs485_device.h` | `Rs485Device`: RS485-Schnittstelle eines Geräts (Meta-Werte, Funktionen lesen/schreiben, Schreibstatus) |
| `main/dometic_proto.*` | Dometic-Kühlschrank: Protokoll als reine Funktionen (Status dekodieren, Steuerframe, Fehlertexte, JSON, RS485-Statuswort) |
| `main/dometic_fridge.*` | Gerät `dom_rc10`: Profil und IDs als `constexpr`, Status lesen, Schreiben mit SYNC-Impuls, `MqttDevice`, `Rs485Device` |
| `main/dometic_discovery.cpp` | Home-Assistant-Discovery des Kühlschranks |
| `main/alde_proto.*` | Alde-Heizung (CI-Bus): Protokoll als reine Funktionen (Status dekodieren, Steuerframe, Anmeldeframe, Eingaben, JSON, RS485-Statuswort), siehe [CIBUS_ALDE.md](CIBUS_ALDE.md) |
| `main/alde_ci.*` | Geräte `alde_3020` und `alde_3030p`: ein Code, zwei Descriptoren (gleiche Frame-IDs, schließen sich aus); Anmelden, Lesen, Lesen-Ändern-Schreiben mit Rücklesen, `MqttDevice`, `Rs485Device` |
| `main/alde_discovery.cpp` | Home-Assistant-Discovery der Alde-Heizung (3020: 17, 3030 Plus: 14 Entitäten) |
| `main/thetford_proto.*` | Thetford-Kühlschrank (CI-Bus): Protokoll als reine Funktionen (Status dekodieren, Steuerframe, Fehlertexte, JSON, RS485-Statuswort), siehe [CIBUS_THETFORD.md](CIBUS_THETFORD.md) |
| `main/thetford_fridge.*` | Geräte `thet_t2000` und `thet_n4000` (Klasse `ThetfordFridge`): ein Code, zwei Descriptoren (gleiche Frame-IDs, schließen sich aus, ebenso mit `dom_rc10`); Wecken, Lesen mit Prüfsummenerkennung, Lesen-Ändern-Schreiben mit Rücklesen, `MqttDevice`, `Rs485Device` |
| `main/thetford_discovery.cpp` | Home-Assistant-Discovery der Thetford-Kühlschränke (T2000: 9, N4000: 13 Entitäten) |
| `main/dometic_absorber_proto.*` | Dometic-Absorberkühlschrank RM 10 (CI-Bus): Protokoll als reine Funktionen (Status dekodieren, Fehlertexte, JSON, RS485-Statuswort), siehe [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md), Teil 2 |
| `main/dometic_absorber.*` | Gerät `dom_rm10` (Klasse `DometicAbsorber`): nur lesen; Lesen mit Prüfsummenerkennung, `MqttDevice` ohne Befehle, `Rs485Device` nur lesbar. Eigenes Gerät neben `DometicFridge` (`dom_rc10`): gleiche Frame-IDs, anderes Byte-Layout, schließen sich aus |
| `main/dometic_absorber_discovery.cpp` | Home-Assistant-Discovery des Dometic-Absorbers (9 Entitäten, alle nur lesend) |
| `main/master_commands.*` | Konsolenbefehl `master` |
| `components/lin_master/lin_profile.h` | `LinProfile`, Frame-ID-Masken |
| `components/lin_master/lin_scheduler.cpp` | Scheduler, Zähler |

Die **Kennung** (`id`) hat 1..11 Zeichen aus `a-z 0-9 _` (Anfang Buchstabe), weil der Schlüssel `dev.<id>` höchstens 15 Zeichen haben darf (NVS-Grenze, `dev.` sind 4 Zeichen). Ein `static_assert` beim
Gerät bricht den Build bei einer zu langen Kennung ab.

Der Schalter liegt im eigenen Namensraum `dev.`; die Kennungen stehen fest im Quelltext. Dadurch kann ein Geräteschlüssel nicht mit `wifi.enable`, `mqtt.enable` oder einem anderen festen Schlüssel kollidieren. Ein fester Schlüssel mit dem Präfix `dev.` ist deshalb nicht erlaubt.

Der Schalter gilt für die Master-Rolle (`cfg list`: „(Master-Gerät)“). Steht dieselbe Kennung auch in der Slave-Tabelle (dasselbe Gerät), gilt er in beiden Rollen („(Master- und Slave-Gerät)“), siehe [SLAVE_DEVICES.md](SLAVE_DEVICES.md).
