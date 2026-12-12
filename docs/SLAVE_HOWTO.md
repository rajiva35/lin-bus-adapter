# Howto: Vom Protokoll zum eigenen Slave-Device (Beispiel: Alde-Heizung, interner Bus)

[🇩🇪 Deutsch](SLAVE_HOWTO.md) | [🇬🇧 English](SLAVE_HOWTO.en.md)

> **Ziel:** Dieses Dokument zeigt den Weg, wie man für einen LIN-Bus, auf dem **ein anderer Teilnehmer Master ist**, ein **Slave-Device** für diesen Adapter baut: vom Mitschneiden des Busses
> (Reverse Engineering) über das Prüfen ohne echtes Gerät bis zur C++-Klasse, die Werte dekodiert und per MQTT und RS485 bereitstellt. Als Beispiel dient die **Alde-Heizung**
> (interner 9600-Baud-Bus, `alde_3020` und `alde_3030p`). Das Howto zeigt nur die **Schritte**; Frames, Bytes und Plausibilitätsgrenzen stehen in [CIBUS_ALDE.md](CIBUS_ALDE.md), Abschnitt 7.

> **Warnung:** Das Protokoll der Alde-Heizung stammt aus Community-Quellen und ist **nicht von Alde veröffentlicht**. Ein Beobachter sendet nichts, ob ein zusätzlicher Teilnehmer einen fremden Bus belastet,
> lässt sich aber nicht allgemein sagen. Beim Beobachter-Eingang an einem GPIO vor dem Anschluss die Pegel messen ([CIBUS_ALDE.md](CIBUS_ALDE.md), Abschnitt 9). **Nachbau auf eigene Gefahr.**

> **Pflege:** Deutsch und Englisch werden **gemeinsam** geändert.

---

## Überblick

Der Weg ähnelt dem des Master-Devices ([MASTER_HOWTO.md](MASTER_HOWTO.md)), mit einem wichtigen Unterschied: Der Adapter ist hier **nicht der Master**. Er hört mit (oder antwortet), und der Takt des Busses
kommt von einem anderen Teilnehmer.

| Phase | Ziel | Werkzeug |
|---|---|---|
| 1. Protokoll sammeln | Baudrate, Stoppbits, Prüfsumme, IDs, Bedeutung der Bytes | Community-Quellen, Anleitung, **Observer/Sniffer** |
| 2. Adapter vorbereiten | Rolle Slave, kein Device, Observer an | `role`, `cfg …` |
| 3. Mitschnitt auswerten | Frames sauber getrennt, Leitung stimmt | Log (Tag `lin_observer`) |
| 4. Ohne echtes Gerät üben | bekannte Frames auf den Bus legen | zweiter Adapter als Master (`lin tx`, `lin repeat`) |
| 5. Dekoder | Bytes → Werte, als reine Funktionen | `alde_bus.*` als Vorlage |
| 6. Descriptor | Kennung, Leitung, Art, RS485-Adresse | `slave_devices.cpp` |
| 7. Verdrahtung | Observer → Dekoder → MQTT/RS485 | `main.cpp` |
| 8. Host-Test | Logik ohne Hardware absichern | `host_test/` |
| 9. Gerätetest | echter Bus, Dauerbetrieb | `slave list`, Log, `status` |

Die Phasen 2 bis 4 macht man **von Hand mit dem Log**. Erst wenn Leitung und Frames am echten Bus stimmen, wird in Phase 5 Code daraus.

## 0. Welche Art von Slave-Device?

Jedes Slave-Device hat eine **Art** (`SlaveKind`, Beschreibung in [SLAVE_DEVICES.md](SLAVE_DEVICES.md), Abschnitt 6):

| Art | Was sie tut | Für ein neues Gerät? |
|---|---|---|
| `RX_ONLY` | liest nur mit, sendet nichts, ein Dekoder macht Werte daraus | **ja, das ist der Weg dieses Howtos** (Vorlage: Alde) |
| `RESPONDER` | liest mit und antwortet auf eingestellte Frame-IDs mit festen Daten | nein: das ist der Prüfstand `dbg_slave` für die Master-Entwicklung |
| `TX_STACK` | vollständiger Slave-Stack mit Antworten auf dem Bus | nein: bisher nur `inetbox`, der LIN-Kern stammt unverändert aus Upstream |

