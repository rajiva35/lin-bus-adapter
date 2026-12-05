# Thetford-Kühlschrank am CI-Bus (T2000 und N4000)

[🇩🇪 Deutsch](CIBUS_THETFORD.md) | [🇬🇧 English](CIBUS_THETFORD.en.md)

Dieses Dokument beschreibt, was der Adapter über den CI-Bus mit einem Thetford-Kühlschrank spricht, woher das Wissen stammt und **was davon nicht am Gerät geprüft ist**. Die Geräte `thet_t2000`
(Kompressor-Serie T2000) und `thet_n4000` (Absorber-Serie N4000) sind Master-Devices ([MASTER_DEVICES.md](MASTER_DEVICES.md)); Werte und Befehle über MQTT:
[MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md), Abschnitt 10, über RS485: [RS485.md](RS485.md) (Befehl `CM`).

> **Stand.** Es gibt keinen Thetford-Kühlschrank in der Entwicklung. Alles hier folgt **Sekundärquellen** (zwei Community-Projekte und einer Zusammenstellung ohne Autor, Abschnitt 8), und die Quellen
> **widersprechen sich in mehreren Punkten** (Abschnitt 7). Die Geräte sind **nicht am Bus geprüft**; die Host-Tests prüfen die Logik gegen eine Simulation, nicht gegen einen Kühlschrank.
> Abschnitt 6 ist die Prüfliste für Tester. Alles auf eigene Gefahr.

## 1. Bus und Frames

Der Kühlschrank hängt als LIN-Slave am CI-Bus (19200 Baud 8N1). Der Adapter ist dort der **einzige Master**: ein Originalbedienteil auf derselben Leitung würde sich mit ihm stören. Es gibt zwei Frames,
beide mit 8 Datenbytes:

### Statusframe `0x0C` (Kühlschrank → Master)

| Byte | Inhalt |
|---|---|
| 0 | Bit 0–2 Betriebsart: `0` aus (N4000 auch `2`), `1` Auto, `3` Gas, `5` 12 V, `7` 230 V (`4` und `6` kommen vor, Bedeutung ungeklärt). Bit 3: Nacht |
| 1 | Low-Nibble Stufe Kühlteil, High-Nibble Stufe Gefrierfach, je Rohwert 0–4 = Stufe 1–5 |
| 2 | Bit 0 Türheizung, Bit 6 D+ Signal (N4000, Abschnitt 6, Nr. 7) |
| 3 | Fehlercode (Abschnitt 4) |
| 4 | Netzspannung in V (N4000, z. B. `E4` = 228 V) |
| 5 | Bordspannung in 0,1 V (z. B. `81` = 12,9 V) |
| 6–7 | in den Quellen immer `00`, werden nicht gedeutet |

### Steuerframe `0x0B` (Master → Kühlschrank, keine Antwort)

| Byte | Inhalt |
|---|---|
| 0 | wie im Status: Bit 0–2 Betriebsart, Bit 3 Nacht. Für „aus“ schreibt der Adapter beim T2000 `0` und beim N4000 `2` (Abschnitt 6, Nr. 4) |
| 1 | wie im Status: High-Nibble Gefrierfach, Low-Nibble Kühlteil, je Stufe − 1 |
| 2 | Türheizung `00` aus, `01` an |
| 3–7 | `FF` („nicht ändern“, Abschnitt 6, Nr. 5) |

Beispiel (T2000, Kühlteil auf Stufe 5, sonst unverändert): `01 04 00 FF FF FF FF FF`. Es gibt **keinen SYNC-Impuls** und keine Anmeldung (anders als beim Dometic und bei der Alde-Heizung).

## 2. Unterschiede der Modelle

| | T2000 (Kompressor) | N4000 (Absorber) |
|---|---|---|
| Betriebsart wählen | nein: nur aus und Auto (an) | Auto, Gas, 12 V, 230 V (jeweils mit Nacht) |
| Nacht | ja | ja |
| Stufen | Kühlteil und Gefrierfach | Kühlteil und Gefrierfach |
| Bordspannung (Byte 5) | ja | ja |
| Netzspannung (Byte 4) | nur im Rohframe (`diagnostics.frame`) | ja |
| D+ (Byte 2, Bit 6) | nicht dekodiert | ja |
| Türheizung (Byte 2, Bit 0) | nicht dekodiert, Steuerframe sendet `00` | ja, schreibbar |
| Wert für „aus“ im Steuerframe | `0x00` | `0x02` |
| RS485-Adresse (`CM`) | 4 | 5 |

