# LIN-Master

[🇩🇪 Deutsch](LIN_MASTER.md) | [🇬🇧 English](LIN_MASTER.en.md)

Diese Seite beschreibt die Master-Rolle. Hardware, Pins und Rollenumschaltung: [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md). Bedienung über die Konsole
(`lin …`): [USB_DEBUGGER.md](USB_DEBUGGER.md). Einstellungen: Laufzeit `master.*` ([USB_DEBUGGER.md](USB_DEBUGGER.md)), Standardwerte
[CONFIG.md](CONFIG.md).

## 1. Überblick

Komponente `components/lin_master/` (eigenständig, ohne Abhängigkeit zu anderen Teilen des Projekts, eigene Kconfig).

Der Master hat **nichts mit dem Slave-Code der Slave-Devices zu tun**: Er steuert keine CP-Plus-Geräte, sondern Geräte am CI-Bus (zuerst der
Dometic-Kühlschrank RC 10.4). Das exakte Protokoll ist per Reverse Engineering zu ermitteln.

### Frame-Ablauf (`LinMaster::execute`)

1. Warten bis zum Mindestabstand zum vorigen Frame (Standard: Frame-Maximalzeit).
2. **Break** (Methode „Baudrate absenken“): Baudrate auf `Baudrate × 9 / Break-Bits` senken (bei 19200 Baud und 13,5 Bit: 12800 Baud), Byte `0x00` senden (9 dominante Bits),
   Baudrate zurück. Das Stoppbit des Trägerbytes bildet den Delimiter.
3. Echo des Break-Bytes verwerfen, dann **Sync `0x55` + PID in einem Schreibaufruf**.
4. Echo prüfen (TX wird auf RX zurückgelesen): Abweichung = `ECHO_ERROR` (Kollision/Kurzschluss/kein Echo-Hardware). Die Wartezeit ist Übertragungszeit der Bytes plus die Verzögerung des UART-Treibers (siehe unten) plus 5 ms Reserve. Bei `ECHO_ERROR` steht in der Ausgabe, was tatsächlich zurückgelesen wurde (bei `lin hdr` und Geräten über `lin trace on`; `Echo empfangen=[00 55]`, bei keinem Byte `Echo empfangen=nichts` mit dem Pegel am RX-Pin, siehe unten).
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
Ein Slave-Device hat seine Leitung fest im Descriptor (`inetbox`: 9600 8N2, die Alde-Beobachter 9600 8N2 bzw. 8N1, siehe [SLAVE_DEVICES.md](SLAVE_DEVICES.md)); `slave.baud`/`slave.stop` gelten nur für den Observer ohne Slave-Gerät, siehe [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md). Die Werte stammen aus Community-Quellen zum Dometic-CI-Bus, nicht von Dometic.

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

### Busfehler (Fault-Pin, MQTT, RS485)

Jedes Gerät vom Typ `DEVICE` führt ein eigenes Flag (`MasterDevice::bus_fault()`). Nach jeder Sequenz eines Geräts (`run_devices`) gilt: Endet ein Schritt mit `TIMEOUT`, `CHECKSUM`, `ECHO_ERROR`
oder `UART_ERROR`, wird das Flag **dieses Geräts** gesetzt. Läuft eine Sequenz vollständig mit `OK`, wird **sein** Flag gelöscht, ein anderes Gerät löscht es nicht. Ein ungültiger Auftrag
(`INVALID`) ändert nichts. Der globale Wert `LinMaster::bus_fault()` ist gesetzt, solange mindestens ein Gerät einen Fehler meldet. Er steuert den Fault-Pin (LED), `<base>/lin/bus_fault`, `#:CL#` und
`lin status` (Beschaltung und Werte: [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md)). Der Break-Test (`lin hdr`, Typ `SCHEDULED`) und Aufträge der Konsole (`lin rx`, `lin tx` usw.) gehören
keinem Gerät und ändern den Fehler nicht.

### RX-Timeout des UART-Treibers (Echo-Fehler bei jedem Header)

Der ESP-IDF-Treiber legt empfangene Bytes erst in den Ringpuffer, wenn der FIFO-Schwellwert erreicht ist oder die Leitung eine Zeit lang still war (RX-Timeout,
Standard **10 Zeichen**). Bei 19200 Baud sind das rund 5 ms. Das Echo des Headers (2 Bytes, rund 1 ms) war damit erst nach rund 6 ms lesbar, die Echo-Wartezeit
des Masters war aber nur 6 ms lang (nach Abzug der Übertragungszeit blieb keine Reserve): Jeder Header endete im `ECHO_ERROR`, obwohl das Signal am RX-Pin
einwandfrei war (am Oszilloskop bestätigt). Beim Break selbst gab es keinen Fehler: Das Trägerbyte `0x00` ist für den Empfänger ein gültiges Byte, sein Stoppbit ist High.