Ein Gerät, das auf dem Bus **antworten** muss, ist damit nicht abgedeckt. Dafür gibt es keinen allgemeinen Baustein außer dem Debug-Slave. Wer so etwas braucht, sollte das vor dem Bauen im
Repository besprechen.

Es ist immer **höchstens ein** Slave-Device aktiv, weil es den UART und den Bustreiber allein benutzt ([SLAVE_DEVICES.md](SLAVE_DEVICES.md), Abschnitt 1).

## 1. Protokoll herausfinden (Reverse Engineering)

Ziel ist eine **Protokollbeschreibung** als eigene Datei im Stil von [CIBUS_ALDE.md](CIBUS_ALDE.md): Quellen, Leitung, Frames Byte für Byte, Wertebereiche und ein **Status je Aussage** („Quelle“ oder
„am Gerät bestätigt“). Alles, was nur aus einer Quelle stammt, gilt als unverifiziert, bis es am Gerät bestätigt ist.

**1.1 Quellen sammeln.** Gerätehersteller veröffentlichen interne Busse selten. Hilfreich sind Community-Projekte und deren Mitschnitte, Service- und Bedienungsanleitungen (Welche Werte zeigt das Servicemenü?) und
Typenschild und Baureihe: Ein Protokoll gilt oft nur für ein Modell, und dieselbe Frame-ID kann je Modell etwas anderes bedeuten (bei Alde der Fall, deshalb gibt es zwei Descriptoren).

**1.2 Selbst mitschneiden.** Der Adapter hört nur mit und sendet nichts:

```bash
role set slave
cfg set slave.observer on       # kein Slave-Device aktiv (Standard)
cfg set slave.baud 9600         # vermutete Leitung, bei Bedarf variieren
cfg set slave.stop 1            # 1 oder 2
cfg set slave.checksum enhanced # classic, enhanced oder enhanced-np
cfg save
reboot
```

Die Frames erscheinen als INFO im Log mit dem Tag `lin_observer` (Format und Einstellungen: [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md), [USB_DEBUGGER.md](USB_DEBUGGER.md), „Observer / Sniffer einrichten“).
Am fremden Bus wird **nur gelesen**; die Verkabelung (gemeinsame Masse, Bustreiber) steht in [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md).

**1.3 Bedeutung der Bytes herausfinden.** Eine Sache am Gerät ändern (Sollwert, Betriebsart, Ein/Aus), die Frames **vorher und nachher vergleichen** und festhalten, welches Byte sich bewegt hat.
Besonders wichtig: Welche Werte lassen sich am Gerät selbst nachprüfen (Anzeige, Servicemenü)? Nur das ist `VERIFIED`; was nur aus Busdaten stammt, ist `MEASURED` (so unterscheidet es der Alde-Dekoder).

**1.4 Festhalten.** Alles in die Protokolldatei: Leitung, IDs, Bytes, Vertrauensstufe, Widersprüche zwischen Quellen. Mitschnitte immer **mit Prüfsumme** und mit Angabe von Gerät und Anschlussstelle.

---

## 2. Adapter vorbereiten (einmalig)

```bash
role set slave
reboot
role                   # zeigt Gewählt und aktiv
```

Ohne eingeschaltetes Slave-Device ist die Slave-Rolle passiv ([SLAVE_DEVICES.md](SLAVE_DEVICES.md), Abschnitt 2). Der Observer allein besitzt dann den UART und benutzt `slave.baud`, `slave.stop` und `slave.checksum`.
Sobald das Device aus Phase 6 gebaut ist, ersetzt sein **festes Profil** diese Werte (sie bleiben gespeichert, wirken aber nicht).

## 3. Mitschnitt auswerten

Eine Zeile je Frame, z. B. `PID 0C      22.05.00.01.00.00.80.80`. Darauf achten:

| Zeile im Log | Bedeutung |
|---|---|
| Frames mit Datenbytes, kein `INVALID` | Leitung und Prüfsumme stimmen |
| viele `INVALID` | falsche Prüfsumme (`classic` ↔ `enhanced` ↔ `enhanced-np`) |
| `partial data received` oder viele Köpfe ohne Antwort (`order no answer`) | Baudrate oder Stoppbits falsch, oder der Master fragt Slaves ab, die nicht antworten |
| gar nichts | falsche Baudrate oder Verkabelung, Bustreiber nicht an |

