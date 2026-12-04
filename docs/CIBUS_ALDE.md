# Alde-Heizung am CI-Bus (Compact 3020 und 3030 Plus)

[🇩🇪 Deutsch](CIBUS_ALDE.md) | [🇬🇧 English](CIBUS_ALDE.en.md)

Dieses Dokument beschreibt, was der Adapter über den CI-Bus mit einer Alde-Heizung spricht, woher das Wissen stammt und **was davon nicht am Gerät geprüft ist**. Die Geräte `alde_3020` und
`alde_3030p` sind Master-Devices ([MASTER_DEVICES.md](MASTER_DEVICES.md)); Werte und Befehle über MQTT: [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md), Abschnitt 10, über RS485:
[RS485.md](RS485.md) (Befehl `CM`).

> **Stand.** `alde_3030p` folgt einem lauffähigen Referenzprojekt (Python-Skript an einer 3030 Plus). `alde_3020` folgt denselben Frames, ihre Besonderheiten sind aber **Annahmen aus
> Sekundärquellen** und nirgends am Gerät belegt (Abschnitt 6). Es gibt noch keine Messung am Gerät. Beide Geräte sind in dieser Version **ungetestet am Bus**; die Host-Tests prüfen die
> Logik gegen eine Simulation, nicht gegen eine Heizung. Alles auf eigene Gefahr, es steuert eine Gasheizung.

## 1. Zwei Busse

| | CI-Bus (extern) | Interner Bus |
|---|---|---|
| Leitung | 19200 Baud 8N1, enhanced Prüfsumme | 9600 Baud, enhanced Prüfsumme (3020 HE 8N2, 3030 Plus 8N1) |
| Frames | `0x1A` Steuern, `0x1B` Status, `0x3C` Anmelden | je Modell verschieden (Abschnitt 7) |
| Rolle der Heizung | LIN-Slave, der Adapter ist Master | Bedienteil und Heizungsregler sprechen miteinander |
| Im Adapter | **umgesetzt** (Master-Devices `alde_3020`, `alde_3030p`) | **nur Lesen umgesetzt** (Beobachter, Abschnitte 7 und 9) |

Die beiden Geräte belegen dieselben Frame-IDs (`0x1A`, `0x1B`) und schließen sich deshalb gegenseitig aus (eine Heizung). Mit dem Dometic-Kühlschrank (`0x0B`, `0x0C`) sind sie
verträglich, wenn dieselbe Leitung (19200 8N1, enhanced, Break 13,5 Bit) physisch gemeinsam genutzt wird.

## 2. Frames

Alle Frames haben 8 Datenbytes und die **enhanced** Prüfsumme (die PID gehört in die Summe), auch der Anmeldeframe.

### Steuerframe `0x1A` (Master → Heizung)

Der Frame trägt den **ganzen Wunschzustand**, nicht nur eine Änderung. Der Adapter liest deshalb vor jedem Schreiben den Status frisch und sendet alles Unveränderte zurück.

| Byte | Bits | Inhalt |
|---|---|---|
| 0–2 | | immer `0x00` (Quelle `CI-Alde.md` zeigt `X1 00 01`, die 3030-Praxis sendet `00 00 00`, siehe Abschnitt 6) |
| 3 | 0–5 | Sollwert Zone 1 |
| 3 | 6 | Gas an (Wunsch) |
| 3 | 7 | Gasventil: **nicht schreibbar**, die gelesene Rückmeldung wird zurückgespiegelt |
| 4 | 0–5 | Sollwert Zone 2 (nur 3020; sonst wie gelesen zurück) |
| 4 | 6–7 | Elektro-Leistung 0..3 kW |
| 5 | 0 | Panel an |
| 5 | 3–4 | Warmwasser: 0 aus, 1 normal, 2 boost, 3 auto (nur 3020) |
| 5 | 6 | AC-Automatik (nur 3020 schreibbar) |
| 5 | 1, 2, 5, 7 | Panel beschäftigt, Fehler, AC vorhanden, Pumpe: **nicht schreibbar**, wie gelesen zurück |
| 6–7 | | `0xFF` |

### Statusframe `0x1B` (Heizung → Master, PID `0x5B`)

| Byte | Inhalt |
|---|---|
| 0, 1, 2 | Ist-Temperatur Zone 1, Zone 2, außen |
| 3, 4, 5 | wie beim Steuerframe (Sollwerte, Gas, Ventil, Leistung, Panel, Wasser, AC, Pumpe) |

### Anmeldeframe `0x3C` (Master → Heizung, keine Antwort)

