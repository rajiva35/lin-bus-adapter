# LIN-Master, Debugger und RS485

> **Teststand:** Alles hier ist auf dem Host mit simuliertem Bus getestet (Master 118, RS485 103, Konsole 73, MasterMqtt 10
> Prüfungen). **Nicht getestet:** Build mit echtem ESP-IDF, Betrieb an Hardware, Verhalten der Truma-Geräte, alle
> Zeitwerte am Oszilloskop. Zeitwerte unten sind **Rechenwerte**.

## 1. Rollen

Der Adapter läuft **entweder** als **Slave** (Truma iNet-Box-Emulation, wie bisher) **oder** als **Master**. Die Rolle gilt ab dem Start,
ein Wechsel erfordert einen Neustart.

| Thema | Verhalten |
|---|---|
| Wahl | NVS (Namespace `lba_role`, Schlüssel `role`), sonst Kconfig `LBA_DEFAULT_ROLE_MASTER` (Standard: Slave) |
| Ändern | USB-Konsole: `role set master` bzw. `role set slave`, dann `reboot` |
| IO27 (`LBA_ROLE_PIN`) | Ausgang des ESP. High = Master, hochohmig = Slave (externer Pulldown). Beim Start sofort hochohmig; High erst nach bestandener Bus-Prüfung |
| Bus-Prüfung | Vor dem Master-Start lauscht der Adapter `LBA_MASTER_PROBE_MS` (Standard 2 s) bei hochohmigem IO27. Hört er Verkehr, läuft bereits ein Master (z. B. der CP Plus) oder es gibt Störungen: Master wird **abgelehnt**, der Adapter läuft als Slave (`info/role` ≠ `info/role_requested`). `LBA_MASTER_FORCE` erzwingt den Master trotzdem |
| Rollenunabhängig | WLAN, MQTT, OTA, USB-Konsole, RS485 |
| Nur Slave | Truma-Bridge und ihre Topics (`heater/…`, `timer/…`, …), HA-Discovery |
| Nur Master | `lin …`-Befehle, MQTT nur `status` und `info/…` (Gerätetopics folgen mit den Geräten) |

## 2. Schnittstellen und Pins

| Schnittstelle | UART | Pins | Parameter |
|---|---|---|---|
| USB (Konsole, Debugger, Logs) | UART0 | USB-Seriell des Boards | wie `CONFIG_ESP_CONSOLE_UART_BAUDRATE` |
| LIN (Slave oder Master) | UART2 | TX 17, RX 16 | 9600 Baud, 8N2 |
| RS485 | UART1 | TX 25, RX 26 | 9600 Baud, 8N1, Halbduplex, kein DE/RE-Pin |
| Rollenumschaltung | – | IO27 | – |

## 3. LIN-Master

Komponente `components/lin_master/` (eigenständig, ohne Abhängigkeit zu anderen Teilen des Projekts, eigene Kconfig).

### Frame-Ablauf (`LinMaster::execute`)

1. Warten bis zum Mindestabstand zum vorigen Frame (Standard: Frame-Maximalzeit).
2. **Break** (Methode „Baudrate absenken“): Baudrate auf `9600 × 9 / Break-Bits` senken, Byte `0x00` senden (9 dominante Bits),
   Baudrate zurück. Das Stoppbit des Trägerbytes bildet den Delimiter.
3. Echo des Break-Bytes verwerfen, dann **Sync `0x55` + PID in einem Schreibaufruf**.
4. Echo prüfen (TX wird auf RX zurückgelesen): Abweichung = `ECHO_ERROR` (Kollision/Kurzschluss/kein Echo-Hardware).
5. Je Typ: nur Header (`HEADER_ONLY`), Master sendet Daten + Prüfsumme (`PUBLISH`) oder Antwort des Slaves lesen (`SUBSCRIBE`).

Ergebnis: `OK`, `TIMEOUT`, `CHECKSUM`, `ECHO_ERROR`, `INVALID`, `UART_ERROR`. Bei Fehlern bleiben die empfangenen Rohbytes erhalten.

### Zeiten (Rechenwerte bei 9600 Baud, 8N2 = 11 Bit/Zeichen, Break 13,5 Bit)