Wer die Baudrate rät, erkennt die richtige daran, dass Header, Daten und Prüfsummen sauber erscheinen. Ob der Bus ein oder zwei Stoppbits hat (**8N1 oder 8N2**), geben die Quellen vor; im Zweifel beide
ausprobieren und die Zahl der `INVALID`-Zeilen und unvollständigen Frames vergleichen. Das Break kommt am UART als Byte `0x00` an; der Parser erkennt einen Frame an `00 55 <PID mit gültiger Parität>`
und einer Lücke davor.

## 4. Ohne echtes Gerät üben

Ein zweiter Adapter in der **Master-Rolle** (ohne Master-Device) legt echte Frames auf den Bus, mit Break, Sync und Prüfsumme. So testet man den Observer und später den Dekoder auch am echten UART-Pfad.

```bash
lin baud 9600 1                          # Leitung wie im Protokoll (hier 8N1; 8N2: lin baud 9600 2)
lin cs enhanced
lin tx 0x15 40 01 00 02 00 00 00 00      # ein Frame mit bekannten Datenbytes (hier nur ein Beispiel)
lin repeat 500 tx 0x15 40 01 00 02 00 00 00 00   # alle 500 ms, bis "lin stop"
```

Das Log des Beobachter-Adapters muss genau diese Bytes zeigen. Syntax und weitere Befehle: [USB_DEBUGGER.md](USB_DEBUGGER.md). Mit aktivem Master-Device lehnt der Debugger `lin baud` und `lin cs` ab,
das Gerät gibt die Leitung vor.

> Umgekehrt hilft der Debug-Slave (`dev.dbg_slave`, [SLAVE_DEVICES.md](SLAVE_DEVICES.md), Abschnitt 7), wenn man einen **Master** entwickelt und kein echtes Gerät hat. Für ein Slave-Device braucht man ihn nicht.

---

## 5. Der Dekoder (reine Funktionen)

Der Dekoder weiß nicht, woher ein Frame kommt (UART, Flanken-Eingang, Abgriff im Slave-Stack) und bekommt nur **gültige** Frames: `LinObserver::set_frame_sink` liefert `lin::ObservedFrame` (ID, Daten, Länge,
Zeitstempel) nur, wenn Parität und Prüfsumme stimmen. Die Vorlage ist `main/alde_bus.*`:

```cpp
size_t decode(alde::Variant v, const lin::ObservedFrame &f, Reading out[kMaxReadings]);
```

Regeln, die sich bewährt haben:

1. **Reine Funktion:** Bytes rein, Werte raus. Kein Bus, kein MQTT, kein Zustand, keine Zeit. Dann ist sie auf dem Host mit synthetischen Frames testbar.
2. **Das Modell wird vorgegeben**, es lässt sich nicht aus dem Bus erkennen. Je Modell ein Descriptor.
3. **Länge und Status prüfen:** nur `VALID` und die erwartete Datenlänge, sonst 0 Werte (der Frame bleibt als Rohzeile im Log).
4. **Je Feld eine eigene Plausibilitätsgrenze.** Ein unplausibler Wert verwirft nur sich selbst, nicht den ganzen Frame.
5. **Ein unbekannter Zustand wird nie zu „aus“.** Was nicht gedeutet ist, bleibt ohne Wert.
6. **Nur gesicherte Werte werden Entitäten.** Alles andere bleibt Rohzeile im Observer-Log.
7. **Stabile Schlüssel:** `field_key()` (snake_case) ist die Grundlage für JSON-Felder und Entitäten und ändert sich nicht; Reihenfolge und Nummer eines Feldes sind Teil des RS485-Protokolls (Abschnitt 8).
8. Einheiten ganzzahlig festlegen (Zehntelgrad, Hundertstel Volt usw.) und im Dekoder dokumentieren; die Umrechnung auf Dezimalzahlen macht erst die MQTT-Schicht.

## 6. Descriptor und Tabelleneintrag

In `main/slave_devices.cpp` bekommt das Gerät einen `SlaveDeviceDesc` ([SLAVE_DEVICES.md](SLAVE_DEVICES.md)):