`10 06 B2 00 DE 41 <Function-ID lo> <hi>`: NAD `0x10`, `0xB2` (Read By Identifier), Lieferant `0x41DE` (Alde), Function-ID **0x0003 = 3030 Plus**, **0x0001 = 3020**.
Die 3030 Plus nimmt Steuerframes erst nach diesem Frame an. Der Adapter sendet ihn, **solange das Gerät offline ist**, vor jedem Statuslesen (50 ms Pause danach). Sobald ein gültiger
Status kommt, entfällt er; fällt das Gerät aus, geht er wieder voraus.

### Temperaturen

| Feld | Codierung |
|---|---|
| Istwert (Byte 0–2) | `0x00..0xFA` = Wert · 0,5 − 42 °C (−42 bis +83 °C); `0xFB` darunter, `0xFC` darüber, `0xFD` kein Fühler, `0xFE` nicht benutzt, `0xFF` ungültig |
| Sollwert (6 Bit) | `0x00..0x32` = 5,0 bis 30,0 °C in 0,5-Schritten; `0x3B` unter 5, `0x3C` über 30, `0x3D` Fühler, `0x3E` unbenutzt, `0x3F` ungültig; `0x33..0x3A` sind nicht definiert und gelten als ungültig |

Ungültige Werte erscheinen in MQTT als `null`. Ohne gültigen Sollwert im gelesenen Status schreibt der Adapter bei einer Änderung 5,0 °C für Zone 1 (Frostschutz, die kleinste Annahme).

## 3. Unterschiede der Modelle

| | 3030 Plus (`alde_3030p`) | 3020 (`alde_3020`) |
|---|---|---|
| Zone 2 | nicht benutzt (Istwert `0xFE`) | Sollwert und Istwert |
| AC-Automatik (Byte 5 Bit 6) | wird gespiegelt | schreibbar |
| Wassermodus 3 (Auto) | gibt es nicht, ein gelesenes Auto gilt als normal | schreibbar |
| Function-ID des Anmeldeframes | `0x0003` (Referenzprojekt) | `0x0001` (**Annahme**, aus der Zuordnungstabelle von `PROTOCOL.md`) |
| Belegung am Gerät | Referenzprojekt vorhanden | **keine** |

## 4. Ablauf im Adapter

- **Lesen:** alle 1 s ein Slot „`0x1B` lesen“. Drei Fehler in Folge = offline, der erste gültige Frame = wieder online.
- **Schreiben:** Befehle (MQTT, RS485) werden vorgemerkt und zusammengefasst, dann kommt ein frisches Statuslesen, danach der Steuerframe. Nach 300 ms (ohne den Bus zu halten) wird zurückgelesen;
  weicht der Status vom Ziel ab, wird derselbe Frame wiederholt (höchstens dreimal). Ein Wert, der schon so ist, schreibt nichts.
- **Kein Heartbeat:** Der Adapter sendet nur auf Befehl. Das 3030-Skript arbeitet so; die ESPHome-Komponenten senden alle 500 ms aus einem Wunschzustand mit Startwerten und würden beim
  Booten den Zustand der Heizung überschreiben.
- **Offline:** Befehle werden sofort abgelehnt, nichts wird auf Vorrat gehalten.
- **Leitung:** 19200 Baud 8N1, Break 13,5 Bit (der Standard des Adapters).

## 5. Gerätewerte (fest im Quelltext)

Profil, Frame-IDs, Function-ID, Abfrageabstand und Versuche sind `constexpr` in `main/alde_ci.h` und `main/alde_proto.cpp`. Zur Laufzeit ändert sich nur `dev.<id>`.

## 6. Annahmen und offene Punkte

Nichts davon ist am Gerät geprüft. Die Spalte „Prüfung“ sagt, woran man es erkennt.