| Größe | Wert |
|---|---|
| Break (Low) | 1406 µs bei Baudrate 6400 (Spezifikation: mindestens 13 Bit = 1354 µs; Slave erkennt ab 11 Bit) |
| Delimiter | 312 µs (2 Stoppbits bei 6400 Baud) plus `LIN_MASTER_DELIMITER_EXTRA_US` |
| Frame maximal (8 Datenbytes, Faktor 1,4) | ca. 20,05 ms |
| Antwort-Timeout (8 Datenbytes) | 18 ms (Faktor × Antwortzeit + 3 ms Reserve) |

Quelle der Spezifikationswerte: LIN-Spezifikation laut Hersteller-Dokumenten (NXP/Microchip): Header nominal 34 Bit, Antwort
10 × (N+1) Bit, Maximalzeiten je 1,4-fach; Prüfung der Maximalzeit ist Sache von Werkzeugen/Tests, nicht der Knoten. Diese Zahlen sind für
10-Bit-Zeichen angegeben; mit 8N2 (11 Bit) sind es meine Umrechnungen. Ein Hersteller-Erratum beschreibt Slaves, die einen Delimiter von
nur 1 Bit nicht sicher erkennen, deshalb liegt der Standard-Delimiter deutlich darüber.

**Antwortlänge automatisch** (`lin rx <id>` ohne Länge): Der Master liest bis zu 5 ms Stille nach dem letzten Byte und wertet dann
n−1 Datenbytes + 1 Prüfsummenbyte.

### Prüfsumme

| Variante | Rechnung |
|---|---|
| `classic` | nur Datenbytes. Immer bei Diagnose-IDs 60..63 (`AUTO`) |
| `enhanced` | PID **mit** Paritätsbits (Spezifikation) |
| `enhanced-np` | PID **ohne** Paritätsbits (nur Experimente) |

Der Master hat **nichts mit dem Truma-Slave-Code zu tun**: Er steuert keine CP-Plus-Geräte, sondern Geräte am CI-Bus (zuerst der
Dometic-Kühlschrank RC 10.4). Das exakte Protokoll ist per Reverse Engineering zu ermitteln. Standard für Sendedaten ist die
Spezifikationsvariante `enhanced` (PID **mit** Paritätsbits; Kconfig `LIN_MASTER_DEFAULT_CHECKSUM`, zur Laufzeit `lin cs …`).
Sie passt zu den Community-Angaben zum Dometic-CI-Bus (siehe `CIBUS_DOMETIC.md`, **nicht verifiziert**). `enhanced-np` bleibt als
Experimentiervariante erhalten. Beim Lesen werden bei „enhanced“ beide Varianten akzeptiert; die passende nennt das Ergebnis.

### Baudrate und Stoppbits

Kconfig `LIN_MASTER_BAUD` (Standard **19200**) und `LIN_MASTER_STOP_BITS` (Standard **1**, also 8N1) gelten nur in der Master-Rolle.
Der Truma-Slave bleibt unverändert bei 9600 8N2. Die Werte stammen aus Community-Quellen zum Dometic-CI-Bus, nicht von Dometic.

### Diagnose-Transport (`lin diag`)

Frames `0x3C` (Anfrage) und `0x3D` (Antwort), classic. Single Frame (≤ 6 Bytes), First/Consecutive Frames bis 4095 Bytes,
Sequenznummern 1..15 dann 0..15. Nach der Anfrage wird `0x3D` gepollt, bis ein Frame mit passendem NAD kommt (`0x7F` = jeder NAD);
Slaves, die noch nicht bereit sind, antworten nicht (Timeout wird übersprungen). Zeitbudget je Frame: Standard 1 s.

### Geräte

`MasterDevice` (in `lin_master.h`): `type()`, `name()`, `poll()`. Im Master-Task wiederholt aufgerufen; ein Gerät reiht Aufträge ein
oder führt `execute()` selbst aus. Die Aufzählung `MASTER_DEVICE` (analog `TRUMA_DEVICE`) enthält bisher `NONE` und `DEBUG`.
Der **Debugger** ist kein Sondercode im Master, sondern die Konsole mit den `lin …`-Befehlen. Echte Geräte sind noch nicht umgesetzt.

