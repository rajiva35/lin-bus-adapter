# USB-Debugger und Laufzeit-Konfiguration

[🇩🇪 Deutsch](USB_DEBUGGER.md) | [🇬🇧 English](USB_DEBUGGER.en.md)

Alles, was sich über die USB-Konsole (UART0) bedienen und einstellen lässt, steht auf dieser Seite. Einstellungen, die **nur** über `menuconfig` möglich
sind, stehen in [CONFIG.md](CONFIG.md).

## 1. Verbindung und Bedienung

* USB-Seriell des Boards, Baudrate laut `CONFIG_ESP_CONSOLE_UART_BAUDRATE`. Eine Zeile je Befehl.
* Jede Ausgabezeile beginnt mit `[DBG] `. Eingetippte Zeichen werden zurückgegeben (Kconfig `LBA_CONSOLE_ECHO`), Backspace und Pfeiltasten werden
  behandelt. Befehlsnamen sind nicht case-sensitiv.
* Die Konsole ist nur per USB erreichbar. Sie lässt sich mit `LBA_ENABLE_CONSOLE` ganz abschalten.

## 2. Befehle

| Befehl | Wirkung |
|---|---|
| `help` | alle Befehle |
| `status` | Rolle, Laufzeit, Heap (frei, Minimum, größter Block), Firmware (Version, Slot, Bestätigung), Grund des letzten Neustarts, **Log (an/aus, aktueller und höchster möglicher Level)**, WLAN/MQTT (an/aus, verbunden)/OTA, ungespeicherte `cfg`-Änderungen, **Safe-Mode-Hinweis** (Start-Schutz), **freier Stack aller eigenen Tasks** (siehe unten) |
| `role` / `role set master\|slave` | Rolle anzeigen/speichern (wirksam nach `reboot`) |
| `reboot` | Neustart |
| `ota` / `ota start` / `ota cancel` | **OTA-Update über WLAN** (von GitHub bzw. der festen URL, siehe [OTA.md](OTA.md)): Status anzeigen, starten, abbrechen. Braucht WLAN (`wifi.enable`), aber weder RS485 noch MQTT. Ein Image von Hand per USB einspielen geht damit nicht (bewusst) |
| `pin` / `pin <gpio>` / `pin <gpio> out\|in\|high\|low\|pulldown` | **Pin-Debugger:** freie GPIO-Pins anzeigen und ändern, beide Rollen, **nichts wird gespeichert**, siehe Abschnitt 2a |
| `factory-reset` / `factory-reset confirm` | **Werkseinstellungen:** löscht den gesamten NVS-Speicher (Rolle, alle `cfg`-Werte, WLAN-/MQTT-Zugangsdaten, `ota.token`) und startet neu. Ohne `confirm` erscheint nur eine Warnung. Danach verhält sich der Adapter wie frisch geflasht (Rolle laut Kconfig, WLAN aus). Firmware und OTA-Slots bleiben erhalten. Nur über USB, nicht über RS485 |
| `log on\|off` | Logmeldungen ein/aus (Debugger-Ausgabe bleibt). `on` kehrt zum Start-Level `LBA_LOG_DEFAULT_LEVEL` zurück |
| `log level none\|error\|warn\|info\|debug\|verbose [lin\|truma\|all\|<tag>]` | Laufzeit-Log-Level setzen (Skala von ESP-IDF). Ohne Tag für alle Komponenten (siehe unten zu fremden Komponenten), sonst nur für den Tag: `lin` = LIN-Kern, `truma` = Truma-Anwendungsschicht, oder ein beliebiger Tag. Was der LIN-Kern überhaupt meldet, legt `LBA_LIN_CORE_LOG_LEVEL` zur Übersetzungszeit fest ([CONFIG.md](CONFIG.md)). Die Frames des Observers erscheinen als INFO, ein kleinerer Level unterdrückt sie bewusst |
| `log level save [off]` | Sichert den **aktuellen Gesamt-Level** für Softwareneustarts: Er gilt nach `reboot`, Update, Absturz (Panic) und Watchdog-Neustart wieder, nicht nach dem Ausschalten oder dem Reset-Taster (der Speicher liegt im RTC-RAM). Einstellungen einzelner Tags werden nicht gesichert. `log level save off` löscht die Sicherung. `status` zeigt den gesicherten Level in der Log-Zeile; beim Start meldet die Firmware, wenn sie ihn wiederhergestellt hat. |
| `cfg …` | Laufzeit-Konfiguration, siehe Abschnitt 4 |
| `lin …` | LIN-Master, siehe Abschnitt 3 (nur im Master-Betrieb) |
| `slave` / `slave list <id>` | **Slave-Devices** der Firmware (Kennung, feste LIN-Leitung, Zustand; mit `<id>` auch die Einstellung). Beide Rollen. Siehe [SLAVE_DEVICES.md](SLAVE_DEVICES.md) |
| `slave resp set <id> <byte> […]` / `del <id>` / `clear` / `list` | **feste Antworten des Debug-Slaves** (`dev.dbg_slave`, Rolle Slave): Er antwortet auf den Header der ID mit diesen Daten (1 bis 8 Bytes hex), damit sich ein Master ohne echtes Gerät entwickeln lässt. `list` zeigt die Tabelle und die Zähler (Echo ok/fehlt/abweichend, längste Zeit PID bis Senden). Nur im RAM. Siehe [SLAVE_DEVICES.md](SLAVE_DEVICES.md), Abschnitt 7 |
| `master` / `master list <id>` | **Master-Devices** der Firmware (Kennung, feste LIN-Konfiguration, Frame-IDs, Zustand; mit `<id>` auch Einstellung und Scheduler-Zähler). Beide Rollen. Siehe [MASTER_DEVICES.md](MASTER_DEVICES.md) |