| Nr. | Annahme | Prüfung |
|---|---|---|
| 1 | **Break 13,5 Bit genügt.** Das 3030-Skript sendet ein Break von etwa 8 ms, die ESPHome-Komponente etwa 2 ms; der Standard des Adapters sind rund 0,7 ms. | Antwortet die Heizung nicht, den Break verlängern und messen. |
| 2 | **Die 3020 braucht den Anmeldeframe mit Function-ID `0x0001`**, oder sie ignoriert ihn harmlos. | Steuerframe wird übernommen oder nicht. |
| 3 | **Die Prüfsumme des Anmeldeframes ist enhanced** (wie im 3030-Skript), nicht classic wie in der LIN-Diagnose. | Ohne Wirkung am Gerät: classic ausprobieren. |
| 4 | **Byte 3 Bit 7 (Gasventil)** wird aus dem gelesenen Status zurückgespiegelt, auch bei der 3020. Die ESPHome-3020-Komponente setzt es dagegen mit „Gas an“. | Gas schalten und das Bit im Status beobachten. |
| 5 | **Byte 0–2 des Steuerframes sind `00 00 00`.** `CI-Alde.md` nennt `X1 00 01`; vermutlich ein Platzhalter. | Wird der Frame übernommen? |
| 6 | **Bedeutung von Byte 3 Bit 7 / „Gas pro“** in `CI-Alde.md` ist als Gasventil gedeutet. | wie 4. |
| 7 | **Rücklesen nach 300 ms** reicht, damit die Heizung den neuen Zustand meldet. | Meldet sie später, bleibt `not applied`: Wartezeit erhöhen. |
| 8 | **Das Break erreicht den UART als Byte `0x00`** (Beobachter in der Slave-Rolle, 8N2 bei der 3020 HE). | Es werden keine Frames erkannt: `slave.observer on` zeigt, was ankommt (Zeilen mit `INVALID` oder `partial`). |

## 7. Interner Bus (9600 Baud): Erkenntnisse und Dekoder

Aus dem Projekt `alde-3020he-lin` (3020 HE, Werte am Servicemenü und am Bedienteil geprüft) und dem 3030-Referenzprojekt. Die **Dekoder** liegen als reine Funktionen vor (`main/alde_bus.*`, am Host gegen
echte Frames aus den Quellen getestet). In der Slave-Rolle sind sie an den Observer angeschlossen und veröffentlichen ([MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md), Abschnitt 11); in der Master-Rolle über einen Pin (Abschnitt 9).

**Leitung:** 9600 Baud, enhanced Prüfsumme (Diagnose-Frames `0x3C`/`0x3D` classic). Die 3020 HE sendet 8N2, die 3030 Plus 8N1. Das Bedienteil ist LIN-Master, die Heizung und die Klimaanlage antworten nur. Der Plan ist
fest: elf Slots in immer gleicher Reihenfolge, ein Zyklus dauert 388 ms (gemessen über 1752 Frames ohne Abweichung). Jeder Slot hat einen Sender, es gibt keinen freien.

Der Dekoder bekommt nur gültige Frames mit acht Datenbytes (Parität und Prüfsumme sind vorher geprüft) und kennt die Quelle der Bytes nicht. Das **Modell muss vorgegeben werden**, es lässt sich nicht aus dem Bus erkennen:
**gleiche ID, anderer Inhalt** (`0x15` ist bei der 3020 HE die angewendete Elektro-Leistung und bei der 3030 Plus der Temperaturframe; mit dem falschen Dekoder käme ein Glykolwert von 0 °C heraus). Jeder Wert hat eine
Plausibilitätsgrenze, ein Wert außerhalb wird verworfen und der Frame bleibt dann nur eine Zeile im Observer-Log. Mehrere Werte eines Frames werden einzeln geprüft. Ein unbekannter Zustand wird nie zu „aus“.

**Kodierung:** Temperaturen sind 16 Bit little-endian in Dezi-Kelvin, °C = (Wert − 2730) / 10 (3020 HE; `0xFFFF` und `0x7FFF` bedeuten „nicht verfügbar“). Strom und Spannung sind 16 Bit little-endian mit gesetztem Bit 15 als
Typkennung, Wert = (Wert & 0x7FFF) / 100; ohne gesetztes Bit 15 wird der Wert verworfen. Die 3030 Plus liefert Temperaturen in 0,1 °C.