## 4. USB-Konsole

Eine Zeile je Befehl. Jede Ausgabezeile beginnt mit `[DBG] `. Eingetippte Zeichen werden zurückgegeben (abschaltbar), Backspace und
Pfeiltasten werden behandelt. Befehlsnamen sind nicht case-sensitiv.

| Befehl | Wirkung |
|---|---|
| `help` | alle Befehle |
| `status` | gewählte/aktive Rolle, Laufzeit, freier Heap |
| `role` / `role set master\|slave` | Rolle anzeigen/speichern (wirksam nach `reboot`) |
| `reboot` | Neustart |
| `log on\|off` | Logmeldungen ein/aus (Debugger-Ausgabe bleibt). `on` kehrt zum Kconfig-Level zurück |
| `log level none\|error\|warn\|info\|debug\|verbose` | Log-Level setzen (Netzwerk-Stack bleibt bei INFO) |
| `lin status` | Konfiguration, Zeiten, Zähler (nur Master) |
| `lin trace on\|off` | jede Transaktion des Masters ausgeben (Befehle der Konsole nicht doppelt) |
| `lin tx <id> <hex…> [classic\|enhanced\|enhanced-np]` | Frame senden, 1..8 Datenbytes |
| `lin rx <id> [len 0..8] [classic\|enhanced\|enhanced-np]` | Antwort lesen, `0` = Länge automatisch |
| `lin txrx <id> <hex…> rx <id> [len 0..8] [wait <ms 0..5000>] [classic\|enhanced\|enhanced-np]` | Senden und unmittelbar danach einen Antwort-Frame lesen, ein Bus-Auftrag ohne Tippverzögerung. Der Lesevorgang läuft auch, wenn das Senden fehlschlägt. Die Prüfsumme gilt für beide Frames |
| `lin baud [<rate 1200..20000> [1\|2]]` | Baudrate/Stoppbits des Masters anzeigen oder zur Laufzeit ändern (Break-Berechnung folgt; nur RAM) |
| `lin diag <nad> <sid> [hex…]` | Diagnose-Anfrage, Antwort ausgeben |
| `lin brk` / `lin brk bits <10..30>` / `lin brk delim <µs>` | Break-Parameter anzeigen/ändern (nur RAM) |
| `lin echo on\|off` | Echo-Prüfung ein/aus |
| `lin cs classic\|enhanced\|enhanced-np` | Standard-Prüfsumme |
| `lin hdr <id> [anzahl, 0=bis stop] [abstand_ms]` | nur Header wiederholt senden (Break-Test). Läuft als `ScheduledFrame` im Master-Task, ohne eigenen Task |
| `lin stop` | Header-Test beenden |

`<id>`/`<nad>`: Dezimal oder `0x`-Hex. **Datenbytes sind immer hexadezimal** (`lin tx 0x20 01 FF`). Ausgabe z. B.:
`LIN SUB id=0x21 pid=0x61 enhanced len=3 [11 22 33] -> OK 12.3 ms`.

`lin tx` und `lin diag` senden **echte Frames auf den Bus**. An einem Bus mit echten Geräten können sie Einstellungen verändern.
Ein `lin scan` (alle IDs abfragen) gibt es bewusst nicht.

**`lin tx` holt keine Antwort ab.** Ein Publish-Frame hat in LIN keine Slave-Antwort; ein Slave antwortet nur auf seinen eigenen Header.
Wer „senden, dann lesen“ braucht, nimmt `lin txrx` (beides atomar im selben Bus-Auftrag, auch die Wartezeit dazwischen), z. B. für den
Dometic-Steuerframe: `lin txrx 0x0B 22 04 80 00 00 00 00 88 rx 0x0C 8 wait 40`.

`lin brk/cs/echo/baud` ändern den laufenden Master und übernehmen den Stand als ungespeicherte Änderung in `cfg` (siehe `CONFIG.md`).

### ScheduledFrame (allgemeines periodisches Gerät)