Bei `info` (Normalbetrieb) melden nur der Adapter selbst und seine Komponenten; NimBLE, WLAN, PHY und andere Teile von ESP-IDF zeigen nur Warnungen und Fehler. Ihre technischen Meldungen erscheinen ab `debug`, die Meldungen der MQTT-Warteschlange (`outbox`) erst ab `verbose`.

## 2a. Pin-Debugger (`pin`)

Ändert GPIO-Pins zur Laufzeit, in **beiden Rollen** (Master und Slave). **Nichts wird gespeichert**; ein Neustart (`reboot`) stellt alles wieder her.
Dasselbe gibt es über RS485 als `#:CP…#` ([RS485.md](RS485.md)).

```
pin                      alle änderbaren Pins mit Modus, Pegel und Pull
pin <gpio>               ein Pin anzeigen
pin <gpio> out           Ausgang (Pegel Low; war er schon Ausgang, bleibt der Pegel)
pin <gpio> in            Eingang ohne Pull (offen)
pin <gpio> high          Eingang: Pullup | Ausgang: High
pin <gpio> low           Eingang: kein Pull (offen) | Ausgang: Low
pin <gpio> pulldown      Eingang: Pulldown | Ausgang: Low
```

Beispiel: `pin 13 out`, `pin 13 high` (Ausgang High), `pin 13 in`, `pin 13` zeigt `GPIO 13: Eingang, Pegel 0, ohne Pull` (die Anzeige folgt der Firmwaresprache, hier deutsch).

* **Geschützt** (Fehlermeldung, Hardware bleibt unberührt): RX/TX von UART0 (USB, GPIO 1/3), UART1 (RS485) und UART2 (LIN) sowie der Rollen-Pin (Standard GPIO 27).
  **Nicht vorhanden/reserviert:** GPIO 6..11 (Flash) und alle Nummern, die der ESP32 nicht hat.
* **Änderbar** sind alle übrigen Pins, auch **CS** und **Fault**. Das stört die laufende Funktion bis zum Neustart.
* GPIO 34..39 sind reine Eingänge: kein Ausgang, kein Pullup/Pulldown (Meldung).
* Der angezeigte Pegel ist der **echte Pegel am Pin**, auch bei einem Ausgang (zeigt z. B. einen Kurzschluss). Ein Pin, den weder der Debugger noch die Firmware
  gesetzt hat, steht als „unverändert (Modus unbekannt)“ in der Liste; CS (Ausgang) und Fault (Ausgang, LED) trägt die Firmware beim Start ein.
* GPIO 0, 2, 5, 12 und 15 sind Strapping-Pins: Ein von außen erzwungener Pegel beim Einschalten ändert das Startverhalten (siehe [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md)).

## 3. LIN-Master-Befehle (`lin …`)

Hintergrund und Zeitwerte: [LIN_MASTER.md](LIN_MASTER.md).