```cpp
const SlaveDeviceDesc kAlde3030P = {AldeCi::kId3030P, AldeCi::kName3030P, alde::kBusVersion,
                                    {9600, 1, 8, SlaveChecksum::ENHANCED}, SlaveKind::RX_ONLY, 3};
static_assert(slave_id_valid(AldeCi::kId3030P), "Kennung ungueltig");
```

| Feld | Bedeutung |
|---|---|
| Kennung | 1..11 Zeichen aus `a-z 0-9 _`, beginnt mit einem Buchstaben; ergibt den Schalter `dev.<id>` und den Topic-Bereich `<base>/slave/<id>/…` |
| Name | Anzeigename; steht dieselbe Kennung in der Master-Tabelle, **muss** er gleich sein (`slave_table_valid` prüft es) |
| Version | Version des Geräte-Codes |
| Profil | Baudrate, Stoppbits, Datenbits, Prüfsumme: **fest im Quelltext**, nicht einstellbar |
| Art | `RX_ONLY` |
| RS485-Adresse | 1..14 **ohne 13**, je Tabelle eindeutig, **ändert sich nie** (Clients verlassen sich darauf); 0 = keine |

Danach den Eintrag in `slave_device_table()` aufnehmen (die Reihenfolge entscheidet beim Start, wenn im NVS mehrere eingeschaltet sind; `dbg_slave` steht zuletzt). Der Schalter `dev.<id>`, `slave list`, die
Ausschließlichkeit und das Aufräumen der Leitung entstehen aus dem Eintrag. Gibt es zu demselben Gerät schon ein Master-Device (wie bei Alde), nimmt man **dieselbe Kennung und denselben Namen**: Der Schlüssel gilt dann in
beiden Rollen, die Rolle des Adapters entscheidet, was er bedeutet.

## 7. Verdrahtung in `main.cpp`

Anders als beim Master gibt es **keinen Hook**: Die Instanz eines Slave-Devices entsteht in `main.cpp`. Der Ablauf in der Slave-Rolle:

1. `resolve_slave_devices()` wählt beim Start das aktive Gerät. Nach der Art startet `start_slave_rx_only()`: eigener UART mit dem Profil des Descriptors, Bustreiber wach, gesendet wird nichts, IO27 bleibt hochohmig.
   Der Observer (Ring und Parser) läuft **immer**, das Log nur mit `slave.observer on`.
2. Im MQTT-Teil entsteht die Geräteklasse (bei Alde `AldeBusDevice`), sie hängt sich mit `s_obs.set_frame_sink(...)` an den Observer und wird mit `add_device(id, dev, bus_fault, "slave")` bei `MasterMqtt` angemeldet.
3. Für RS485 (`CS`) wird sie mit der Adresse aus dem Descriptor in `s_rs485_slaves` eingetragen, **bevor** der RS485-Port startet.

Heute baut der `RX_ONLY`-Zweig in `main.cpp` einen `AldeBusDevice`. Ein anderes `RX_ONLY`-Device braucht dort einen eigenen Zweig nach Kennung (und, wenn es kein Alde ist, eine eigene Klasse nach dem Muster unten).

Ist das Gerät ein reiner Beobachter, ist in der Master-Rolle auch ein Beobachter-Eingang an einem GPIO möglich (`alde.tap_pin`, [CIBUS_ALDE.md](CIBUS_ALDE.md), Abschnitt 9). Der Dekoder ist dafür derselbe; nur die Quelle der Bytes
ist eine andere (`LinEdgeDecoder`, `main/lin_edge.*`).

## 8. MQTT, Home Assistant und RS485

Die Geräteklasse erbt von zwei allgemeinen Schnittstellen, ohne etwas vom Bus zu wissen:

| Schnittstelle | Datei | Zweck |
|---|---|---|
| `MqttDevice` | `main/master_device_mqtt.h` | `command_suffixes()` (hier leer, nur lesen), `on_command()` (leer), `collect(full, out)` liefert, was neu zu veröffentlichen ist |
| `Rs485Device` | `main/rs485_device.h` | Meta-Werte und Funktionen für den Befehl `CS` |

**MQTT** (Muster `AldeBusDevice`, `main/alde_bus_mqtt.*`; Topics in [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md), Abschnitt 11):