`lin::ScheduledFrame` ist ein `MasterDevice`, das einen Auftrag (Header, Publish oder Subscribe) periodisch im Master-Task ausführt
(Raster ca. 1 ms, kein Aufholen bei Verspätung, `start()/stop()` aus anderen Tasks erlaubt). Der Break-Test nutzt ihn; derselbe
Mechanismus trägt später Heartbeat und Status-Abfrage von CI-Bus-Geräten. Geräte müssen **vor** `start_task()` angemeldet werden.

### Break messen (Oszilloskop)

Der Break-Standardwert 13,5 Bit ist ein **Startwert ohne Messung**. Vorgehen:

1. Master-Rolle, Trigger auf fallende Flanke am LIN-TX des ESP (idealerweise zusätzlich am Bus nach dem Treiber), 1 ms/div.
2. `lin hdr 0x3D 0 50` sendet alle 50 ms einen Header (Break, Sync, PID `0x7D`) bis `lin stop`.
3. Messen: Low-Zeit des Breaks (soll ≥ 13 Bitzeiten der gewählten Baudrate: 1,354 ms bei 9600, 0,677 ms bei 19200), Delimiter (deutlich > 104 µs), Bitbreite des Sync-Bytes (104 µs), Lücke zwischen Break-Ende
   und Sync, Header-Gesamtdauer (≤ 5,25 ms), Schwankung über viele Frames, auch bei laufendem WLAN/MQTT.
4. Anpassen mit `lin brk bits …` und `lin brk delim …`, dauerhaft über die Kconfig-Werte `LIN_MASTER_BREAK_BITS_X10` und
   `LIN_MASTER_DELIMITER_EXTRA_US`.

Offen (nur durch Messung zu klären): ob der Break auf der realen Hardware lang genug und stabil ist, ob das Ende des Trägerbytes
(Wechsel der Baudrate) den Delimiter verkürzt, und ob der Wert bei verschiedenen ESP32-WROOM identisch ist (aus der Rechnung folgt: der Break
selbst ja, die Lücke Break→Sync hängt von der Last ab).

Das Werkzeug (`lin_break_tester.*`) lässt sich komplett abschalten (`LIN_MASTER_BREAK_TESTER`) und auf einem anderen ESP32 mit
`raw_header_fn()` ohne `LinMaster` verwenden.

## 5. RS485

Eigenes Protokoll, **unabhängig von USB und MQTT**, der ESP ist immer Slave und antwortet nur auf Anfrage. Auf UART1 wird **nie geloggt**.

**Befehl:** `#:` + genau 2 Buchstaben + optional Flag (`>` oder `<`) + optional `-` + 0 bis 6 Ziffern + `#`, z. B. `#:CI123456#`, `#:XX-100#`, `#:XX>-200#`, `#:XX<123456#`.

| Regel | |
|---|---|
| Auslösung | Das abschließende `#` löst den Befehl sofort aus, danach wartet der Parser auf eine neue Startfolge `#:` |
| Sync | Beliebig viele `#` vor dem `:` (`###:CI200#`) |
| Wert | Ohne Ziffern = 0 (`#:CI#` = `#:CI0#`); führende Nullen erlaubt, höchstens 6 Ziffern |
| Vorzeichen | `-` darf jeder Zahl vorangestellt werden (auch mit Flag: `#:XX>-200#`), Wertebereich −999999 … 999999. `-0` = 0; `-` ohne Ziffern wird wie `-0` behandelt (Wert 0, gültig). Kein `+` |
| Flag | `>` (größer) oder `<` (kleiner), **höchstens eines**, direkt nach den Buchstaben und vor dem Vorzeichen. Flag ohne Ziffern ist gültig (`#:XX>#` = Flag `>`, Wert 0). Die Bedeutung legt der jeweilige Handler fest |
| Buchstaben | Groß-/Kleinschreibung relevant |
| Ungültig | falsches Zeichen, > 6 Ziffern, < 2 Buchstaben, 3. Buchstabe, zwei Flags, Flag nach Vorzeichen oder Ziffern, zweites `-`, `-` nach Ziffern → Befehl verworfen. Ein `#` danach kann der Beginn eines neuen Befehls sein |
| Direkt hintereinander | `#:AB1##:CD2#` → zwei Befehle. `#:CI1#:CI2#` → nur der erste (das schließende `#` ist kein Start) |
| Zeitablauf | Unvollständiger Befehl wird nach `LBA_RS485_CMD_TIMEOUT_MS` (1 s) ohne Zeichen verworfen |
| Antwort | rohe Bytes ohne Rahmung. Unbekannte Befehle: keine Antwort |
| Echo | Während des Sendens und `echo_guard_ms` (20 ms) danach wird alles Empfangene verworfen: Echo des Wandlers und binäre Antworten, die selbst ein `#:` enthalten, lösen nichts aus |