| Befehl | Wirkung |
|---|---|
| `lin status` | Konfiguration (inkl. Echo und Trace ein/aus), Zeiten, Zähler, Busfehler (`Busfehler: an (Fault-Pin GPIO 2)`) (nur Master) |
| `lin trace on\|off` | Transaktionen **anderer Quellen** ausgeben (z. B. `lin hdr`, später Master-Devices). Konsolenbefehle (`lin rx`, `lin tx` …) drucken ihr Ergebnis immer selbst und werden nicht doppelt gezeigt. Der Zustand steht in `lin status` (`trace on/off`) |
| `lin tx <id> <hex…> [classic\|enhanced\|enhanced-np]` | Frame senden, 1..8 Datenbytes |
| `lin rx <id> [len 0..8] [classic\|enhanced\|enhanced-np]` | Antwort lesen, `0` = Länge automatisch |
| `lin rx <id> raw [max 1..64]` | **Rohmodus:** alle Bytes nach dem Header bis zur Stille, höchstens `max` (Standard 32), ohne Prüfsummenauswertung. Für Debugging und Reverse Engineering, siehe [LIN_MASTER.md](LIN_MASTER.md) |
| `lin txrx <id> <hex…> rx <id> [len 0..8] [wait <ms 0..5000>] [classic\|enhanced\|enhanced-np]` | Senden und unmittelbar danach einen Antwort-Frame lesen, ein Bus-Auftrag ohne Tippverzögerung. Der Lesevorgang läuft auch, wenn das Senden fehlschlägt. Die Prüfsumme gilt für beide Frames |
| `lin txtx <id> <hex…> tx <id> <hex…> [rx <id> [len 0..8]] [wait <ms 0..5000>] [classic\|enhanced\|enhanced-np]` | Zwei Sende-Frames mit Pause dazwischen (`wait`, Standard 0) und optional ein Lese-Frame danach, ein Bus-Auftrag. Z. B. Frame mit gesetztem Flag, 40 ms, derselbe Frame ohne Flag, Status lesen (SYNC-Impuls). Jeder Schritt läuft, auch wenn ein früherer fehlschlägt. Die Prüfsumme gilt für alle Frames |
| `lin baud [<rate 1200..20000> [1\|2]]` | Baudrate/Stoppbits des Masters anzeigen oder zur Laufzeit ändern (die Break-Baudrate wird neu berechnet; nur RAM) |
| `lin diag <nad> <sid> [hex…]` | Diagnose-Anfrage, Antwort ausgeben |
| `lin brk` / `lin brk bits <10..30>` / `lin brk delim <µs>` | Break-Parameter anzeigen/ändern (nur RAM) |
| `lin echo on\|off` | Echo-Prüfung ein/aus. Auch bei „aus“ wird ein vorhandenes Echo aus dem Empfangspuffer genommen, nur nicht geprüft (siehe [LIN_MASTER.md](LIN_MASTER.md)) |
| `lin cs classic\|enhanced\|enhanced-np` | Standard-Prüfsumme |
| `lin hdr <id> [anzahl, 0=bis stop] [abstand_ms]` | nur Header wiederholt senden (Break-Test). Läuft als `ScheduledFrame` im Master-Task, ohne eigenen Task. Setzt beim Start die Zähler von `lin status` auf 0. Bei fester Anzahl meldet am Ende `Header-Test beendet: N gesendet, M fehlgeschlagen` (nicht nach `lin stop` und nicht bei Anzahl 0) |
| `lin repeat <abstand_ms 10..3600000> [anzahl, 0=bis stop] <tx\|rx\|txrx\|txtx\|hdr …>` | einen Auftrag **wiederholt** ausführen, z. B. als Heartbeat oder zyklische Status-Abfrage. Nach dem Abstand (und der optionalen Anzahl) folgen genau die Argumente des Einzelbefehls (derselbe Parser, dieselben Fehlermeldungen), bei `hdr` nur die ID. Es laufen bis zu 8 Aufträge **nebeneinander** (`#1` bis `#8`, der erste freie Platz wird genommen); jeder ist ein Master-Gerät im Master-Task und läuft in **einem** Bus-Auftrag, `txrx` und `txtx` also ohne fremden Verkehr dazwischen. Beispiel: `lin repeat 500 tx 0x1A 01 02 03` sendet alle 500 ms einen Steuerframe. Ausgabe: die **Antwort der ersten Ausführung**, danach nur noch Fehler (bei neuer Fehlerart, nicht bei jeder Wiederholung) und `wieder OK`; bei fester Anzahl am Ende `Wiederholung #n beendet: N gesendet, M fehlgeschlagen`. Jeden Frame zeigt `lin trace on` (dann entfällt die eigene Ausgabe). Mindestabstand 10 ms. Senden stört aktive Master-Geräte und gibt die Warnzeile aus (Lesen mit `rx` nicht) |
| `lin repeat status` | laufende Wiederholungen mit Abstand, Anzahl, gesendet/fehlgeschlagen und Befehl |
| `lin repeat stop [<n>\|all]` | Wiederholung `n` beenden, ohne Angabe oder mit `all` alle |
| `lin stop` | Header-Test und alle Wiederholungen beenden |

`<id>`/`<nad>`: Dezimal oder `0x`-Hex. **Datenbytes sind immer hexadezimal** (`lin tx 0x20 01 FF`). Ausgabe z. B.:
`LIN SUB id=0x21 pid=0x61 enhanced len=3 [11 22 33] -> OK 12.3 ms`.