* `<base>/slave/<id>/state`: JSON mit allen bisher empfangenen Werten, retained, höchstens einmal je Sekunde und nur bei Änderung; Schlüssel = `field_key()`.
* `<base>/slave/<id>/availability`: `online`, solange gültige Frames kommen, `offline` nach 30 s Stille.
* `<base>/slave/<id>/lin/bus_fault`: der **Busfehler** des Beobachters (Diagnose-Entität, gibt es von Anfang an), die Frist läuft ab dem Start.
* **Entitäten (HA-Discovery) erst nach dem ersten Wert je Feld**, QoS 1, retained; das Gerät `<node_id>_<id>` hängt mit `via_device` am Adapter (gleiche Kennung wie ein Master-Device, damit beides **ein** HA-Gerät wird).
* Der Dekoder läuft in der Main-Loop (`on_frame` und `collect` sind nicht nebenläufig); alles, was der RS485-Task liest, liegt hinter einem Mutex.

**RS485 (`CS`)** ([RS485.md](RS485.md), Abschnitt `CS`): Das Gerät liefert die Meta-Werte (`rs485_online()`, `rs485_bus_fault()`, `rs485_write_state()` = immer `IDLE`) und legt die Funktionen ab `0x10` selbst fest. Beim Alde ist
Funktion `0x10 + Feldnummer` der letzte Wert des Feldes (die Feldnummer ist die Reihenfolge von `Field` und **nie zu ändern**), `0x1F` die Gültigkeitsmaske. Ein Feld, das das Modell nicht liefert, ist „Funktion unbekannt“,
ein Feld ohne Wert oder ein stiller Bus ist „offline“. `rs485_write` lehnt alles ab, solange das Gerät nur liest. `rs485_read` löst nie Busverkehr aus und darf nicht blockieren.

**Texte** (Konsole, Log) wie überall über die Tabellen `lba_text_*.h` ([LANGUAGE.md](LANGUAGE.md)); `tools/check_texts.sh` prüft sie.

---

## 9. Host-Test ohne Hardware

Die Logik wird **vor** dem ersten Einsatz am Gerät auf dem PC geprüft (`host_test/run_tests.sh`, [ENTWICKLUNG.md](ENTWICKLUNG.md)). Die Vorlagen:

| Test | Prüft |
|---|---|
| `host_test/test_alde_bus.cpp` | Dekoder: jede ID und jedes Byte, Grenzen je Feld, Länge, Status, Modellwahl, Schlüssel |
| `host_test/test_alde_bus_mqtt.cpp` | Geräteklasse: Frist, Zahlenformat, Verfügbarkeit, Wiederholen, Discovery-Inhalt |
| `host_test/test_slave.cpp` | Registry: Tabelle, Schlüssel, Ausschließlichkeit, Auswahl beim Start, Zustände, Namensregel |
| `host_test/test_rs485_slave.cpp` | Befehl `CS` gegen das Gerät |
| `host_test/test_lin_parser.cpp` | Parser und Observer; zeigt, dass UART, UART mit Verzug und Flanken-Eingang dieselben Frames liefern |

Dafür zu prüfen:

* Jede dekodierte ID liefert die erwarteten Werte aus **echten Mitschnitten** (mit Prüfsumme), auch an den Grenzen des Wertebereichs.
* Ein unplausibler Wert verwirft nur sich selbst, ein Frame mit falscher Länge oder einem anderen Status liefert nichts.
* Ein unbekannter Zustand wird nie zu „aus“.
* Verfügbarkeit und Busfehler: 30 s Stille, auch vor dem ersten Frame; Entitäten erst nach dem ersten Wert.
* RS485: bekannte, unbekannte und nicht schreibbare Funktionen; Gültigkeitsmaske; offline.

Zusätzlich lohnen **Mutationstests**: absichtlich Fehler einbauen (Byte-Stelle vertauscht, Grenze verschoben, Offset falsch, Frist verändert) und prüfen, dass ein Test fehlschlägt. Überlebende Mutanten sind Testlücken oder
äquivalent.

## 10. Gerätetest und Dauerbetrieb

```bash
cfg set dev.<id> on
cfg save
reboot
slave list <id>        # Zustand und feste Leitung
```

