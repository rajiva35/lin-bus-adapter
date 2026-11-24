# Dometic RC 10.4 am CI-Bus – Vorwissen für das Reverse Engineering

[🇩🇪 Deutsch](CIBUS_DOMETIC.md) | [🇬🇧 English](CIBUS_DOMETIC.en.md)

**Status: Sekundärquellen; der Status-Frame 0x0C ist am Gerät bestätigt, der Steuer-Frame 0x0B nicht.** Dometic veröffentlicht die CI-Bus-Spezifikation nicht. Alles Folgende stammt aus
einem Community-Projekt (Stand der Recherche: 11.11.2026) und gilt dort für einen **RCL 10.4EP**, nicht für den RC 10.4. Die 10er-Serie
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
| D3 | 2 / 3 | Lüfter 1 / 2 vorhanden |
| D6 | 0–6 | Fehlercode (0 = keiner) |
| D7 | 0–1 | Seite |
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
dann 0x0C lesen und bestätigen; bei Abweichung wiederholen. Zwischen Änderungen sendet der Master den Frame ständig (Heartbeat, ca. 1 s) mit
den aus dem Status gelesenen Werten, damit Änderungen am Gerät nicht überschrieben werden. Beispiel Stufe 4, Performance, an, DC12:
`22 04 80 00 00 00 00 88` (SYNC), danach `… 80`.

**Fehlercodes (Quelle):** 1 W01 Abtau-NTC1 · 2 W02 Luft-NTC2 · 3 E03 Display↔Leistungsmodul · 4 W04 kein CI-Master · 10 W10 Tür > 2 min offen ·
11 W11 Batteriespannung · 14 W14 Verdampferlüfter · 17/18 Abtauheizung · 19 W19 Batterie leer · 26 W26 Umgebungssensor · 32 E32 Verflüssigerlüfter ·
33 E33 Kompressor startet nicht · 34 E34 Kompressor Überlast · 35 E35 Steuerung Übertemperatur.

## Messungen am Gerät (23.11.2026, nur lesen)

Befehl immer `lin rx 0x0c 8` (19200 8N1, Standard-Prüfsumme `enhanced`, Echo-Prüfung an, Standard-Break). Jeder Frame dauerte 9,0 bis 9,1 ms.

| Zustand des Kühlschranks | D0 … D7 | Prüfsumme |
|---|---|---|
| Stufe 2 | `22 02 02 05 00 00 80 90` | `0x77` |
| Stufe 1 | `22 01 02 05 00 00 80 90` | `0x78` |
| Stufe 1, Tür geöffnet | `22 01 22 05 00 00 80 90` | `0x58` |
| ausgeschaltet | `22 01 02 05 00 00 80 10` | `0xF8` |
| wieder eingeschaltet | `22 01 02 05 00 00 80 90` | `0x78` |

Alle fünf Prüfsummen stimmen mit **enhanced und der Paritäts-PID 0x4C** überein (nachgerechnet). Ergebnis:

* **Bestätigt:** 19200 8N1; Prüfsumme `enhanced` mit PID `0x4C`; D1 = Kühlstufe (Stufe 2 → `02`, Stufe 1 → `01`); D7 Bit 7 = eingeschaltet (an `0x90`, aus `0x10`); D6 = `0x80` (Fehlercode 0, Bit 7 gesetzt) wie in der Quelle;
  D0 = `0x22` in allen Proben (laut Tabelle der Quelle: Versorgung DC12, Modus Performance, Bit 5 gesetzt, Kompressor-Bit 6 nicht gesetzt).
* **Neu, nicht in der Quelle:** D2 Bit 5 (`0x20`) war bei geöffneter Tür gesetzt. Das ist **eine** Beobachtung; die Bedeutung „Tür offen“ ist noch nicht bestätigt (mehrfach öffnen und schließen und prüfen, ob das Bit mitgeht).
* **Abweichungen vom Beispiel der Quelle** (RCL 10.4EP): D3 = `0x05` (Bit 0 und 2, die Quelle zeigt `0x01`), D7 Bit 4 (`0x10`) in allen Frames gesetzt, auch bei ausgeschaltetem Gerät. Bedeutung unbekannt.
* **Nicht geprüft:** Steuer-Frame 0x0B, SYNC-Ablauf, Heartbeat (W04), Kompressor- und Lüfterbits (Zustand während der Messungen nicht dokumentiert).

Mit ausgeschalteter Echo-Prüfung kam zunächst `[55 4C 22 01 02 05 00 00]` mit `CHECKSUM`: Das war ein Fehler des Adapters (das Echo blieb im Puffer, die letzten beiden Bytes fehlten), behoben, siehe [LIN_MASTER.md](LIN_MASTER.md).
Vereinzelt trat `ECHO_ERROR` ohne zurückgelesene Bytes auf, Ursache offen (Diagnose siehe dort).

## Folgerungen für diesen Adapter

1. Master-UART muss **19200 8N1** sein (bisher fest 9600 8N2): jetzt per Kconfig `LIN_MASTER_BAUD`/`LIN_MASTER_STOP_BITS`.
2. Standard-Prüfsumme `enhanced` mit Paritäts-PID (geändert; `enhanced-np` bleibt wählbar).
3. Der Break-Mechanismus („Baudrate absenken“) passt zur Quelle; bei 19200 Baud ergeben 13,5 Bit rechnerisch ca. 703 µs Low (Break-Baudrate 12800). Die Quelle sendet mit ca. 18 Bit (937 µs); falls der Kühlschrank den kürzeren Break nicht annimmt, `lin brk bits 18` probieren. **Am Gerät bestätigt (23.11.2026):** Der Kühlschrank antwortet auf den Standard-Break von 13,5 Bit, `lin brk bits 18` ist nicht nötig.
4. Heartbeat (Frame 0x0B zyklisch, Status 0x0C lesen) fehlt noch. Das Gerät `dom_rc10` ist als **Gerüst** in der Registry ([MASTER_DEVICES.md](MASTER_DEVICES.md)): Es legt 19200 8N1 und die Frame-IDs 0x0B/0x0C fest, sendet aber noch nichts; die Logik kommt über `MasterDevice::next()`/`on_done()` (Vorgehen: [MASTER_HOWTO.md](MASTER_HOWTO.md)).
5. Schreiben nur nach erfolgreichem Lesen des Status (Versorgungsbits werden von dort übernommen).

## Erster Test mit dem Debugger (nur lesen, durchgeführt am 23.11.2026)

```
lin status
lin rx 0x0C 8        # Status lesen; Erwartung: 8 Bytes, ok
lin trace on
```

Erst wenn der Status plausibel kommt (Prüfsumme akzeptiert, Werte passen zum Display), Steuerbefehle (`lin tx 0x0B …`) versuchen. Ein Frame 0x0B ohne
korrekte Statuswerte kann Betriebsart und Stufe verstellen. Zum Abgleich ggf. `lin cs enhanced-np` und andere Baudraten probieren; weicht der
Kühlschrank ab, die Abweichung hier dokumentieren.