`lin tx` und `lin diag` senden **echte Frames auf den Bus**. An einem Bus mit echten Geräten können sie Einstellungen verändern. Ein `lin scan`
(alle IDs abfragen) gibt es bewusst nicht. **`lin tx` holt keine Antwort ab** (ein Publish-Frame hat in LIN keine Slave-Antwort); wer „senden, dann
lesen“ braucht, nimmt `lin txrx`, wer „senden, Pause, senden“ braucht, `lin txtx`, z. B. für den SYNC-Impuls des Dometic-Steuerframes:
`lin txtx 0x0B 22 04 80 00 00 00 00 88 tx 0x0B 22 04 80 00 00 00 00 80 rx 0x0C 8 wait 40`.

`lin brk/cs/echo/baud` ändern den laufenden Master und übernehmen den Stand als *ungespeicherte* Änderung in `cfg`; ein gefundener guter Wert braucht
dann nur noch `cfg save`.

**Mit aktivem Master-Device** gibt dieses die Leitung vor (Baudrate, Stoppbits, Prüfsumme, Break, Delimiter): `lin baud/brk/cs` mit einem Wert werden abgelehnt, `lin status` zeigt
`Leitung vorgegeben von Master-Gerät(en): <Kennungen>`, und die Werte des Geräts landen nie in `master.*`. `lin echo` bleibt frei. `lin tx/txrx/txtx/hdr` und `lin repeat` (außer mit `rx`) senden mit einer Warnzeile. Siehe [MASTER_DEVICES.md](MASTER_DEVICES.md), Abschnitt 4.

## 4. Laufzeit-Konfiguration (`cfg`)

Alles, was vom Fahrzeug oder der Umgebung abhängt, wird hier eingestellt und im NVS gespeichert. Die **Standardwerte** kommen aus `menuconfig`
([CONFIG.md](CONFIG.md)); Pins, UART-Nummern, MQTT-Topic-Aufbau, Discovery-Namen und die OTA-Quelle bleiben fest im Code.

```
cfg                      alle Werte (* = nicht gespeichert, (Standard) = Standardwert; die Schalter dev.<id> tragen (Master-Gerät) bzw. (Slave-Gerät))
cfg get <key>            Wert, Hilfetext, Bereich, ob Neustart nötig ist
cfg set <key> <wert>     setzt NUR im RAM; Leerzeichen im Wert sind erlaubt, leer = ""
cfg save                 schreibt die geänderten Werte in den Speicher
cfg reset <key>|all      zurück auf Standard (RAM; dauerhaft erst mit cfg save)
cfg load                 nur im Safe Mode: gespeicherte Werte in den RAM laden (siehe Start-Schutz)
```

Nach einem Neustart gilt wieder der **gespeicherte** Stand: ein Fehlversuch am Bus bleibt also nicht hängen. Werte gleich dem Standard werden nicht
gespeichert, sondern gelöscht, damit geänderte Firmware-Standards nach einem Update wirken. Geheime Werte (Passwörter) werden bewusst im Klartext
angezeigt, die Konsole ist nur per USB erreichbar; `ota.token` wird nie angezeigt.

### Schlüssel