Der Master stellt den RX-Timeout auf **1 Zeichen** (`uart_set_rx_timeout`, in `setup()` und nach `lin baud`) und rechnet diese Verzögerung in die Echo- und
Antwortwartezeit ein. Die Ursache ist aus dem Code und dem Verhalten des Treibers abgeleitet.
Falls `ECHO_ERROR` am Gerät bleibt, zeigt die Ausgabe des Befehls (bei `lin hdr` und Geräten `lin trace on`), was zurückgelesen wurde.

### Echo-Prüfung aus (`lin echo off`)

`lin echo off` (oder `master.echo` aus) schaltet nur die **Prüfung** ab, nicht das Echo selbst: Ein LIN-Transceiver gibt alles Gesendete auf RX zurück, auch bei ausgeschalteter Prüfung. Bei `SUBSCRIBE` nimmt der Master
das Echo (Sync + PID) deshalb trotzdem aus dem Empfangspuffer, wertet es aber nicht aus; ein Echo-Fehler entsteht dann nie. Fehlt das Echo (Aufbau ohne Rückleitung), sind die ersten empfangenen Bytes schon die Antwort und bleiben erhalten.
Header ohne Antwort (`lin hdr`) und `PUBLISH` ändern sich nicht.

**Bekannte Grenze:** Ohne Echo-Hardware und mit ausgeschalteter Prüfung wird eine Antwort, die genau mit `0x55` und der PID beginnt, als Echo verbraucht (praktisch ausgeschlossen).

### Echo-Fehler ohne Bytes: Pegel am RX-Pin

Bei `ECHO_ERROR`, wenn **gar kein** Byte zurückkam, hält der Master den Pegel am RX-Pin im Fehlermoment fest. Die Ausgabe zeigt ihn hinter `Echo empfangen=nichts` (bei `lin hdr` und Geräten über `lin trace on`):

* `(RX-Pin low: Bus dauerhaft dominant oder Kurzschluss?)`: RX liegt dauerhaft auf Low, etwas hält den Bus dominant (anderes Gerät, Kurzschluss, Transceiver).
* `(RX-Pin high: nichts empfangen)`: Der Bus ist frei, das gesendete Signal kam aber nicht zurück (z. B. Transceiver nicht aktiv, TX-Pfad).

### Echo und Antwort ohne Pause: FIFO-Schwelle 1

Der UART-Treiber legt empfangene Bytes erst in den Ringpuffer, wenn der FIFO-Schwellwert erreicht ist **oder** die Leitung mindestens `rx_timeout` Zeichen still war. Beginnt ein Slave seine Antwort schneller als ein Zeichen nach dem Header
(bei 19200 Baud unter 0,52 ms), gibt es zwischen Echo und Antwort keine Pause: Das Echo wird erst zusammen mit der ganzen Antwort lesbar (bei 19200 Baud nach etwa 6,3 bis 8 ms), das Echo-Fenster des Masters endet aber nach 7 ms.
Die Folge war ein sporadisches `ECHO_ERROR` ohne Bytes, am Dometic-Kühlschrank beobachtet, dessen Antwortverzug schwankt. Der Master setzt deshalb die FIFO-Schwelle auf 1 (`uart_set_rx_full_threshold`, nach dem Start und nach jeder Änderung von Baudrate oder
Stoppbits): Jedes Byte wird sofort ausgeliefert, die Echo-Wartezeit hängt nicht mehr vom Slave ab. Die Ursache ist aus dem Treibermodell abgeleitet, der Antwortverzug des Kühlschranks wurde nicht gemessen.

### Rohmodus (`lin rx <id> raw [max]`)

Für Debugging und Reverse Engineering: Nach dem Header werden **alle** Bytes gelesen, die kommen, bis die Leitung still ist (5 ms nach dem letzten Byte) oder `max` erreicht ist (Standard 32, höchstens 64). Es gibt keine Längen- und
Prüfsummenauswertung. Das Ergebnis ist `OK`, wenn mindestens ein Byte kam, sonst `TIMEOUT`. Das Header-Echo gehört nicht zu den Rohdaten; die Echo-Prüfung gilt wie sonst. Beispiel: `lin rx 0x0c raw` zeigt
`LIN SUB id=0x0C pid=0x4C roh 11 Bytes [22 01 02 05 00 00 80 90 78 …] -> OK 9.1 ms`. Das Wartezeit-Limit für das erste Byte ist die Antwortzeit für 8 Bytes (`Request::timeout_ms` überschreibt sie).

### ScheduledFrame (allgemeines periodisches Gerät)

`lin::ScheduledFrame` ist ein `MasterDevice`, das einen Auftrag (Header, Publish oder Subscribe) periodisch im Master-Task ausführt
(über `next()`/`on_done()` des Scheduler, Raster ca. 1 ms, kein Aufholen bei Verspätung, `start()/stop()` aus anderen Tasks erlaubt). Der Break-Test (`lin hdr`) nutzt ihn und `lin repeat` (bis zu 8 Instanzen `rep1` bis `rep8`, jede mit einer Sequenz aus 1 bis 8 Schritten und einem Ergebnis-Callback pro Ausführung); derselbe
Mechanismus tragen die Geräte der Registry (z. B. die Status-Abfrage des Dometic-Kühlschranks). Geräte müssen **vor** `start_task()` angemeldet werden.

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