| Modell | ID | Bytes | Wert | Bereich (verworfen außerhalb) | Sicherheit |
|---|---|---|---|---|---|
| 3030 Plus | `0x15` | 0–1 | Glykol | 0,0 bis 120,0 °C | geprüft |
| 3030 Plus | `0x15` | 2–3 | Warmwasser | 0,0 bis 90,0 °C | geprüft |
| 3020 HE | `0x03` | 0–1 | Wärmebefehl (Sollwert nur ohne aktive Klimaanlage, siehe unten) | über 4,0 bis unter 40,0 °C | gemessen |
| 3020 HE | `0x04` | 0–1 | Warmwasser-Ziel (0 °C = aus, 50 °C, 65 °C) | 0,0 bis unter 100,0 °C | geprüft |
| 3020 HE | `0x05` | 0 | Gas: `04` ein, `02` aus (`00` und `01` kommen vor, Bedeutung unbekannt: nichts) | nur diese beiden Werte | geprüft |
| 3020 HE | `0x06` | 0–1 | erlaubte Elektro-Leistung in Watt (1000 / 2000 / 3000, fällt bei Lastabwurf von selbst) | 0 bis 5000 W | geprüft |
| 3020 HE | `0x07` | 0–1 | Raumtemperatur | über −20,0 bis unter 60,0 °C | geprüft |
| 3020 HE | `0x07` | 5 | Warmwasser-Boost (`04` ein, `00` aus) | nur diese beiden Werte | gemessen |
| 3020 HE | `0x13` | 0–1 | Platinentemperatur | über −30,0 bis unter 150,0 °C | geprüft |
| 3020 HE | `0x15` | 0–1 | angewendete Elektro-Leistung in Watt (bisher 0, 1000, 2000) | 0 bis 5000 W | geprüft |
| 3020 HE | `0x16` | 4–5 | Wassertemperatur | über −30,0 bis unter 130,0 °C | geprüft |
| 3020 HE | `0x16` | 6–7 | Batteriespannung | über 0,00 bis unter 40,00 V | geprüft |
| 3020 HE | `0x1B` | 0–1 | Glykol | über −30,0 bis unter 130,0 °C | geprüft |
| 3020 HE | `0x1B` | 2–3 | Netzstrom des ganzen Wohnwagens | 0,00 bis unter 100,00 A | geprüft |
| 3020 HE | `0x1B` | 6 | Brennerlüfter, Byte × 32 U/min (0 = Brenner aus, ein gültiger Wert) | 0 bis 8160 U/min | geprüft |

**geprüft:** gegen das Servicemenü des Bedienteils oder eine dokumentierte Bedienung am Bedienteil verglichen (ein Gerät). **gemessen:** nur aus Busdaten ermittelt, ohne Gegenprobe außerhalb des Busses.

**Wärmebefehl (`0x03`):** Das Feld ist kein Sollwert, sondern der vom Bedienteil berechnete Wärmebefehl. Ist die Klimaanlage inaktiv, trägt es den Sollwert. Ist sie aktiv und der Zielwert höher als die Raumtemperatur, trägt es den
Zielwert, ist der Zielwert niedriger, trägt es die Raumtemperatur minus 3,0 °C. Die Quelle hat das mit 205 Messpaaren ohne Abweichung belegt, die Schaltschwelle und eine mögliche Hysterese sind ungeklärt.
Der Zustand der Klimaanlage lässt sich am Antwortverhalten von `0x08` ablesen (nicht am Kompressor-Flag).

Nicht dekodiert, nur Rohzeile im Observer-Log:

- 3030 Plus: alle IDs außer `0x15`; Byte 4–7 von `0x15` sind unbekannt.
- 3020 HE: `0x08` (Spiegel von `0x17` Byte 2–3, Klimaanlage), `0x17` (Klimaanlage: Zielwert nur bei aktiver Anlage, Lichtstufe, Kompressor-Flag), `0x3C`/`0x3D` (Transportprotokoll, Diagnose mit 97-Byte-Block, nur teilweise
  entschlüsselt). `0x15` Byte 4–5 (im Mitschnitt `FC 08`) und `0x16` Byte 0–3 sind unbelegt.
- Steuern ist nicht gelöst: kein einziger Befehl hat je etwas bewirkt, die Anwendungsschicht ist von Alde und unbekannt. Der Adapter liest hier nur.

**Betriebsarten:** Der Dekoder wird je Betriebsart an den Observer angeschlossen. Beide Betriebsarten sind umgesetzt; der Pin-Eingang der Master-Rolle ist in Abschnitt 9 beschrieben. Die Geräte haben dieselben Kennungen wie die CI-Master-Geräte (`alde_3020`, `alde_3030p`, derselbe Schalter `dev.<id>`), die Rolle des Adapters entscheidet:

| Rolle | Schalter | Eingang | Topics |
|---|---|---|---|
| Master | `dev.<id>` mit `alde.tap_pin` ≥ 0 | GPIO-Abgriff am internen Bus (freier Pin, vorgesehen sind reine Eingänge wie IO34/IO35; **nicht** IO27, das ist der Rollenpin) | CI-Master unter `<base>/master/<id>/…`, Beobachter unter `<base>/slave/<id>/…` |
| Master | `dev.<id>` ohne Pin (`alde.tap_pin` = −1) | keiner | nur `<base>/master/<id>/…` |
| Slave | `dev.<id>` | echter UART (9600 Baud, enhanced, 8N2 bei der 3020 HE und 8N1 bei der 3030 Plus), nur Lesen, eine zweite Box mit LIN-Baustein am internen Bus | `<base>/slave/<id>/…` |