| Schlüssel | Wirkt | Standard | Bedeutung |
|---|---|---|---|
| `wifi.enable` | sofort | `off` | WLAN (und damit MQTT/OTA) ein/aus; Einschalten nur mit SSID. Auch per RS485 `#:CW>#`/`#:CW<#` (dort sofort gespeichert) |
| `wifi.ssid`, `wifi.pass` | beim nächsten Einschalten | leer | Primäres Netz (Passwort leer = offen, sonst 8..63 Zeichen) |
| `wifi.ssid2`, `wifi.pass2` | beim nächsten Einschalten | leer | Rückfallnetz |
| `mqtt.enable` | sofort | `on` | MQTT an/aus, ohne die Einstellungen zu löschen (wie `wifi.enable` für WLAN). Aus = MQTT stoppt (der Adapter meldet vorher `offline`), `mqtt.uri`/`user`/`pass` bleiben gespeichert. MQTT läuft nur mit WLAN **und** gesetztem `mqtt.uri`. `status` zeigt `MQTT aus (mqtt.enable)` |
| `mqtt.uri` | sofort (MQTT startet neu) | leer | Broker-Adresse **inklusive Port**, z. B. `mqtt://192.168.1.10:1883` oder `mqtts://broker.example:8883`. Schema `mqtt://`, `mqtts://`, `ws://` oder `wss://`. Einen eigenen Port-Schlüssel gibt es nicht. Ohne Port gilt der Standardport des Schemas (nach `esp-mqtt`: 1883, 8883, 80, 443). Leer = MQTT aus |
| `mqtt.user`, `mqtt.pass` | sofort (MQTT startet neu) | leer | Benutzername und Passwort des Brokers (nicht in die URI schreiben). Leer = ohne Anmeldung |
| `ota.token` | beim nächsten OTA-Start | leer | GitHub-Token (PAT) für OTA aus einem privaten Repository. Leer = Standard aus menuconfig. Wird nie angezeigt; `cfg save` legt es im NVS ab (überlebt OTA). Details: [OTA.md](OTA.md) |
| `ota.mqtt` | Neustart | `off` | OTA über MQTT: Home-Assistant-Buttons *Firmware Update* / *Cancel Firmware Update* und Status-Sensoren. Aus = nichts davon wird veröffentlicht. Details: [OTA.md](OTA.md), Abschnitt 3.1 |
| `id.suffix` | Neustart | leer | Suffix für mehrere Adapter an einem Broker (1..16 Zeichen: Buchstaben, Ziffern, `-`, `_`, Anfang/Ende Buchstabe oder Ziffer, keine Leerzeichen). Hängt `_<suffix>` an Base-Topic und Node-ID, `-<suffix>` an Client-ID und Hostname, den Suffix an den HA-Gerätenamen. Mit `cfg save` im NVS, überlebt OTA, gilt erst nach `reboot`. Details: [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md), Abschnitt 7 |
| `tz` | Neustart | Kconfig (CET/CEST) | POSIX-Zeitzone, z. B. `CET-1CEST,M3.5.0,M10.5.0/3` |
| `clock.from_cp` | sofort | `off` | Slave: der CP Plus stellt die ESP-Uhr (statt SNTP; SNTP wird dann nicht benutzt). Nur solange das Slave-Gerät `inetbox` aktiv ist. Auch per RS485 `#:Ct<1#`/`#:Ct<0#` und MQTT `clock/from_cp/set` (dort sofort gespeichert) |
| `slave.checksum` | Neustart | `enhanced-np` | Prüfsumme des Observers **ohne aktives Slave-Gerät**: `classic`, `enhanced` oder `enhanced-np` (Variante der iNet-Box). Ein aktives Slave-Gerät bringt seine Prüfsumme selbst mit |
| `slave.observer` | Neustart | aus | Observer: nur mithören, nichts senden. Läuft neben einem aktiven Slave-Gerät oder allein (Rolle Slave) |
| `alde.tap_pin` | Neustart | -1 (aus) | Master-Rolle mit eingeschaltetem `dev.alde_3020` oder `dev.alde_3030p`: GPIO-Eingang, an dem der Adapter zusätzlich den internen Alde-Bus mitliest (nur Lesen, ohne Pull, `-1` = aus). Verdrahtung und Pegel: [CIBUS_ALDE.md](CIBUS_ALDE.md), Abschnitt 9 |
| `slave.baud` | Neustart | 9600 | Baudrate des Observers (1200..20000), **nur ohne aktives Slave-Device**; mit aktivem Slave-Device bleibt der Wert gespeichert, wirkt aber nicht (Hinweis beim Setzen) |
| `slave.stop` | Neustart | 2 | Stoppbits des Observers (1..2), **nur ohne aktives Slave-Device**; mit aktivem Slave-Device bleibt der Wert gespeichert, wirkt aber nicht (Hinweis beim Setzen) |
| `master.baud` | sofort | 19200 | Baudrate des Masters (1200..20000) |
| `master.stop` | sofort | 1 | Stoppbits des Masters |
| `master.checksum` | sofort | `enhanced` | Standard-Prüfsumme (`classic`, `enhanced`, `enhanced-np`) |
| `master.brk_bits` | sofort | 13,5 | Break-Länge in Bitzeiten (10..30) |
| `master.delim` | sofort | 0 | Zusätzliche High-Zeit nach dem Break in µs |
| `master.echo` | sofort | an | Echo der eigenen Sendedaten prüfen |
| `master.resp` | sofort | 1,4 | Faktor für Antwort-/Frame-Timeout |
| `master.gap_ms` | sofort | 0 | Mindestabstand zwischen Frames (0 = automatisch) |
| `dev.<id>` (Slave) | Neustart | `off` | **Slave-Device** ein/aus (z. B. `dev.inetbox`), nur über die USB-Konsole. Es ist höchstens ein Slave-Device aktiv: Einschalten schaltet ein anderes im RAM aus (die Ausgabe von `cfg set` sagt es). Ohne eingeschaltetes Slave-Device ist die Slave-Rolle passiv. Liste: `slave`. Details: [SLAVE_DEVICES.md](SLAVE_DEVICES.md) |
| `dev.<id>` (Master) | Neustart | `off` | **Master-Device** ein/aus, ein Schlüssel je Gerät im Namensraum `dev.` (z. B. `dev.dom_rc10`), nur über die USB-Konsole. Einschalten nur, wenn das Gerät zu den eingeschalteten passt (gleiche LIN-Leitung, keine gemeinsamen Frame-IDs), sonst Meldung mit den Geräten, die zuerst aus müssen. Liste der Geräte: `master`. Details: [MASTER_DEVICES.md](MASTER_DEVICES.md) |