Die übrigen Frames, Texte und Fehlercodes sind gleich. Beide Geräte belegen die Frame-IDs `0x00`, `0x0B` und `0x0C` und schließen sich deshalb gegenseitig aus. Dasselbe gilt für den Dometic-Kühlschrank
(`dom_rc10`), der dieselben IDs benutzt. Mit der Alde-Heizung sind sie verträglich, solange die Leitung gleich ist (Abschnitt 5).

## 3. Ablauf im Adapter

- **Wecken:** Solange das Gerät offline ist (auch vor dem ersten Lesen), geht jedem Statuslesen ein Header ohne Daten (ID `0x00`) voraus, danach 200 ms Pause. Beide Quellen senden ihn vor dem ersten Lesen.
- **Lesen:** alle 5 s ein Slot „`0x0C` lesen“ (der Abstand beider Quellen). Drei Fehler in Folge = offline, der erste gültige Frame = wieder online.
- **Prüfsumme:** Der Anfang ist `enhanced`. Antwortet der Kühlschrank mit falscher Prüfsumme und war noch keine Antwort gültig, wechselt der Adapter nach 500 ms zur klassischen und (wenn auch das nicht passt) zurück,
  je Variante einmal. Die erste gültige Antwort legt die Prüfsumme für Lesen und Schreiben fest. Das Leitungsprofil des Geräts bleibt `enhanced`.
- **Schreiben:** Befehle (MQTT, RS485) werden vorgemerkt und zusammengefasst, dann kommt ein frisches Statuslesen, danach der Steuerframe mit dem **ganzen** Wunschzustand (alle nicht geänderten Werte kommen aus dem
  gelesenen Status). Nach 1 s (ohne den Bus zu halten) wird zurückgelesen; weicht der Status vom Ziel ab, wird derselbe Frame wiederholt (höchstens dreimal). Ein Wert, der schon so ist, schreibt nichts.
- **Aus und Nacht:** „Aus“ löscht die Nacht. Nacht einschalten bei ausgeschaltetem Kühlschrank wird abgelehnt (`fridge is off`), außer im selben Zug wird eingeschaltet oder eine Betriebsart gewählt.
  Betriebsart wählen schaltet ein. Treffen „aus“ und eine Betriebsart zusammen, gewinnt der spätere Wunsch.
- **Kein Heartbeat:** Der Adapter sendet nur auf Befehl. Die Quellen fragen nur alle 5 s den Status ab.
- **Offline:** Befehle werden sofort abgelehnt, nichts wird auf Vorrat gehalten.
- **Leitung:** 19200 Baud 8N1, Break 13,5 Bit (der Standard des Adapters, Abschnitt 6, Nr. 1).

## 4. Fehlercodes

Byte 3 des Status. Quelle: die Community-Zusammenstellung (Abschnitt 8). Die Codes 0–13 gelten laut Tabelle für alle Modelle, 14–27 stehen dort unter „Comp.“ (vermutlich die Kompressor-Modelle). Der Adapter
hat nur eine Tabelle für beide Geräte; nicht aufgeführte Codes erscheinen als `unknown`, der Code selbst bleibt als Zahl sichtbar.

| Code | Text | Code | Text |
|---|---|---|---|
| 0 | none | 14 | Cabinet fan defective |
| 1 | Gas on when not expected | 15 | Condenser fan defective |
| 2 | Incorrect feedback BCM | 17 | Freezer fan defective |
| 3 | Gas lockout | 19 | 2-way valve defective |
| 4 | DC heater failure | 20 | Cabinet thermistor defective |
| 5 | DC on when not expected | 21 | Freezer thermistor defective |
| 6 | DC voltage out of range | 22 | Ambient thermistor defective |
| 7 | No D+ signal | 23 | CI error |
| 8 | AC heater failure | 25 | Voltage out of range |
| 9 | AC on when not expected | 26 | Defrost heater defective |
| 10 | AC voltage out of range | 27 | Compressor thermal overload |
| 11 | Auto mode, no power available | | |
| 12 | No communication | | |
| 13 | No thermistor | | |

