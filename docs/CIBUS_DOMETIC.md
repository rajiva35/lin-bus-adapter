# Dometic RC 10.4 am CI-Bus – Vorwissen für das Reverse Engineering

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