* `slave list <id>` zeigt das Gerät als aktiv; `status` zeigt den freien Stack des Lese-Tasks `lin_obs_rx` und den freien Heap.
* Mit `slave.observer on` zeigt das Log zusätzlich jeden Frame; so vergleicht man die Rohzeilen mit den veröffentlichten Werten.
* Werte am Gerät ändern: Der passende Wert muss sich im nächsten Frame ändern. Das ist der Beweis, dass Byte-Stelle und Deutung stimmen.
* Dauerbetrieb prüfen: WLAN/MQTT an und aus, OTA, Neustart, Broker weg. Der Busfehler darf nicht ausgelöst werden, solange der Master Frames sendet. Sind Bytes verloren gegangen, weil der interne Puffer des Observers voll war, meldet er es im Log.

## 11. Checkliste „Echtes Slave-Device“

| ✅ | Schritt |
|----|---------|
| ☐ | Protokoll gesammelt und mitgeschnitten, Protokolldatei mit Status je Aussage |
| ☐ | Rolle `slave`, `reboot`, Observer zeigt saubere Frames (keine `INVALID`) |
| ☐ | Leitung (Baudrate, Stoppbits, Prüfsumme) bestimmt und mit dem zweiten Adapter nachgestellt |
| ☐ | Dekoder als reine Funktion, Plausibilitätsgrenzen je Feld, Vertrauensstufe je Wert |
| ☐ | Descriptor eingetragen, RS485-Adresse vergeben (nie 13), `slave list` zeigt das Gerät |
| ☐ | in `main.cpp` angemeldet: Frame-Sink, `add_device(…, "slave")`, `s_rs485_slaves` |
| ☐ | Texte in beiden Tabellen, Doku DE und EN, Quellen und Danksagung genannt |
| ☐ | Host-Tests und Mutationstests grün |
| ☐ | Gerätetest: Werte folgen den Änderungen am Gerät, MQTT und RS485 liefern dasselbe |
| ☐ | Dauerbetrieb (WLAN/MQTT, OTA, Neustart): kein Busfehler bei laufendem Master |

## 12. Häufige Fallstricke

| Symptom | Wahrscheinliche Ursache | Abhilfe |
|---|---|---|
| Log zeigt nichts | falsche Baudrate, Bustreiber nicht an, Masse fehlt | Verkabelung und `slave.baud` prüfen, Oszilloskop |
| viele `INVALID` | Prüfsumme falsch (`classic`/`enhanced`/`enhanced-np`) oder Stoppbits | Varianten durchprobieren, 8N1 und 8N2 vergleichen |
| Frames ok, Werte unplausibel | falsches Modell oder falsche Byte-Stelle | Modell des Descriptors prüfen, Frames mit der Quelle vergleichen |
| Entität fehlt in Home Assistant | der Wert wurde noch nie empfangen | Entitäten entstehen erst nach dem ersten Wert (Absicht) |
| Busfehler trotz laufendem Master | Frist 30 s ab Start, falsche Leitung, Frames kommen nicht an | Log mit `slave.observer on` prüfen |
| `dev.<id>` lässt sich nicht einschalten | ein anderes Slave-Device ist aktiv oder die Rolle ist Master | `slave list`, `role` |
| `CS` meldet „Funktion unbekannt“ | Funktion gibt es beim Modell nicht oder die Adresse stimmt nicht | Adresse und Funktion aus dem Descriptor prüfen |

## 13. Referenzen

* [SLAVE_DEVICES.md](SLAVE_DEVICES.md): Slave-Devices, Arten, Schalter, `slave list`, Debug-Slave
* [CIBUS_ALDE.md](CIBUS_ALDE.md): Protokoll des Beispielgeräts (Frames, Bytes, Pegel, Betriebsarten)
* [MASTER_HOWTO.md](MASTER_HOWTO.md): das Gegenstück für Geräte, die der Adapter als Master ansteuert
* [USB_DEBUGGER.md](USB_DEBUGGER.md): `lin …`, `cfg …`, `log …`, Observer/Sniffer
* [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md): Hardware, Rollen, Format des Observer-Logs
* [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md): Topics und Discovery
* [RS485.md](RS485.md): Befehl `CS`
* [ENTWICKLUNG.md](ENTWICKLUNG.md): Build, Flashen, Host-Tests

> **Nächster Meilenstein:** Ist die Checkliste in Abschnitt 11 vollständig ✅, läuft der Adapter als **echtes Slave-Device**: mitlesend, per MQTT und RS485 abfragbar, OTA-fähig und ohne USB-Debugger.