**Befehle** (Code `main/rs485_commands.*`, Handler im RS485-Task, kurz und nicht blockierend). Ein Befehl wird mit
`dispatcher.add("CI", [](const Rs485Command& cmd, std::vector<uint8_t>& response) { …; return true; });` registriert (`cmd.value` ist
`int32_t`, `cmd.flag` ist `Rs485Flag::NONE`/`GREATER`/`LESS`), und zwar **vor** dem Start des Ports.

*Antwortformat:* `[Daten…] 0x13` = Erfolg (mit Daten, oder `0x13` allein = einfach ok); `[Grund] 0x27` = Fehler (mit Grund, oder `0x27` allein).
Liegt eine Information sofort vor, steht sie in der Antwort; sonst kommt nur `0x13`/`0x27` und der Status wird mit einem eigenen Befehl
abgefragt. Ein **bekannter** Befehl mit unpassendem Flag/Wert wird mit `0x01 0x27` abgewiesen, **unbekannte** Befehle bleiben ohne Antwort
(der Master läuft in seinen Timeout). Das Schema `>` = ein/starten, `<` = aus/abbrechen, ohne Flag = Status gilt nur für diese Befehle, nicht
allgemein; andere Befehle dürfen Daten oder über die Zahl einen Unterbefehl tragen.

| Befehl | Bedeutung | Antwort |
|---|---|---|
| `#:CW>#` | WLAN ein (wie `cfg set wifi.enable on` + `cfg save`, sofort, ohne Neustart) | `0x13` sofort (die Verbindung kommt später) · `0x04 0x27` keine SSID |
| `#:CW<#` | WLAN aus (dauerhaft) | `0x13` · `0x05 0x27` OTA läuft |
| `#:CW#` | WLAN-Status | `0x00 0x13` aus · `0x01 0x13` an, nicht verbunden · `0x02 0x13` an und verbunden |
| `#:CO>#` | OTA-Update starten (URL fest in der Firmware, `LBA_OTA_URL`) | `<Status> <Prozent> 0x13` · Fehler mit Füllbyte: `0x02 0x00 0x27` WLAN aus · `0x03 0x00 0x27` nicht verbunden · `0x05 0x00 0x27` läuft schon · `0x07 0x00 0x27` Start fehlgeschlagen |
| `#:CO<#` | OTA-Update abbrechen | `<Status> <Prozent> 0x13` (auch wenn nichts läuft) · `0x06 0x00 0x27` zu spät (Image wird geprüft/umgeschaltet) |
| `#:CO#` | OTA-Status (Polling) | `<Status> <Prozent> 0x13` |

*Auswertung im Master:* Eine Antwort gilt als gültig, wenn (1) das **erste** Byte `0x13` oder `0x27` ist (Antwort ohne Daten), **oder** (2) die Länge der Antwort
je Befehl fest ist und das **letzte** Byte `0x13` (Erfolg) oder `0x27` (Fehler) ist. Trifft beides nicht zu, ist die Antwort fehlerhaft.
Darum steht an erster Stelle nie `0x13`/`0x27` (Status 0..4, WLAN-Status 0..2, Gründe 1..7), das Prozentbyte dagegen bleibt unverändert (19 % = `0x13`,
39 % = `0x27`, z. B. `01 13 13`). **Erfolg und Fehler haben bei einem Befehl dieselbe Länge:** bei `CO` immer 3 Byte, der Fehler mit Füllbyte `0x00`
(`<Grund> 00 27`), sonst sähe der Erfolg `01 27 13` (Prozent 39) nach 2 Byte wie ein Fehler `01 27` aus. `CW`-Status (`<Wert> 13`) und `CW`-Fehler
(`<Grund> 27`) haben beide 2 Byte; `CW>`/`CW<` melden Erfolg mit `13` allein (Regel 1). Der Test `test_net` prüft das für alle 5022 möglichen Antworten.