`master.*` lässt sich auch in der Slave-Rolle einstellen, greift aber erst, wenn der Master läuft; ebenso `slave.*` im Master. Mit aktivem Master-Device bleiben die Leitungswerte (`master.baud/stop/checksum/brk_bits/delim`) gespeichert, wirken aber nicht (Hinweis beim Setzen). Die Rolle selbst liegt im
NVS-Namespace `lba_role` (`role set …`). Die RS485-Baudrate ist fest.

### Observer / Sniffer einrichten

1. Ohne aktives Slave-Gerät (Standard, `dev.inetbox` aus) und in der Rolle Slave: `cfg set slave.observer on`, dazu die Leitung des fremden Busses, z. B.
   `cfg set slave.baud 19200`, `cfg set slave.stop 1` und `cfg set slave.checksum enhanced` (oder `classic`, bei Truma-Bus `enhanced-np`)
2. `cfg save`, `reboot`
3. Die mitgehörten Frames erscheinen **als INFO im Log** (Tag `lin_observer`). Ein kleinerer Laufzeit-Level (z. B. `log level warn`) unterdrückt sie bewusst, mit
   `log level info` kommen sie wieder. Beim Start meldet die Firmware, dass der Observer aktiv ist.

Neben einem aktiven Slave-Gerät (z. B. `dev.inetbox` an) benutzt der Observer die Einstellungen des Geräts; `slave.baud`, `slave.stop` und `slave.checksum`
gelten dann nicht. Ausnahme: Der Debug-Slave (`dev.dbg_slave`) hat kein festes Profil und benutzt diese Werte. Der Lese-Task stellt den UART-Treiber so ein, dass jedes Byte sofort ausgeliefert wird (FIFO-Schwelle 1, RX-Timeout 1 Zeichen); mit den IDF-Standardwerten kämen die Bytes gebündelt und verspätet an, und die Zeitstempel und Lücken im Log stimmten nicht. Beschreibung der Ausgabe: [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md).

### WLAN, MQTT, OTA ein- und ausschalten

* **WLAN ist standardmäßig aus.** Der Schalter ist `wifi.enable`. Er wirkt **sofort und ohne Neustart** und schaltet WLAN, MQTT und OTA gemeinsam. Eine
  gesetzte SSID allein schaltet nichts ein.
* **Einschalten braucht `wifi.ssid`.** `cfg set wifi.enable on` ohne SSID wird abgelehnt; die Zugangsdaten müssen also zuerst über die USB-Konsole
  gesetzt werden (über RS485 lassen sie sich nicht einstellen).
* MQTT läuft, wenn WLAN läuft, `mqtt.uri` gesetzt **und** `mqtt.enable` an ist (Standard an); gestartet wird es erst, wenn das WLAN verbunden ist. Mit `cfg set mqtt.enable off` lässt sich MQTT abschalten, ohne die Konfiguration zu löschen. Beim Ausschalten meldet der Adapter vorher `offline` auf `<base>/status`.
* Ändern sich `mqtt.uri`, `mqtt.user` oder `mqtt.pass` bei laufendem WLAN, startet MQTT sofort mit den neuen Daten neu.
* **Anmeldung abgelehnt** (falscher Benutzer oder falsches Passwort, nicht autorisiert): Der Adapter schreibt den Grund ins Log und versucht es nicht alle 5 s, sondern nach 60 s, dann 2, 4, 8 und höchstens alle 15 Minuten. Andere Fehler (Broker nicht erreichbar) werden weiter alle 5 s wiederholt.
* **Ausschalten bei laufendem OTA ist nicht möglich** (Konsole: abgelehnt, RS485: Fehler `0x05`). Erst das Update abbrechen.
* `wifi.*` und `mqtt.*` werden bei jedem Einschalten aus dem **aktuellen RAM-Stand** gelesen, auch ungespeichert. Änderungen im laufenden Betrieb gelten ab
  dem nächsten Aus/Ein, nicht erst nach einem Neustart.
* **Dauerhaft oder nur zum Testen:** `cfg set wifi.enable on` gilt nur im RAM, erst `cfg save` macht es dauerhaft. RS485 `#:CW>#`/`#:CW<#` setzen
  **und speichern** sofort, aber nur `wifi.enable`; andere ungespeicherte Änderungen bleiben ungespeichert.