Die Abkürzung „BCM“ ist aus der Quelle übernommen und nicht aufgelöst. Solange der Kühlschrank nicht antwortet, steht stattdessen `No response from fridge` im Fehlertext.

## 5. Gerätewerte (fest im Quelltext)

Profil, Frame-IDs, Abfrageabstand, Pausen und Versuche sind `constexpr` in `main/thetford_fridge.h`, Byte-Layout und Texte in `main/thetford_proto.cpp`. Zur Laufzeit ändert sich nur `dev.<id>`
(`cfg set dev.thet_t2000 on`, `cfg save`, Neustart; Rolle Master).

Das Leitungsprofil (19200 8N1, enhanced, Break 13,5 Bit) ist das gleiche wie bei den anderen CI-Geräten. Deshalb ist der Thetford mit der Alde-Heizung auf einer Leitung verträglich. Die Prüfsumme der
Anfragen entscheidet das Gerät selbst (Abschnitt 3), sie ändert das Profil nicht. Braucht der Kühlschrank ein längeres Break (Nr. 1 unten), ist das ein anderes Profil, und die Verträglichkeit mit der
Alde-Heizung entfällt.

## 6. Annahmen und offene Punkte

Nichts davon ist am Gerät geprüft. Die Spalte „Prüfung“ sagt, woran man es erkennt. Bitte Ergebnisse mit **Modell, Anschluss und Mitschnitt** melden.

| Nr. | Annahme | Prüfung |
|---|---|---|
| 1 | **Break 13,5 Bit genügt.** Die ESPHome-Komponente sendet ihr Break als `0x00` bei 9600 Baud (rund 18 Bit bei 19200 Baud). | Antwortet der Kühlschrank nicht, den Break verlängern und messen. |
| 2 | **Prüfsumme:** Das Python-Skript sendet den Steuerframe mit der LIN-2-Prüfsumme (enhanced), die ESPHome-Komponente erkennt die Prüfsumme der Antworten selbst. Der Adapter beginnt mit enhanced und wechselt bei Bedarf (Abschnitt 3). | Wird der Kühlschrank online (Entität „Online“), passt eine der beiden Varianten; welche, ist für den Betrieb gleich. Bleibt er offline: Mitschnitt melden. |
| 3 | **Der Weckheader (ID `0x00`) ist nötig** oder schadet nicht. Beide Quellen senden ihn. | Antwortet der Kühlschrank auch ohne? Dann kann er entfallen. |
| 4 | **Wert für „aus“:** T2000 `0x00`, N4000 `0x02`. Die Quellen widersprechen sich (Abschnitt 7). | „Aus“ schalten: Kühlschrank geht aus, und der gelesene Wert in Byte 0 stimmt. Sonst den anderen Wert ausprobieren. |
| 5 | **Füllbytes `FF` im Steuerframe** (Community-Tabelle). Die ESPHome-Komponente sendet `00`, das Python-Skript das Echo der gelesenen Bytes. | Mit einem Beobachter am **Originalbedienteil** den Steuerframe mitschneiden (Abschnitt 9) und die Bytes 2–7 vergleichen. |
| 6 | **Stufen sind 0-basiert** (Rohwert 0 = Stufe 1). Die ESPHome-Komponente ist hier unsicher. | Stufe am Display und im Status vergleichen. |
| 7 | **Byte 2:** Bit 0 = Türheizung (Community), Bit 6 = D+ (Python-Skript). Beide Quellen zusammen ergeben das, einzeln kennt keine beide Bits. | Türheizung am Bedienteil schalten und Byte 2 beobachten; D+ an und ab. |
| 8 | **Fehlercode 23 „CI error“** im Beispielframe des T2000 (`01 02 00 17 …`) steht dort, weil kein CI-Master den Kühlschrank bediente. | Läuft der Adapter als Master, sollte der Code verschwinden. |
| 9 | **T2000 Byte 4** ist wie beim N4000 die Netzspannung (0 = kein Netz). Die Quellen deuten es beim T2000 nicht. | Mit 230 V am Kühlschrank den Rohframe lesen (`diagnostics.frame`). |
| 10 | **N4000 hat eine eigene Einstellung für das Gefrierfach** im High-Nibble von Byte 1. Das Python-Skript behandelt Byte 1 beim N4000 als eine Stufe; die Community-Tabelle führt beide Nibbles. | Gefrierfach am Display ändern und Byte 1 beobachten. Bleibt das High-Nibble immer 0, die Gefrierfach-Entität entfernen. |
| 11 | **Ob Byte 4 und 5 je nach Betriebsart gelten** (Netz bei 230 V, Bordspannung bei 12 V) oder immer beide. | Rohframe in den Betriebsarten Auto, 12 V, 230 V und Gas vergleichen. |
| 12 | **Rücklesen nach 1 s** reicht, damit der Kühlschrank den neuen Zustand meldet. | Meldet er später, bleibt `not applied`: Wartezeit erhöhen. |
| 13 | **Ohne Heartbeat** meldet der Kühlschrank nichts Falsches (z. B. `No communication` oder `CI error`, wenn der Takt zu selten ist). | Fehlercode im Betrieb beobachten, besonders 12 und 23. Erscheint er, einen zyklischen Frame nachrüsten. |
| 14 | **Nacht bei „aus“ wird nicht geschrieben**; die Quellen kennen nur Nacht bei laufendem Gerät. | – |
| 15 | **Codes 4 und 6 in Byte 0** (laut Python-Skript „Störung“) bleiben beim Schreiben unverändert und gelten als „nicht an“. | Auftreten melden. |

