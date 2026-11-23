# LIN-Master

[🇩🇪 Deutsch](LIN_MASTER.md) | [🇬🇧 English](LIN_MASTER.en.md)

> **Teststand:** Alles hier ist auf dem Host mit simuliertem Bus getestet (Master 210 Prüfungen). **Nicht getestet:** Betrieb
> an Hardware, Verhalten der Truma-/Dometic-Geräte, alle Zeitwerte am Oszilloskop. Zeitwerte unten sind **Rechenwerte**.

Diese Seite beschreibt die Master-Rolle. Hardware, Pins und Rollenumschaltung: [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md). Bedienung über die Konsole
(`lin …`): [USB_DEBUGGER.md](USB_DEBUGGER.md). Einstellungen: Laufzeit `master.*` ([USB_DEBUGGER.md](USB_DEBUGGER.md)), Standardwerte
[CONFIG.md](CONFIG.md).

## 1. Überblick

Komponente `components/lin_master/` (eigenständig, ohne Abhängigkeit zu anderen Teilen des Projekts, eigene Kconfig).

Der Master hat **nichts mit dem Truma-Slave-Code zu tun**: Er steuert keine CP-Plus-Geräte, sondern Geräte am CI-Bus (zuerst der
Dometic-Kühlschrank RC 10.4). Das exakte Protokoll ist per Reverse Engineering zu ermitteln.

### Frame-Ablauf (`LinMaster::execute`)

1. Warten bis zum Mindestabstand zum vorigen Frame (Standard: Frame-Maximalzeit).
2. **Break** (Methode „Baudrate absenken“): Baudrate auf `Baudrate × 9 / Break-Bits` senken (bei 19200 Baud und 13,5 Bit: 12800 Baud), Byte `0x00` senden (9 dominante Bits),
   Baudrate zurück. Das Stoppbit des Trägerbytes bildet den Delimiter.
3. Echo des Break-Bytes verwerfen, dann **Sync `0x55` + PID in einem Schreibaufruf**.
4. Echo prüfen (TX wird auf RX zurückgelesen): Abweichung = `ECHO_ERROR` (Kollision/Kurzschluss/kein Echo-Hardware). Die Wartezeit ist Übertragungszeit der Bytes plus die Verzögerung des UART-Treibers (siehe unten) plus 5 ms Reserve. `lin trace` zeigt bei `ECHO_ERROR` die tatsächlich zurückgelesenen Bytes (`echo rx=[00 55]`, bei keinem Byte `echo rx=none`).
5. Je Typ: nur Header (`HEADER_ONLY`), Master sendet Daten + Prüfsumme (`PUBLISH`) oder Antwort des Slaves lesen (`SUBSCRIBE`).

**Mehrere Aufträge in einem Bus-Auftrag:** `execute_pair(first, wait_ms, second)` (Senden, Pause, Lesen oder Senden) und `execute_sequence(steps)` (bis zu 8 Schritte, je mit einer Pause davor)
halten den Bus-Mutex die ganze Zeit; es kommt kein anderer Verkehr dazwischen, jeder Schritt läuft auch nach einem Fehler. Konsole: `lin txrx`, `lin txtx` ([USB_DEBUGGER.md](USB_DEBUGGER.md)).
Die Pause läuft über den FreeRTOS-Tick (1 ms) und überlappt mit dem Frame-Abstand.

Ergebnis: `OK`, `TIMEOUT`, `CHECKSUM`, `ECHO_ERROR`, `INVALID`, `UART_ERROR`. Bei Fehlern bleiben die empfangenen Rohbytes erhalten.

### Zeiten (Rechenwerte, Break 13,5 Bit)

| Größe | 19200 Baud, 8N1 (Standard) | 9600 Baud, 8N2 |
|---|---|---|
| Break (Low) | 703 µs bei Break-Baudrate 12800 (Spezifikation: mindestens 13 Bit = 677 µs) | 1406 µs bei Baudrate 6400 (mindestens 13 Bit = 1354 µs; Slave erkennt ab 11 Bit) |
| Delimiter | 78 µs (1 Stoppbit bei 12800 Baud) plus `LIN_MASTER_DELIMITER_EXTRA_US` | 312 µs (2 Stoppbits bei 6400 Baud) plus `LIN_MASTER_DELIMITER_EXTRA_US` |
| Header gesamt | ca. 1823 µs (Spezifikation maximal 2479 µs) | ca. 4010 µs (Spezifikation maximal 4958 µs) |
| Frame maximal (8 Datenbytes, Faktor 1,4) | ca. 9,11 ms | ca. 20,05 ms |
| Antwort-Timeout (8 Datenbytes) | 11 ms | 19 ms |