* Beim Start läuft WLAN, wenn der **gespeicherte** Wert `on` ist und eine SSID gesetzt ist (sonst Log-Warnung, WLAN bleibt aus).
* `wifi.ssid2`/`wifi.pass2` = Rückfallnetz (nach 5 Fehlversuchen abwechselnd). Eine nur gesetzte `ssid2` aktiviert nichts.
* **Erstinbetriebnahme:** `cfg set wifi.ssid …`, `cfg set wifi.pass …`, `cfg set mqtt.uri mqtt://host:1883`, `cfg set wifi.enable on` (testen), wenn alles
  passt `cfg save`. Kein Neustart nötig.

### Uhr ohne WLAN

Ohne WLAN geht das Stellen der Uhr nur per RS485 (`#:Ct>HHMMSS#`, siehe [RS485.md](RS485.md)). MQTT (`clock/set_time/set`) braucht WLAN und einen Broker,
aber kein Internet und kein NTP (z. B. ein lokales WLAN mit Broker). Mit `clock.from_cp on` übernimmt die ESP-Uhr die Zeit des CP Plus (bevorzugter Weg ohne
WLAN und ohne NTP).

### Verhalten bei Updates und Rollback

* Die NVS-Partition liegt außerhalb der OTA-Slots; ein Update ändert sie nicht. Verloren geht die Konfiguration nur bei `factory-reset` oder einem
  Komplett-Erase des Flashs.
* **Schema additiv:** Neue Schlüssel bekommen Standardwerte; unbekannte Schlüssel einer anderen Firmware werden ignoriert. Schlüsselnamen sind höchstens
  15 Zeichen lang (NVS-Grenze, vom Test geprüft).
* Beim Laden wird jeder Wert geprüft; ein ungültiger fällt einzeln auf seinen Standard zurück und wird im Log gemeldet. Der Start bricht nie wegen der
  Konfiguration ab. Wurde die Konfiguration von einer neueren Firmware geschrieben, steht eine Warnung im Log.

### Start-Schutz (Safe Mode)

Ein Boot-Zähler schützt vor einer Konfiguration, die den Adapter dauerhaft abstürzen lässt:

* Gezählt werden **aufeinanderfolgende Neustarts durch einen Absturz** (Panic, Watchdog, Brownout). Geplante Neustarts (`reboot`, RS485 `#:CR>#`, OTA, `role set`
  mit `reboot`, `factory-reset`), Einschalten und die EN-Taste zählen **nicht** und setzen den Zähler auf 0.
* Nach `LBA_BOOT_FAIL_LIMIT` (Standard **3**, 0 = aus) Abstürzen in Folge startet der nächste Start im **Safe Mode**: Die gespeicherte `cfg`-Konfiguration **und** die
  gespeicherte Rolle werden ignoriert, es gelten die Standardwerte (Rolle laut Kconfig, WLAN aus). **Gelöscht wird nichts.** Das Log meldet `SAFE MODE …`, `status` zeigt eine
  Zeile `SAFE MODE: …`.
* Der Safe Mode gilt **nur für diesen Start**. Stürzt auch er ab, zählt es von vorn. Hält ein Start `LBA_BOOT_STABLE_S` Sekunden (Standard 30) durch, gilt er als gelungen und der Zähler wird auf 0 gesetzt.
  Im Normalbetrieb schreibt der Zähler nie in den Flash (nur bei einem Absturz und danach beim Zurücksetzen).
* **Reparieren:** Im Safe Mode zeigt `cfg load` die gespeicherten Werte (lädt sie in den RAM, wirksam erst nach dem nächsten Neustart, ungültige Werte werden gemeldet).
  Den falschen Wert mit `cfg set` korrigieren, `cfg save` (schreibt nur die geänderten Schlüssel), `reboot`. Oder `factory-reset confirm` für alles. `role set` speichert die
  Rolle auch im Safe Mode. Ohne Safe Mode antwortet `cfg load` nur mit dem Hinweis, dass es nur im Safe Mode geht.
* RS485 `#:CW>#` funktioniert im Safe Mode nur, wenn eine SSID gesetzt ist (nach `cfg load` und `cfg save` der Fall); sonst `0x04 0x1B`.
* Zähler: NVS-Namespace `lba_boot`, Schlüssel `cnt`; getrennt von `lba_cfg`/`lba_role`. Der Zähler überlebt OTA.

## Status und Stack-Anzeige