## 7. Widersprüche der Quellen

| Thema | Befund | Entscheidung im Adapter |
|---|---|---|
| „Aus“ in Byte 0 | Community `0x00`; Python-Skript N4000 `0x02`, T2090 `0x00` (gelesen auch `0x08`) | Schreiben je Modell wie in Abschnitt 1; Lesen erkennt `0x00` und `0x02` als aus, `0x08` zählt als aus ohne Nacht |
| Bit 3 in Byte 0 | Python-Skript „Auto“, Community und ESPHome „Nacht“ | Nacht (die Community-Tabelle nennt `9` Auto-Nacht, `B` Gas-Nacht usw.) |
| Byte 2 | siehe Abschnitt 6, Nr. 7 | beide Bits, als abgeleitet gekennzeichnet |
| Füllbytes | siehe Nr. 5 | `FF` |
| Fehlercodes | das Python-Skript hat 11 Codes, teils geraten (Code 9 „Fehler Steuerung“); die Community-Tabelle ist vollständig | Community-Tabelle |
| Beispielframe T2000 | Byte 3 = `0x17` = 23 „CI error“ | siehe Nr. 8 |

## 8. Quellen

- `horchi/linux-homectld` (Verzeichnis `thetford`) und der Fork `skrebber/thetford` (Python-Skript, GPL-2.0; N4000 und T2000, MQTT; die neuere Fassung kann schreiben): Frames, Betriebsarten, Spannungen.
- `bbruehmann/esphome-thetford-ci` (ESPHome-Komponente für den T2000, GPL-2.0, laut Autor nicht am Gerät getestet, Schreiben dort standardmäßig gesperrt): Frames, Wecken, Prüfsummenerkennung.
- `CI-Thetford.md`: Zusammenstellung aus der Community ohne bekannten Autor und ohne Lizenzangabe. Übernommen sind nur **Fakten** (Byte-Bedeutungen, Fehlercodes), kein Wortlaut.

Der Adapter enthält **keinen Code** dieser Projekte. Die Frames und Werte sind Protokollwissen und neu implementiert.

## 9. Testen mit einem Kühlschrank

1. **Mitschneiden am Original (löst Nr. 5 am sichersten):** Adapter als Slave-Beobachter an den CI-Bus mit dem Originalbedienteil hängen (`cfg set slave.observer on`, Leitung 19200 8N1,
   [USB_DEBUGGER.md](USB_DEBUGGER.md)). Das Log zeigt jeden Frame, auch den Steuerframe `0B` des Bedienteils.
2. **Als Master:** Originalbedienteil **abklemmen**, `cfg set dev.thet_t2000 on` (oder `dev.thet_n4000`), `cfg save`, Rolle Master, Neustart. Mit `lin trace on` zeigt das Log die Transaktionen des Geräts,
   `diagnostics.frame` im MQTT-Zustand zeigt den zuletzt gelesenen Rohframe.
3. Je Punkt der Tabelle in Abschnitt 6 das Ergebnis mit Modell, Anschluss und dem Rohframe melden.
