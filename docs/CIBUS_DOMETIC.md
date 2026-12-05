# Dometic-Kühlschränke am CI-Bus (RC 10.4 und RM 10) – Vorwissen für das Reverse Engineering

Teil 1 beschreibt den Kompressor-Kühlschrank RC 10.4 (`dom_rc10`), [Teil 2](#teil-2-absorber-kühlschrank-rm-10-dom_rm10) den Absorber-Kühlschrank RM 10 (`dom_rm10`).

[🇩🇪 Deutsch](CIBUS_DOMETIC.md) | [🇬🇧 English](CIBUS_DOMETIC.en.md)

**Quelle: Sekundärquellen (Community-Projekte), eigene Messungen siehe „Gemessene Frames“.** Dometic veröffentlicht die CI-Bus-Spezifikation nicht. Alles Folgende stammt aus
einem Community-Projekt und gilt dort für einen **RCL 10.4EP**, nicht für den RC 10.4. Die 10er-Serie
(RC/RCL/RCS/RCD 10) teilt sich laut Projekt die Schnittstelle; ob das für den RC 10.4 identisch gilt, ist am Gerät zu prüfen.

## Quellen

* GitHub `Morett85/esphome-dometic-cibus` (MIT): ESPHome, ESP32 + LIN-Transceiver als **Master**, getestet an RCL 10.4EP.
  Das Projekt nennt als Grundlage die Doku der Pekaway-VAN_PI-Bridge `DometicRC10` (Datei dort nicht selbst gelesen) und ein
  Community-„CI-BUS LIN decoder“-Tabellenblatt. Dort steht auch, dass das Fridge-Innentemperatur **nicht** im Statusframe steht.
* Pekaway-Doku: Die CI-Option muss **im Kühlschrank-Menü aktiviert** werden.
* Dometic-Montageanleitung: Anschluss „CI-BUS“ am Kühlschrank (Leitung, 12-V-Versorgung getrennt). Pinbelegung dort nur als Zeichnung.
* Elektor-Labs „CI-BUS sniffer“ (2023): Spezifikation nur für Mitglieder, Physical Layer je Hersteller unterschiedlich (LIN oder RS485).
  Für Dometic 10er-Serie ist LIN laut obigem Projekt belegt.

## Physikalisch / Zeitlich (laut Quelle)

| Eigenschaft | Wert |
|---|---|
| Bus | LIN 2.x, ESP32 ist **Master**, Kühlschrank ist Slave |
| Baudrate / Format | 19200, 8N1 |
| Prüfsumme | Enhanced: Summe aus PID + Daten mit Übertrag, invertiert. Die angegebenen PIDs (0x4C, 0x8B) sind die Standard-PIDs **mit** Parität |
| Break | Quelle sendet 0x00 bei 9600 Baud (ca. 18 Bitzeiten Low bei 19200) |
| Slave-Stille | Ohne Master meldet der Kühlschrank Fehler **W04 „no CI master“** |

## Frames (alle 8 Datenbytes)

**Status, ID 0x0C (PID 0x4C), vom Kühlschrank**

| Byte | Bits | Bedeutung |
|---|---|---|
| D0 | 0–1 | Versorgung: 0 = AC, 1 = DC24, 2 = DC12 |
| D0 | 3–4 | Modus: 0 = Performance, 2 = Silent, 3 = Turbo |
| D0 | 5 | in den Mitschnitten immer 1 |
| D0 | 6 | Kompressor läuft |
| D1 | – | Kühlstufe 1–5 |
| D2 | 1 | Verflüssigerlüfter läuft |
| D2 | 5 | Tür offen |
| D3 | 2 / 3 | Lüfter 1 / 2 vorhanden |
| D6 | 0–6 | Fehlercode (0 = keiner); Bit 7 ist immer gesetzt |
| D7 | 0–1 | Seite |
| D7 | 2 | Sperre (nur lesen) |
| D7 | 3 | SYNC |
| D7 | 4 | c_mode (nur lesen; in allen Messungen gesetzt, auch bei ausgeschaltetem Gerät) |
| D7 | 7 | Kühlschrank eingeschaltet |

Beispiele (an, DC12, Performance, Stufe 5): `22 05 00 01 00 00 80 80` (Kompressor aus), `62 05 02 01 00 00 80 80` (Kompressor + Lüfter an).

**Steuerung, ID 0x0B (PID 0x8B), vom Master**

| Byte | Wert |
|---|---|
| D0 | `0x20` \| Modus << 3 \| Versorgungsbits (aus Status D0 Bit 0–1 übernommen) |
| D1 | Stufe 1–5 |
| D2 | `0x80` |
| D3–D6 | `0x00` |
| D7 | Ein << 7 \| **SYNC** << 3 (Bit 4 = c_mode, Bit 2 = Sperre: unbenutzt) |

Eine Änderung wird mit einem **SYNC-Impuls** übernommen: Frame mit SYNC-Bit senden, ca. 40 ms warten, denselben Frame ohne SYNC senden,
dann 0x0C lesen und bestätigen; bei Abweichung wiederholen. Der Frame übernimmt alle Werte aus dem zuletzt gelesenen Status und ändert nur das Gewünschte,
damit Einstellungen am Gerät nicht überschrieben werden. Die Quelle sendet zwischen Änderungen den Frame zusätzlich zyklisch als Heartbeat; dieser Adapter tut das nicht,
er liest nur den Status (bei W04 wäre ein Heartbeat nachzurüsten). Beispiel Stufe 4, Performance, an, DC12:
`22 04 80 00 00 00 00 88` (SYNC), danach `… 80`.

**Fehlercodes (Quelle):** 1 W01 Abtau-NTC1 · 2 W02 Luft-NTC2 · 3 E03 Display↔Leistungsmodul · 4 W04 kein CI-Master · 10 W10 Tür > 2 min offen ·
11 W11 Batteriespannung · 14 W14 Verdampferlüfter · 17/18 Abtauheizung · 19 W19 Batterie leer · 26 W26 Umgebungssensor · 32 E32 Verflüssigerlüfter ·
33 E33 Kompressor startet nicht · 34 E34 Kompressor Überlast · 35 E35 Steuerung Übertemperatur.

## Gemessene Frames (nur lesen)

Befehl immer `lin rx 0x0c 8` (19200 8N1, Standard-Prüfsumme `enhanced`, Echo-Prüfung an, Standard-Break). Jeder Frame dauerte 9,0 bis 9,1 ms.

| Zustand des Kühlschranks | D0 … D7 | Prüfsumme |
|---|---|---|
| Stufe 2 | `22 02 02 05 00 00 80 90` | `0x77` |
| Stufe 1 | `22 01 02 05 00 00 80 90` | `0x78` |
| Stufe 1, Tür geöffnet | `22 01 22 05 00 00 80 90` | `0x58` |
| ausgeschaltet | `22 01 02 05 00 00 80 10` | `0xF8` |
| wieder eingeschaltet | `22 01 02 05 00 00 80 90` | `0x78` |

Alle fünf Prüfsummen stimmen mit **enhanced und der Paritäts-PID 0x4C** überein (nachgerechnet). Daraus folgt:

* 19200 8N1 und Prüfsumme `enhanced` mit PID `0x4C`; D1 = Kühlstufe (Stufe 2 → `02`, Stufe 1 → `01`); D7 Bit 7 = eingeschaltet (an `0x90`, aus `0x10`); D6 = `0x80` (Fehlercode 0, Bit 7 gesetzt) wie in der Quelle;
  D0 = `0x22` in allen Proben (laut Tabelle der Quelle: Versorgung DC12, Modus Performance, Bit 5 gesetzt, Kompressor-Bit 6 nicht gesetzt).
* D2 Bit 5 (`0x20`) ist bei geöffneter Tür gesetzt. Das steht nicht in der Quelle.
* Abweichungen vom Beispiel der Quelle (RCL 10.4EP): D3 = `0x05` (Bit 0 und 2, die Quelle zeigt `0x01`), D7 Bit 4 (`0x10`, c_mode) in allen Frames gesetzt, auch bei ausgeschaltetem Gerät.

Fehler und Diagnose des Masters (Echo, Prüfsumme) stehen in [LIN_MASTER.md](LIN_MASTER.md).

## Folgerungen für diesen Adapter

1. Der Master-UART ist **19200 8N1** (Kconfig `LIN_MASTER_BAUD`/`LIN_MASTER_STOP_BITS`, zur Laufzeit `master.baud`/`master.stop`).
2. Standard-Prüfsumme `enhanced` mit Paritäts-PID (`enhanced-np` bleibt wählbar).
3. Der Break-Mechanismus („Baudrate absenken“) passt zur Quelle; bei 19200 Baud ergeben 13,5 Bit rechnerisch ca. 703 µs Low (Break-Baudrate 12800). Die Quelle sendet mit ca. 18 Bit (937 µs). Der Kühlschrank antwortet auf den Standard-Break von 13,5 Bit; `lin brk bits 18` ist nur nötig, falls ein Gerät den kürzeren Break nicht annimmt.
4. Das Gerät `dom_rc10` in der Registry ([MASTER_DEVICES.md](MASTER_DEVICES.md)) legt 19200 8N1 und die Frame-IDs 0x0B/0x0C fest, liest den Status (0x0C) alle 2 s und schreibt Änderungen mit dem SYNC-Impuls (0x0B). Einen zyklischen Heartbeat gibt es nicht. Zustand und Befehle per MQTT: [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md). Über RS485 gibt es dieselben Funktionen rein passiv als `#:CM…#` (Master 1, [RS485.md](RS485.md)).
5. Schreiben nur nach erfolgreichem Lesen des Status (Versorgungsbits werden von dort übernommen).

## Status mit dem Debugger lesen (nur lesen)

Voraussetzung: Rolle Master (`role set master`, `reboot`), denn `lin` gibt es nur im Master-Betrieb.

```
lin status
lin rx 0x0C 8        # Status lesen; Erwartung: len=8 [8 Bytes] -> OK
```

Ein Konsolenbefehl druckt sein Ergebnis selbst; `lin trace on` ändert daran nichts. Es zeigt nur Transaktionen anderer Quellen, z. B. den Status-Takt eines
aktiven Geräts `dom_rc10`. Mit aktivem `dom_rc10` funktioniert `lin rx` weiter, nur `lin baud/brk/cs` mit einem Wert sind gesperrt
([MASTER_DEVICES.md](MASTER_DEVICES.md), Abschnitt 4). Für Versuche mit anderen Leitungswerten das Gerät vorher ausschalten (`cfg set dev.dom_rc10 off`, `cfg save`, `reboot`).

Erst wenn der Status plausibel kommt (Prüfsumme akzeptiert, Werte passen zum Display), Steuerbefehle (`lin tx 0x0B …`) versuchen. Ein Frame 0x0B ohne
korrekte Statuswerte kann Betriebsart und Stufe verstellen. Zum Abgleich ggf. `lin cs enhanced-np` und andere Baudraten probieren; weicht der
Kühlschrank ab, die Abweichung hier dokumentieren.


---

# Teil 2: Absorber-Kühlschrank RM 10 (`dom_rm10`)

Der Absorber-Kühlschrank der 10er-Serie (RM 10 / RML 10) benutzt dieselben Frame-IDs `0x0B` und `0x0C` wie der Kompressor-Kühlschrank in Teil 1, hat aber **ein anderes Byte-Layout**. Der Adapter bildet ihn
als eigenes Master-Device `dom_rm10` ab ([MASTER_DEVICES.md](MASTER_DEVICES.md)); Werte über MQTT: [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md), Abschnitt 10, über RS485: [RS485.md](RS485.md) (Befehl `CM`).

> **Stand.** Es gibt keinen Dometic-Absorber in der Entwicklung. Alles hier folgt **Sekundärquellen** (Abschnitt 2.7), die Quellen **widersprechen sich** teils (Abschnitt 2.6). Das Gerät ist **nicht am Bus geprüft**.
> Version 1 kann **nur lesen**: Der Steuerframe `0x0B` ist beim RM nirgends gelungen (Abschnitt 2.5), der Adapter sendet deshalb nichts außer der Statusabfrage. Alles auf eigene Gefahr.

## 2.1 Bus und Status-Frame `0x0C`

Wie in Teil 1: LIN, 19200 Baud 8N1, der Adapter ist der **einzige Master** (ein Originalbedienteil auf derselben Leitung würde sich mit ihm stören). Der Kühlschrank muss **eingeschaltet** sein (Elektronik wach), sonst
antwortet er nicht. Der Status-Frame hat 8 Datenbytes:

| Byte | Inhalt |
|---|---|
| 0 | Bit 0–2 gewählter Modus: `1` Auto, `3` Gas, `5` 12 V, `7` 230 V (`0` aus laut Community, nicht beobachtet; `2`, `4`, `6` nicht beschrieben). Bit 3–4 genutzte Energiequelle (Annahme, Abschnitt 2.4, Nr. 4): `1` Gas, `2` 12 V, `3` 230 V |
| 1 | Stufe 1–5 als einfache Zahl |
| 2 | bisher immer `02`, nicht gedeutet |
| 3 | Fehlercode (beobachtet: 0, 6, 50; Abschnitt 2.3) |
| 4 | Bitfeld. Bit 4 = Tür offen. Beobachtet: `06` zu, `0E` zu (Bit 3 laut Quelle „Strom/Reset“), `16` offen, `1E` offen |
| 5 | bisher `21`–`22`, nicht gedeutet (laut Quelle nicht der Innenraumfühler; die Community nennt „FAN State“) |
| 6–7 | bisher immer `00` |

Beispiel: `19 04 02 00 06 15 00 00` = Auto, 230 V, Stufe 4, kein Fehler, Tür zu. Die fünf beobachteten Werte von Byte 0 (Bezeichnung laut Quelle): `09` Auto Gas, `0B` Gas, `15` 12 V, `19` Auto 230 V, `1F` 230 V.
Das Quellprojekt fand beim Absuchen aller IDs (`0x00`–`0x3F`) nur `0x0C`. Spannungen und eine Temperatur enthält der Frame nicht.

## 2.2 Unterschiede zu Teil 1 (RC 10) und zum Thetford N4000

| | Dometic RC 10 (Teil 1, gemessen) | Dometic RM 10 (RML 10.4T, beobachtet) | Thetford N4000 (Quellen) |
|---|---|---|---|
| Quelle/Modus | D0 Bit 0–1 Versorgung, Bit 3–4 Performance/Silent/Turbo | D0 Bit 0–2 Auto/Gas/12 V/230 V, Bit 3–4 genutzte Quelle (Annahme) | D0 Bit 0–2 gleich, Bit 3 Nacht |
| Stufe | D1 = 1…5 | D1 = 1…5 (eine Stufe) | D1 zwei Nibbles (Kühlteil, Gefrierfach) |
| Tür | D2 Bit 5 | D4 Bit 4 | D2 Bit 0 ist Türheizung |
| Fehler | D6 | D3 | D3 |
| Spannungen | – | keine | D4 Netz, D5 Bordspannung |
| Steuern | SYNC-Impuls nötig | unbekannt | ohne SYNC |

Weil sich die Layouts unterscheiden, dekodiert ein falsch gewähltes Gerät Unsinn (`dom_rc10` an einem Absorber oder umgekehrt). Das Rohframe (`diagnostics.frame` im MQTT-Zustand) zeigt, welches Layout vorliegt. Alle vier
Kühlschrank-Geräte des Adapters (`dom_rc10`, `dom_rm10`, `thet_t2000`, `thet_n4000`) belegen `0x0B`/`0x0C` und schließen sich gegenseitig aus. Mit der Alde-Heizung (`0x1A`/`0x1B`) ist der Absorber verträglich.

## 2.3 Ablauf im Adapter und Fehlercodes

- **Lesen:** alle 1 s ein Slot „`0x0C` lesen“ (Annahme, Nr. 8). Drei Fehler in Folge = offline, der erste gültige Frame = wieder online.
- **Prüfsumme:** Der Anfang ist `enhanced`. Antwortet der Kühlschrank mit falscher Prüfsumme und war noch keine Antwort gültig, wechselt der Adapter nach 500 ms zur klassischen und (wenn auch das nicht passt) zurück, je Variante
  einmal. Die erste gültige Antwort legt die Prüfsumme fest. Das Leitungsprofil des Geräts bleibt `enhanced` (19200 8N1, Break 13,5 Bit), damit ist es mit der Alde-Heizung auf einer Leitung verträglich.
- **Kein Weckheader, kein SYNC, kein Heartbeat:** Das Quellprojekt fragt nur den Status ab und bekommt Antworten.
- **Fehlercodes** (Byte 3): `0` none, `6` „12 V cables disconnected“, `50` „No gas“. Weitere Codes sind nicht bekannt und erscheinen als `unknown`, der Code selbst bleibt als Zahl sichtbar.
  Solange der Kühlschrank nicht antwortet, steht `No response from fridge` im Fehlertext. Die Fehlertabelle des Thetford wird **nicht** übernommen.
- **Werte (fest im Quelltext):** Profil, Frame-IDs, Takt und Offline-Schwelle sind `constexpr` in `main/dometic_absorber.h`, Byte-Layout und Texte in `main/dometic_absorber_proto.cpp`. Zur Laufzeit ändert sich nur
  `dev.dom_rm10` (`cfg set dev.dom_rm10 on`, `cfg save`, Neustart; Rolle Master).

## 2.4 Annahmen und offene Punkte

Nichts davon ist am Gerät geprüft. Die Spalte „Prüfung“ sagt, woran man es erkennt. Bitte Ergebnisse mit **Modell, Anschluss und Rohframe** melden.

| Nr. | Annahme | Prüfung |
|---|---|---|
| 1 | **Break 13,5 Bit genügt** (wie beim RC 10). | Antwortet der Kühlschrank nicht, den Break verlängern und messen. |
| 2 | **Prüfsumme:** Die Bibliothek des Quellprojekts akzeptiert beide Varianten, welche der Kühlschrank nutzt, ist offen. Der Adapter beginnt mit enhanced und wechselt bei Bedarf. | Wird der Kühlschrank online (Entität „Online“), passt eine der beiden. Bleibt er offline: Mitschnitt melden. |
| 3 | **Kein Weckheader nötig.** Das Quellprojekt fragt ohne und bekommt Antworten. | – |
| 4 | **Byte 0, Bit 3–4 = genutzte Energiequelle** (1 Gas, 2 12 V, 3 230 V). Alle fünf beobachteten Werte passen dazu. Die Alternative „Bit 3 = Nacht wie beim Thetford“ spricht dagegen, dass die Dometic-Tabelle der Community keine Nachtvarianten kennt. | Frame in den Betriebsarten Auto (auf Gas und auf Strom), Gas, 12 V und 230 V vergleichen. |
| 5 | **Stufe ist die einfache Zahl 1–5.** Die Community-Tabelle nennt `8, 4, C, 2, A`: vermutlich dieselben Werte spiegelverkehrt geschrieben (LSB zuerst). Beobachtet sind einfache Zahlen, auch beim RC 10. | Stufe am Display ändern und Byte 1 vergleichen. |
| 6 | **„Aus“ ist Modus `0`** (Community). Beim RML nicht beobachtet. | Kühlschrank am Display ausschalten und Byte 0 lesen. |
| 7 | **Fehlercodes:** nur 0, 6 und 50 sind bekannt (Texte aus dem Quellprojekt). | Weitere Codes mit Rohframe melden. |
| 8 | **Abfrage alle 1 s** reicht. Das Quellprojekt fragt alle 200 ms, der RC 10 alle 2 s. | Zeigt der Kühlschrank bei 1 s einen Fehler wie „kein CI-Master“, den Takt verkürzen. |
| 9 | **Byte 2, Byte 4 (außer Bit 4), Byte 5** sind nicht gedeutet und stehen nur im Rohframe. | Tür, Stufe, Modus ändern und das Rohframe beobachten. |
| 10 | **Nur der RML 10.4T ist beobachtet.** Andere RM/RML-Modelle können abweichen. | Modell und Rohframe melden. |

## 2.5 Warum nur lesen

Das Quellprojekt hat den Steuerframe `0x0B` mit gespiegeltem Status und mit geänderter Stufe versucht, **ohne jede Wirkung**. Die Community-Zusammenstellung nennt ein Layout (Byte 0 Modus, Byte 1 Stufe, Byte 2
Türheizung, Byte 3/4 Uhrzeit als BCD, der Rest `FF`), das **unbestätigt** ist und bei der Stufencodierung (Nr. 5) im Konflikt mit den Beobachtungen steht. Bei einem Kühlschrank mit Gasbrenner schreibt der Adapter
nicht auf Verdacht. Das Schreiben folgt, wenn ein Mitschnitt des Originalbedienteils vorliegt (Abschnitt 2.8).

## 2.6 Widersprüche der Quellen

| Thema | Befund | Entscheidung im Adapter |
|---|---|---|
| Stufe | Community `8, 4, C, 2, A`; Quellprojekt und RC 10: `1`–`5` | einfache Zahl |
| Byte 0, Bit 3 | Thetford-Tabelle „Nacht“, Dometic-Tabelle kennt keine Nachtvarianten, das Quellprojekt nennt es nicht | Bit 3–4 als genutzte Quelle (Annahme Nr. 4), im JSON und als Diagnose-Entität gekennzeichnet |
| Fehlercodes | beobachtet 6 „12 V cables disconnected“; die Thetford-Tabelle nennt 6 „DC Volt out of range“ | nur die beobachteten Codes mit Text |
| Steuerframe | Community: Layout mit Uhrzeit; Quellprojekt: keine Wirkung | kein Schreiben |

## 2.7 Quellen

- `YpsilonTM/esphome-caravan-fridge-cibus` (ESPHome, ESP32-C6 als LIN-Master am **RML 10.4T**, nur Lesen, GPL-3.0; die mitgelieferte LIN-Bibliothek `swifty99/linbus` ist ebenfalls GPLv3): Status-Frame, Byte-Belegung, Beispielframes.
- `CI-Dometic.md`: Zusammenstellung aus der Community ohne bekannten Autor und ohne Lizenzangabe (Tabellen für den Kühlschrank und weitere Dometic-Geräte). Übernommen sind nur **Fakten** (Byte-Bedeutungen), kein Wortlaut.

Der Adapter enthält **keinen Code** dieser Projekte. Die Frames und Werte sind Protokollwissen und neu implementiert.

## 2.8 Testen mit einem Kühlschrank

1. **Als Master (nur lesen):** Originalbedienteil **abklemmen**, Kühlschrank einschalten, `cfg set dev.dom_rm10 on`, `cfg save`, Rolle Master, Neustart. Mit `lin trace on` zeigt das Log die Transaktionen des Geräts,
   `diagnostics.frame` im MQTT-Zustand zeigt den zuletzt gelesenen Rohframe.
2. **Je Zeile der Tabelle in Abschnitt 2.4** das Ergebnis mit Modell, Anschluss und Rohframe melden.
3. **Vorbereitung für das Schreiben:** Adapter als Slave-Beobachter an den CI-Bus mit dem Originalbedienteil hängen (`cfg set slave.observer on`, Leitung 19200 8N1, [USB_DEBUGGER.md](USB_DEBUGGER.md)) und beim Ändern von
   Modus, Stufe und Uhrzeit den Steuerframe `0B` des Bedienteils mitschneiden.
