# Alde-Heizung am CI-Bus (Compact 3020 und 3030 Plus)

Dieses Dokument beschreibt, was der Adapter über den CI-Bus mit einer Alde-Heizung spricht, woher das Wissen stammt und **was davon nicht am Gerät geprüft ist**. Die Geräte `alde_3020` und
`alde_3030p` sind Master-Devices ([MASTER_DEVICES.md](MASTER_DEVICES.md)); Werte und Befehle über MQTT: [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md), Abschnitt 10, über RS485:
[RS485.md](RS485.md) (Befehl `CM`).

> **Stand.** `alde_3030p` folgt einem lauffähigen Referenzprojekt (Python-Skript an einer 3030 Plus). `alde_3020` folgt denselben Frames, ihre Besonderheiten sind aber **Annahmen aus
> Sekundärquellen** und nirgends am Gerät belegt (Abschnitt 6). Es gibt noch keine Messung am Gerät. Beide Geräte sind in dieser Version **ungetestet am Bus**; die Host-Tests prüfen die
> Logik gegen eine Simulation, nicht gegen eine Heizung. Alles auf eigene Gefahr, es steuert eine Gasheizung.

## 1. Zwei Busse

| | CI-Bus (extern) | Interner Bus |
|---|---|---|
| Leitung | 19200 Baud 8N1, enhanced Prüfsumme | 9600 Baud 8N1, enhanced Prüfsumme |
| Frames | `0x1A` Steuern, `0x1B` Status, `0x3C` Anmelden | je Modell verschieden (Abschnitt 7) |
| Rolle der Heizung | LIN-Slave, der Adapter ist Master | Bedienteil und Heizungsregler sprechen miteinander |
| Im Adapter | **umgesetzt** (Master-Devices `alde_3020`, `alde_3030p`) | **nicht umgesetzt** (nur Erkenntnisse, Abschnitt 7) |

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
| 7 | **Die 3020 hat überhaupt einen CI-Bus-Anschluss** mit 19200 Baud. Die README der ESPHome-3020-Komponente nennt 9600 Baud, ihr Code 19200 Baud; die Komponente ist ein Klon der 3030-Logik. | Anschluss und Baudrate am Gerät. |
| 8 | **Rücklesen nach 300 ms** reicht, damit die Heizung den neuen Zustand meldet. | Meldet sie später, bleibt `not applied`: Wartezeit erhöhen. |

## 7. Interner Bus (9600 Baud): Erkenntnisse, nicht umgesetzt

Aus Mitschnitten der Community (3020 HE) und dem 3030-Referenzprojekt. Für den Adapter ist ein **reiner Beobachter** geplant (siehe unten); bisher
gibt es dazu keinen Code.

- Die Frames sind je Modell verschieden: Die 3020 HE zeigt `03, 04, 05, 06, 07, 13, 15, 16, 1B, 3C`, die 3030 Plus nur `0x15` dekodiert. **Gleiche ID, anderer Inhalt** (z. B. `0x15`).
- Temperaturen der 3020 HE sind 16 Bit little-endian in **Zehntel-Kelvin** (`0x0B72` = 20,0 °C, `0x0AAA` = 0 °C, `0x0D34` = 65 °C). Die 3030 Plus meldet Glykol und Warmwasser in 0,1 °C.
- Leistungen sind 16 Bit in Watt (`0x07D0` = 2000 W).
- Hypothesen: ID `0x15` Byte 4–5 = 2300 → 230,0 V; `0x7FFF` = ungültig.
- Widersprüche im Mitschnitt: Frame `0x16` Byte 6 (`31`, `45` oder `59`), Kommentarspalte verrutscht. Frames ohne Prüfsumme. Gerät und Bus der Mitschnitte sind unbekannt.

**Plan (noch nicht umgesetzt):** Ein Dekoder für den internen Bus bekommt nur gültige Frames (der Parser des Observers prüft Parität und Prüfsumme) und weiß nicht, woher die
Bytes kommen. Er hat dieselben Kennungen wie die CI-Master-Geräte (`alde_3020`, `alde_3030p`, derselbe Schalter `dev.<id>`), die Rolle des Adapters entscheidet:

| Rolle | Schalter | Eingang | Topics |
|---|---|---|---|
| Master | `dev.<id>` mit `alde.tap_pin` ≥ 0 | GPIO-Abgriff am internen Bus (freier Pin, vorgesehen sind reine Eingänge wie IO34/IO35; **nicht** IO27, das ist der Rollenpin) | CI-Master unter `<base>/master/<id>/…`, Beobachter unter `<base>/slave/<id>/…` |
| Master | `dev.<id>` ohne Pin (`alde.tap_pin` = −1) | keiner | nur `<base>/master/<id>/…` |
| Slave | `dev.<id>` | echter UART (9600 8N1, enhanced), nur Lesen, eine zweite Box mit LIN-Baustein am internen Bus | `<base>/slave/<id>/…` |

Beide Beobachter-Varianten teilen sich dieselben Entitäten und Topics (`<base>/slave/<id>/…`), sie erscheinen wie bei `inetbox` erst nach dem ersten gültigen Frame. Beide an
einem Bus zu betreiben ist nicht vorgesehen. Die Modelle haben getrennte Dekoder, weil Frames und Einheiten verschieden sind (siehe oben).

## 8. Quellen

- `alde_3030_plus` (PROTOCOL.md, alde_mqtt.py): CI-Bus und roter Bus der 3030 Plus, lauffähig.
- `esphome-alde-3020`: ESPHome-Komponenten; die 3020-Komponente ist ungeprüft.
- `CI-Alde.md`, `Alde-decoding.md`, `Alde-Logging.md`: Mitschnitte und Notizen aus der Community.