*OTA-Status:* `0x00` IDLE · `0x01` RECEIVING · `0x02` FINISHING · `0x03` REBOOTING · `0x04` FAILED (wie `OtaState`). *Prozent:* 0..100, `0xFF` =
unbekannt (Gesamtgröße noch nicht bekannt, z. B. beim Verbindungsaufbau; nie 100 vor dem Ende, abgerundet). Direkt nach `CO>` meldet der
Adapter `0x01 0xFF`, auch wenn der Updater intern noch den Zustand des letzten Laufs zeigt. Ein Fehlschlag (`0x04`) liefert den letzten
Fortschritt; Details zum Grund gibt es noch nicht (dafür kann später ein eigener Befehl kommen). Einen Wert außer 0 (`#:CW5#`) oder ein
falsches Flag (`#:CO-1#`) weist jeder dieser Befehle ab: `CW` mit `0x01 0x27`, `CO` mit `0x01 0x00 0x27`.

*Fehlergründe* (Byte vor `0x27`): `0x01` ungültiger Parameter · `0x02` WLAN aus · `0x03` WLAN nicht verbunden · `0x04` keine SSID · `0x05` OTA läuft
· `0x06` OTA-Abbruch zu spät · `0x07` interner Fehler (z. B. Task nicht startbar, Speichern fehlgeschlagen). Erweiterbar.

Ist nur `CW>` gesendet und die Verbindung schlägt fehl, bleibt WLAN „an, nicht verbunden“ (`0x01`) und versucht es weiter (Zweitnetz nach 5
Fehlversuchen). Ist die OTA-Quelle falsch konfiguriert oder nicht erreichbar, endet das Update mit dem Zustand `0x04` (FAILED); der Grund steht im Konsolen-Log. Eine unbrauchbare Konfiguration (z. B. Token mit Leerzeichen) beantwortet `CO>` sofort mit `07 00 27`. Quellen: siehe `OTA.md`.

## 6. MQTT im Master-Betrieb

Nur `<base>/status` (`online`, Last-Will `offline`; beim Ausschalten von WLAN per Befehl wird `offline` selbst gemeldet) und `<base>/info/…` (`role`, `role_requested`, `ip`, `wifi_rssi`, `uptime`). Befehle werden noch ignoriert.

## 7. Konfiguration (Kconfig)

| Menü | Optionen |
|---|---|
| LIN-Bus-Adapter (lba) → Rolle | `LBA_ROLE_PIN` (27), `LBA_DEFAULT_ROLE_MASTER`, `LBA_MASTER_PROBE_MS` (2000), `LBA_MASTER_FORCE` |
| … → USB-Konsole | `LBA_ENABLE_CONSOLE`, `LBA_CONSOLE_ECHO` |
| … → RS485 | `LBA_ENABLE_RS485`, `LBA_RS485_UART_NUM`/`_TX_PIN`/`_RX_PIN`/`_BAUD`/`_CMD_TIMEOUT_MS` |
| LIN-Master (lin_master) | `LIN_MASTER_BREAK_BITS_X10` (135), `LIN_MASTER_DELIMITER_EXTRA_US`, `LIN_MASTER_RESPONSE_FACTOR_X10` (14), `LIN_MASTER_FRAME_GAP_MS` (0 = automatisch), `LIN_MASTER_TX_ECHO`, `LIN_MASTER_DEFAULT_CHECKSUM`, `LIN_MASTER_BREAK_TESTER` |

Die LIN-Pins und die UART-Nummer des Masters sind dieselben wie beim Slave (`LBA_LIN_*`). Die Laufzeit-Konfiguration (`cfg`, siehe `CONFIG.md`) liegt im NVS; JSON über USB gibt es nicht.