`status` zeigt neben Rolle und Heap den **kleinsten freien Stack seit dem Start** jedes eigenen Tasks (Byte, „mind. N von M frei“). Der Wert ist ein Tiefstwert (High-Water-Mark): Er wird nie größer, bis der Task neu startet. Aussagekräftig ist er erst, nachdem die kritischen Abläufe einmal gelaufen sind (z. B. `cfg save`, WLAN ein/aus, OTA). Unter 512 Byte frei erscheint `<-- KNAPP` (eigene Schwelle, kein Herstellerwert). Zwischendurch meldet das Log den Stack **nur im kritischen Bereich**: Eine Warnung `Console-Stack KNAPP: nur noch N von M Byte frei` (ebenso für den Network-Worker) erscheint, sobald ein Task unter 512 Byte fällt und danach, wenn er weitere 64 Byte verliert. Im normalen Bereich gibt es keine Stack-Meldungen mehr, die Übersicht in `status` genügt.

Angezeigt werden: `lba_main` (Hauptschleife), `console`, `rs485`, `lba_netw` (Netzwerk-Worker: WLAN/MQTT ein/aus), `ota_pull` (nur während eines Updates; danach der Wert des letzten Laufs, davor „noch nicht gelaufen“) und die LIN-Tasks der aktiven Rolle (Slave-Device `inetbox`: `uart_event_task`, `lin_event_task`; Observer ohne `inetbox`, auch neben einem Alde-Beobachter: `lin_obs_rx`; Beobachter-Eingang am Pin (Master-Rolle, `alde.tap_pin`): `lin_edge_rx`; Master: `lin_master`). Tasks der ESP-IDF selbst (WLAN, MQTT, Timer) gehören nicht dazu.

**Log-Zeile:** `Log: an` heißt, die Ausgabe ist eingeschaltet. `Log: AUS | Level none` heißt, `log off` (oder `log level none`) ist aktiv, dann kommen keine Meldungen mehr, und die Zeile nennt den Befehl zum Einschalten (`log on`). „Level“ ist der aktuelle Laufzeit-Level, „maximal möglich“ der höchste in das Image einkompilierte (`CONFIG_LOG_MAXIMUM_LEVEL`, menuconfig: Component config → Log → Maximum log verbosity): darüber lässt sich der Level nicht stellen, solche Meldungen sind aus dem Image entfernt. „Beim Start“ ist der Level, auf den jeder Neustart zurückfällt (`LBA_LOG_DEFAULT_LEVEL`); **ein mit `log level` oder `log off` gesetzter Wert gilt nur bis zum nächsten Neustart**, deshalb wirkt das Log nach einem Neustart oder OTA oft ruhiger als davor. Die Zeile erscheint nur bei einem allgemeinen Level; ein einzeln gesetztes Tag (`log level debug lin`) ist nicht darin enthalten.

Die IDF-Version stammt aus den Versionsmakros der IDF. Steht im Image zusätzlich eine abweichende Beschreibung (z. B. nur ein Commit-Hash, wenn das IDF-Verzeichnis keine Git-Tags hat), folgt sie dahinter: `IDF 5.5.6, 3ea97e75`.

**Netzzeile:** Ist der Adapter mit einem WLAN verbunden, steht an der Stelle von „WLAN“ der Name des Netzes, mit dem die Verbindung besteht (`wifi.ssid` oder das Rückfallnetz `wifi.ssid2`), z. B. `Netz: HeimNetz verbunden (…)`. So ist erkennbar, über welches der beiden Netze der Adapter läuft. Ist das WLAN aus oder nicht verbunden, steht weiterhin `WLAN aus` bzw. `WLAN an, nicht verbunden`. Steuerzeichen im Netznamen werden durch `?` ersetzt.

**Autorzeile:** Unter der Versionszeile (`Firmware:`) steht immer die Zeile `Author: Rajiva Stevenson, Support: https://github.com/rajiva35/lin-bus-adapter`. Sie ist in allen Sprachen gleich und eine Urheber- und Herkunftsangabe, die nicht entfernt werden darf (siehe Abschnitt Lizenz in der [README](../README.md#lizenz)).

Beispiel (Aufbau; die Werte sind erfundene Beispielzahlen):

```
Rolle gewählt=slave aktiv=slave | Laufzeit 812s | freier Heap 142288 Byte
Heap: Minimum seit Start 120000 Byte, größter freier Block 90000 Byte
Firmware: Adapter 0.1.0 | Image 0.1.5 (IDF 5.5.6) | Slot ota_0 (bestätigt)
Author: Rajiva Stevenson, Support: https://github.com/rajiva35/lin-bus-adapter
Letzter Neustart: Einschalten (Power-on)
Log: an | Level info | maximal möglich verbose | beim Start info
Netz: HeimNetz verbunden (192.168.1.7, -61 dBm) | MQTT verbunden | OTA bereit
Stack je Task (kleinster freier Rest seit Start des Tasks):
  lba_main         mind.  5200 von  8192 Byte frei (Spitze 37 % belegt)
  console          mind.  4144 von  8192 Byte frei (Spitze 49 % belegt)
  ...
```