Der Antwort-Timeout ist Faktor × Antwortzeit plus Verzögerung des UART-Treibers (ein Zeichen) plus 3 ms Reserve. Die Zahlen folgen aus den Formeln im Code (`lin status` zeigt dieselben berechneten Werte), sie sind nicht gemessen.

Quelle der Spezifikationswerte: LIN-Spezifikation laut Hersteller-Dokumenten (NXP/Microchip): Header nominal 34 Bit, Antwort
10 × (N+1) Bit, Maximalzeiten je 1,4-fach; Prüfung der Maximalzeit ist Sache von Werkzeugen/Tests, nicht der Knoten. Diese Zahlen sind für
10-Bit-Zeichen angegeben (8N1, Standard des Masters); die Spalte 8N2 (11 Bit) enthält meine Umrechnungen. Ein Hersteller-Erratum beschreibt Slaves, die einen Delimiter von
nur 1 Bit nicht sicher erkennen, deshalb liegt der Standard-Delimiter deutlich darüber.

**Antwortlänge automatisch** (`lin rx <id>` ohne Länge): Der Master liest bis zu 5 ms Stille nach dem letzten Byte und wertet dann
n−1 Datenbytes + 1 Prüfsummenbyte.

### Prüfsumme

| Variante | Rechnung |
|---|---|
| `classic` | nur Datenbytes. Immer bei Diagnose-IDs 60..63 (`AUTO`) |
| `enhanced` | PID **mit** Paritätsbits (Spezifikation) |
| `enhanced-np` | PID **ohne** Paritätsbits (nur Experimente) |

Der Standard für Sendedaten ist die
Spezifikationsvariante `enhanced` (PID **mit** Paritätsbits; Kconfig `LIN_MASTER_DEFAULT_CHECKSUM`, zur Laufzeit `lin cs …`).
Sie passt zu den Community-Angaben zum Dometic-CI-Bus (siehe [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md), **nicht verifiziert**). `enhanced-np` bleibt als
Experimentiervariante erhalten. Beim Lesen werden bei „enhanced“ beide Varianten akzeptiert; die passende nennt das Ergebnis.

### Baudrate und Stoppbits

Kconfig `LIN_MASTER_BAUD` (Standard **19200**) und `LIN_MASTER_STOP_BITS` (Standard **1**, also 8N1) gelten nur in der Master-Rolle (zur Laufzeit `master.baud`/`master.stop` bzw. `lin baud`).
Der Truma-Slave bleibt bei 9600 8N2; nur im Observer-Modus lassen sich seine Werte ändern (`slave.baud`/`slave.stop`, siehe [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md)). Die Werte stammen aus Community-Quellen zum Dometic-CI-Bus, nicht von Dometic.

### Diagnose-Transport (`lin diag`)

Frames `0x3C` (Anfrage) und `0x3D` (Antwort), classic. Single Frame (≤ 6 Bytes), First/Consecutive Frames bis 4095 Bytes,
Sequenznummern 1..15 dann 0..15. Nach der Anfrage wird `0x3D` gepollt, bis ein Frame mit passendem NAD kommt (`0x7F` = jeder NAD);
Slaves, die noch nicht bereit sind, antworten nicht (Timeout wird übersprungen). Zeitbudget je Frame: Standard 1 s.

### Geräte

Wie man ein eigenes Gerät baut: [MASTER_HOWTO.md](MASTER_HOWTO.md).

`MasterDevice` (in `lin_master.h`): `type()`, `name()`, `next(now_ms, Slot*)`, `on_done(...)`. Der **Scheduler** (`LinMaster::run_devices`, im Master-Task etwa jede Millisekunde) fragt alle
angemeldeten Geräte mit `next()`: ein **Slot** ist eine Sequenz aus 1..8 Schritten (ein Bus-Auftrag), eine Priorität (0 = höchste) und die Fälligkeit. Er wählt den bereiten Slot mit der kleinsten Priorität (bei Gleichstand
reihum), führt **eine** Sequenz aus (`execute`/`execute_sequence`) und meldet das Ergebnis mit `on_done()`. Je Gerät zählt er Läufe, Fehler, Verspätung und längste Busdauer (`LinMaster::device_stats`). Ein Gerät blockiert nie selbst auf dem Bus.
Die Aufzählung `MASTER_DEVICE` enthält `NONE`, `DEBUG` (reserviert, nicht benutzt), `SCHEDULED` und `DEVICE` (Geräte der Registry). Der **Debugger** ist kein Gerät und kein Sondercode im Master, sondern die Konsole mit den `lin …`-Befehlen; er ruft `execute()` direkt auf (Bus-Mutex).
Verwaltung, Aktivierung und gemeinsamer Bus mehrerer Geräte: [MASTER_DEVICES.md](MASTER_DEVICES.md).