Beide Beobachter-Varianten teilen sich dieselben Entitäten und Topics (`<base>/slave/<id>/…`), sie erscheinen wie bei `inetbox` erst nach dem ersten gültigen Frame. Beide an
einem Bus zu betreiben ist nicht vorgesehen. Alle dekodierten Werte sind als Entität vorgesehen, die Stufe „gemessen“ ist in der Tabelle oben genannt.

## 8. Quellen

- `alde_3030_plus` (PROTOCOL.md, alde_mqtt.py): CI-Bus und roter Bus der 3030 Plus, lauffähig.
- `esphome-alde-3020`: ESPHome-Komponenten; die 3020-Komponente ist ungeprüft.
- `CI-Alde.md`, `Alde-decoding.md`, `Alde-Logging.md`: Mitschnitte und Notizen aus der Community.
- `alde-3020he-lin` (Mellowgroup; Code MIT, Dokumentation CC BY 4.0): passives Dekodieren des internen Busses der 3020 HE, mit Servicemenü-Abgleich, Plausibilitätsgrenzen und Mitschnitten. Grundlage der 3020-Dekodierung in Abschnitt 7.

## 9. Beobachter-Eingang am Pin (Master-Rolle)

Läuft der Adapter als Master am CI-Bus und ist `dev.alde_3020` oder `dev.alde_3030p` eingeschaltet, kann er zusätzlich den **internen Bus** der Heizung über einen GPIO-Pin mitlesen. Ohne Pin (`alde.tap_pin` = −1, Standard) läuft nur das CI-Master-Gerät.
Mit Pin erscheinen die Werte des Beobachters unter `<base>/slave/<id>/…` ([MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md), Abschnitt 11), im selben Home-Assistant-Gerät wie die Entities des CI-Masters. `slave list` zeigt das Gerät dann als „aktiv als Beobachter an GPIO…“.
Beides an demselben Bus zu betreiben ist nicht vorgesehen (der Pin liest den **internen**, der CI-Master schreibt am **CI-Bus**). **Der Pin-Eingang ist am Gerät ungetestet.**

**Einstellung:** `cfg set alde.tap_pin 34`, dann Neustart. Geeignet sind **GPIO 23, 33, 34 und 35**; GPIO 34 und 35 sind reine Eingänge ohne internen Pull. **Nicht** der Rollenpin (GPIO 27, in der Master-Rolle ein Ausgang), nicht die LIN-, UART- und RS485-Pins, nicht CS und nicht die Fehler-LED.
Beim Start prüft der Adapter den Pin und meldet im Log, warum der Eingang aus bleibt (Pin existiert nicht, von der Firmware belegt, kein Alde-Master-Gerät aktiv).

**Pegel:** Der interne Bus liegt auf Bordnetz-Pegel (um 12 V), ein GPIO verträgt 3,3 V. Der Pin braucht einen **Spannungsteiler und eine Klemmung**, nie die Busleitung direkt:

- Teiler 22 kΩ (zum Bus) und 10 kΩ (nach Masse), der Pin hängt am Mittelpunkt. Daraus folgt: High am Bus ab etwa 7,9 V, Low am Bus bis etwa 2,6 V (Schwellen des GPIO bei etwa 0,25 × und 0,75 × 3,3 V, gerechnet, nicht gemessen).
- Klemmung am Pin gegen Überspannung (Z-Diode 3,3 V nach Masse oder Schottky-Diode nach 3V3).
- **Gemeinsame Masse** mit dem Bus.
- Vor dem ersten Anschluss mit dem Oszilloskop am Pin prüfen, dass der Pegel zwischen etwa 0 V und 3,3 V liegt und die Flanken sauber sind.

Der Adapter sendet auf diesem Pin nichts. Auch ein falsch verdrahteter Pin verändert den Bus nur durch die Last des Teilers.

**Technik:** Ein Interrupt auf beide Flanken legt Zeit und Pegel in einen Ring (1024 Flanken), ein Task macht daraus Bytes (Break = Low über mindestens 10 Bitzeiten, als Byte `0x00`), die der Observer wie die Bytes eines UART auswertet.
Die Bytes werden aus den Flankenzeiten rekonstruiert; Störimpulse und Rahmenfehler werden verworfen und gezählt. Die Leitung ist je Modell fest: 9600 Baud, 3020 HE mit 8N2, 3030 Plus mit 8N1, enhanced.