### CS-/SLP-Pin des Transceivers

Der Master aktiviert `LBA_LIN_CS_PIN` (SLP_N des TJA1021) **vor** der Bus-Prüfung und wartet `LBA_LIN_CS_WAKE_MS`, damit der Transceiver aufgewacht ist
(siehe [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md)). Wird der Master abgelehnt, geht der Pin wieder auf inaktiv.

### RX-Timeout des UART-Treibers (Echo-Fehler bei jedem Header)

Der ESP-IDF-Treiber legt empfangene Bytes erst in den Ringpuffer, wenn der FIFO-Schwellwert erreicht ist oder die Leitung eine Zeit lang still war (RX-Timeout,
Standard **10 Zeichen**). Bei 19200 Baud sind das rund 5 ms. Das Echo des Headers (2 Bytes, rund 1 ms) war damit erst nach rund 6 ms lesbar, die Echo-Wartezeit
des Masters war aber nur 6 ms lang (nach Abzug der Übertragungszeit blieb keine Reserve): Jeder Header endete im `ECHO_ERROR`, obwohl das Signal am RX-Pin
einwandfrei war (am Oszilloskop bestätigt). Beim Break selbst gab es keinen Fehler: Das Trägerbyte `0x00` ist für den Empfänger ein gültiges Byte, sein Stoppbit ist High.

Seit 21.11.2026 stellt der Master den RX-Timeout auf **1 Zeichen** (`uart_set_rx_timeout`, in `setup()` und nach `lin baud`) und rechnet diese Verzögerung in die Echo- und
Antwortwartezeit ein. Die Ursache ist aus dem Code und dem Verhalten des Treibers abgeleitet; die Korrektur ist auf dem Host mit einem Treibermodell geprüft, **nicht am Gerät**.
Falls `ECHO_ERROR` am Gerät bleibt, zeigt `lin trace`, was zurückgelesen wurde.

### ScheduledFrame (allgemeines periodisches Gerät)

`lin::ScheduledFrame` ist ein `MasterDevice`, das einen Auftrag (Header, Publish oder Subscribe) periodisch im Master-Task ausführt
(über `next()`/`on_done()` des Scheduler, Raster ca. 1 ms, kein Aufholen bei Verspätung, `start()/stop()` aus anderen Tasks erlaubt). Der Break-Test nutzt ihn; derselbe
Mechanismus trägt später Heartbeat und Status-Abfrage von CI-Bus-Geräten. Geräte müssen **vor** `start_task()` angemeldet werden.

### Break messen (Oszilloskop)

Der Break-Standardwert 13,5 Bit ist ein **Startwert ohne Messung**. Vorgehen:

1. Master-Rolle, Trigger auf fallende Flanke am LIN-TX des ESP (idealerweise zusätzlich am Bus nach dem Treiber), 1 ms/div.
2. `lin hdr 0x3D 0 50` sendet alle 50 ms einen Header (Break, Sync, PID `0x7D`) bis `lin stop`. Jeder Start setzt die Zähler von `lin status` (ok, timeout, checksum, echo, ungültig) auf 0; ein abgelehnter Start (Test läuft schon) lässt sie unverändert. Bei fester Anzahl kommt am Ende die Meldung `Header-Test beendet: N gesendet, M fehlgeschlagen`.
3. Messen: Low-Zeit des Breaks (soll ≥ 13 Bitzeiten der gewählten Baudrate: 1,354 ms bei 9600, 0,677 ms bei 19200), Delimiter (deutlich > 104 µs), Bitbreite des Sync-Bytes (104 µs), Lücke zwischen Break-Ende
   und Sync, Header-Gesamtdauer (≤ 5,25 ms), Schwankung über viele Frames, auch bei laufendem WLAN/MQTT.
4. Anpassen mit `lin brk bits …` und `lin brk delim …`, dauerhaft über die Kconfig-Werte `LIN_MASTER_BREAK_BITS_X10` und
   `LIN_MASTER_DELIMITER_EXTRA_US`.

Offen (nur durch Messung zu klären): ob der Break auf der realen Hardware lang genug und stabil ist, ob das Ende des Trägerbytes
(Wechsel der Baudrate) den Delimiter verkürzt, und ob der Wert bei verschiedenen ESP32-WROOM identisch ist (aus der Rechnung folgt: der Break
selbst ja, die Lücke Break→Sync hängt von der Last ab).

Das Werkzeug (`lin_break_tester.*`) lässt sich komplett abschalten (`LIN_MASTER_BREAK_TESTER`) und auf einem anderen ESP32 mit
`raw_header_fn()` ohne `LinMaster` verwenden.

## 2. MQTT im Master-Betrieb

Nur `<base>/status` und `<base>/info/…`, siehe [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md) und [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md).
