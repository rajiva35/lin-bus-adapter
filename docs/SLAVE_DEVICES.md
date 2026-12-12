# Slave-Devices

[🇩🇪 Deutsch](SLAVE_DEVICES.md) | [🇬🇧 English](SLAVE_DEVICES.en.md)

Slave-Devices sind Geräte, die der Adapter am LIN-Bus **nachbildet** oder **mitliest**, während ein anderer Teilnehmer der Master ist. Es gibt drei Arten: die
**iNet-Box-Emulation** (Kennung `inetbox`): Der Adapter meldet sich am CP Plus von Truma als iNet Box. Und die **Alde-Beobachter** (Kennungen `alde_3020` und `alde_3030p`): Der Adapter liest den internen 9600-Baud-Bus
einer Alde-Heizung nur mit und sendet nichts ([CIBUS_ALDE.md](CIBUS_ALDE.md), Abschnitt 7). Dazu kommt der **Debug-Slave** (Kennung `dbg_slave`): ein Prüfstand für die Entwicklung eines Masters, der auf eingestellte Frame-IDs mit festen
Daten antwortet (Abschnitt 7). Das Gegenstück für Geräte, die der Adapter selbst als Master ansteuert, steht in
[MASTER_DEVICES.md](MASTER_DEVICES.md). Wie man ein neues Slave-Device baut: [SLAVE_HOWTO.md](SLAVE_HOWTO.md).

Die Slave-Devices der Firmware im Überblick (`slave list` zeigt dieselbe Tabelle live):

| Kennung (`dev.<id>`) | Name | Art ([Abschnitt 6](#6-art-eines-slave-devices)) | LIN-Leitung | Topic-Bereich | Befehle, Busfehler |
|---|---|---|---|---|---|
| `inetbox` | Truma iNet Box (CP Plus) | `TX_STACK` | 9600 8N2, Prüfsumme `enhanced-np` (oder `classic`) | `<base>/slave/truma/…` | Befehle und Busfehler ([MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md), Abschnitte 1 bis 9) |
| `alde_3020` | Alde Compact 3020 | `RX_ONLY` | 9600 8N2, enhanced | `<base>/slave/alde_3020/…` | nur Lesen, mit Busfehler (Abschnitt 11) |
| `alde_3030p` | Alde Compact 3030 Plus | `RX_ONLY` | 9600 8N1, enhanced | `<base>/slave/alde_3030p/…` | nur Lesen, mit Busfehler (Abschnitt 11) |
| `dbg_slave` | Debug-Slave (feste Antworten) | `RESPONDER` | aus `slave.baud`, `slave.stop`, `slave.checksum` | keiner (keine MQTT-Entitäten) | keine (Abschnitt 7) |

Der Topic-Bereich ist die Kennung des Devices, **mit einer Ausnahme**: Die iNet-Box-Emulation (`inetbox`) liegt unter `slave/truma/…` (der Themenname bleibt `truma`, damit bestehende Home-Assistant-Entities und Automationen unverändert weiterlaufen).

## 1. Ein Schalter je Gerät, höchstens ein Gerät aktiv

Jedes Slave-Device hat **einen** veränderbaren Wert: den Schalter `dev.<id>` (ein/aus), also den Schlüssel selbst (Beispiel: `dev.inetbox`). Er liegt im NVS
(`cfg save`), überlebt ein OTA und gilt **nach einem Neustart**. Der Standard ist **aus**, für jedes Slave-Device.

```
cfg set dev.inetbox on
cfg save
reboot
```

Es ist **immer höchstens ein** Slave-Device aktiv, weil ein Slave den UART und den Bustreiber allein benutzt. Schaltet man ein Gerät ein, schaltet der
Adapter ein bisher eingeschaltetes im RAM aus und sagt es in der Ausgabe von `cfg set`. Stehen im NVS trotzdem mehrere Geräte auf `on`, startet beim
Booten das Gerät, das in der Tabelle `main/slave_devices.cpp` zuerst steht; die anderen starten nicht (Warnung im Log, Zustand in `slave list`). Im NVS wird
nichts gelöscht.

Die Kennungen sind **je Tabelle** (Master, Slave) eindeutig. Dieselbe Kennung darf in beiden Tabellen stehen, wenn es **dasselbe Gerät** ist (gleicher Anzeigename):
`dev.<id>` ist ein gemeinsamer Namensraum, der Schalter gilt dann in beiden Rollen (`cfg list` zeigt „(Master- und Slave-Gerät)“) und die Rolle des Adapters
entscheidet, was er bedeutet. Eine Kennung hat 1..11 Zeichen aus `a-z 0-9 _` und beginnt mit einem Buchstaben (der Schlüssel darf höchstens 15 Zeichen haben,
`dev.` sind 4).

Die Ausschließlichkeit (höchstens ein Slave-Device) gilt nur, wenn die gewählte Rolle **Slave** ist. In der Master-Rolle schaltet das Einschalten eines Slave-Schalters
kein anderes Gerät aus, damit ein Master-Gerät mit gemeinsamer Kennung dabei nicht ausgeschaltet wird. Der Schreibwächter der Master-Devices (gleiche Leitung, gemeinsame
Frame-IDs, siehe [MASTER_DEVICES.md](MASTER_DEVICES.md)) gilt für einen gemeinsamen Schlüssel in beiden Rollen.

## 2. Ohne aktives Slave-Device ist der Adapter passiv

Läuft der Adapter in der Rolle **Slave**, ist aber kein Slave-Device eingeschaltet, tut er am LIN-Bus nichts: kein LIN-Stack, IO27 bleibt hochohmig und der
Bustreiber (`LBA_LIN_CS_PIN`) schläft. WLAN, MQTT, RS485, USB-Konsole und OTA laufen weiter wie im Master-Betrieb ohne Geräte. Einen eigenen Hinweis
dafür gibt es weder im Log noch in `status`.

Die iNet-Box-Emulation läuft erst, wenn sie eingeschaltet ist (`cfg set dev.inetbox on`, `cfg save`, `reboot`). Im **Safe Mode** gelten die Standardwerte, also alle Geräte aus.

Die LIN-Leitung (Baudrate, Stoppbits, Prüfsumme) gibt das Slave-Gerät selbst vor und lässt sich nicht einstellen. **Ausnahme:** Der Debug-Slave (Abschnitt 7) hat kein festes Profil und benutzt `slave.baud`, `slave.stop` und `slave.checksum`. Diese Schlüssel gelten sonst nur für den Observer ohne aktives Slave-Gerät (Abschnitt 5); bei aktivem Slave-Device bleiben sie gespeichert, wirken aber nicht, und `cfg set` weist darauf hin (wie `master.*` bei aktivem Master-Device). `clock.from_cp` wirkt nur, solange `dev.inetbox` eingeschaltet ist und der
Adapter beim Start als Slave läuft.

## 3. Konsolenbefehl `slave`

```
slave                  alle Slave-Devices der Firmware
slave list             wie oben
slave list <id>        ein Gerät mit der Einstellung (Schlüssel dev.<id>)
slave resp ...         feste Antworten des Debug-Slaves (Abschnitt 7)
```

Je Gerät zeigt der Befehl Kennung, Name, Version, die feste LIN-Leitung (Baudrate, Stoppbits, Prüfsumme) und den **Zustand**:

| Zustand | Bedeutung |
|---|---|
| `aus` | Schalter aus, Gerät läuft nicht |
| `aktiv` | läuft seit dem Start und bleibt nach einem Neustart an |
| `aktiv, nach Neustart aus` | läuft noch, ist aber ausgeschaltet (`cfg set dev.<id> off`) |
| `an, nach Neustart aktiv` | eingeschaltet, startet beim nächsten Neustart |
| `an, nicht gestartet (Adapter läuft nicht als Slave)` | Rolle Master gewählt oder der Adapter läuft als Master |
| `aktiv als Beobachter an GPIO34 (Master-Rolle)` | Alde-Gerät in der Master-Rolle mit gesetztem `alde.tap_pin`: der Beobachter-Eingang läuft ([CIBUS_ALDE.md](CIBUS_ALDE.md), Abschnitt 9) |
| `an, nicht gestartet (Slave-Gerät <id> ist aktiv)` | im NVS sind mehrere eingeschaltet, ein anderes ist zuerst in der Tabelle |

Der Befehl funktioniert in beiden Rollen, es sind Firmware-Angaben. Die angezeigte Leitung ist die, die das Gerät tatsächlich benutzt. Für `inetbox` ist die
Prüfsumme `enhanced-np` (Kconfig-Standard `LBA_TRUMA_LIN_CHECKSUM_V2`: Master-Frames mit der PID ohne Paritätsbits, Slave-Frames enhanced) oder `classic` (`_V1`).

## 4. Home Assistant und MQTT

Jedes Slave-Device veröffentlicht unter `<base>/slave/<Topic-Bereich>/…` (Tabelle oben) und erscheint in Home Assistant als eigenes Gerät, verbunden mit dem Adapter. Es gibt nur die Topics und Entities des Devices, das gerade aktiv ist.
Schaltet man ein Device aus, entfernt der Adapter seine Entities **nicht** automatisch aus Home Assistant. Sie lassen sich dort von Hand löschen.

* **`inetbox`:** Topics unter `<base>/slave/truma/…` ([MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md), Abschnitte 1 bis 9). Die Heizungs- und Klimaanlagen-Entities entstehen erst zur Laufzeit, aus dem, was der CP Plus meldet.
  Dieses Device nimmt Befehle an und hat einen eigenen Busfehler (`lin/bus_fault`).
* **`dbg_slave`:** keine Topics und keine Entities.
* **`alde_3020`, `alde_3030p`:** Topics unter `<base>/slave/<id>/…` ([MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md), Abschnitt 11). Die Werte-Entities erscheinen erst, wenn der erste Wert empfangen wurde, die Diagnose-Entität „LIN bus fault“ von Anfang an. Es gibt keine Befehle. Der Busfehler (`lin/bus_fault`) geht an, wenn 30 s lang kein gültiger Frame kam (ab dem Start gerechnet).

## 5. Observer

Der Observer (`slave.observer on`, Neustart) liest einen LIN-Bus nur mit und gibt jeden Frame als INFO im Log aus (Format: [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md)).

* **Mit aktivem Slave-Gerät** läuft er daneben und benutzt die Leitung des Geräts. Er verändert dessen Betrieb und MQTT nicht.
* **Ohne aktives Slave-Gerät** besitzt er den UART und benutzt `slave.baud`, `slave.stop` und `slave.checksum` (`classic`, `enhanced` oder `enhanced-np`).
  Der Bustreiber ist an, gesendet wird nichts. Das ist der Weg, um einen fremden Bus mitzuschneiden ([USB_DEBUGGER.md](USB_DEBUGGER.md), „Observer / Sniffer
  einrichten“).

Der Parser des Observers hat zwei voneinander unabhängige Abnehmer. Das **Log** zeigt jeden Frame, auch ungültige und unvollständige. Ein **Dekoder** (Frame-Sink,
`LinObserver::set_frame_sink`) bekommt nur gültige Frames, deren Parität und Prüfsumme stimmen, samt Zeitstempel. Dem Parser ist gleichgültig, woher die Bytes kommen: Er
bekommt sie mit Zeitstempel über `LinObserver::tap` (Abgriff am UART eines Slave-Stacks, eigener Lese-Task oder jede andere Quelle, die das Break als Byte `0x00`
liefert). Ein Dekoder funktioniert deshalb mit jeder dieser Quellen gleich.

## 6. Art eines Slave-Devices

Der Descriptor legt die Art fest (`SlaveKind`):

* **`TX_STACK`** (Standard): ein vollständiger Slave-Stack, der UART und Bustreiber besitzt und auf dem Bus antwortet.
* **`RX_ONLY`**: ein reiner Empfänger. UART und Bustreiber werden nur zum Lesen betrieben, gesendet wird nichts und IO27 bleibt hochohmig. Die Leitung gibt der
  Descriptor vor (`slave.baud`, `slave.stop` und `slave.checksum` gelten nicht). Der Observer (Ring und Parser) läuft immer, das Log nur mit `slave.observer on`; ein Dekoder
  hängt sich über den Frame-Sink an. Die Alde-Beobachter sind von dieser Art; ihre Leitung ist je Modell fest (9600 Baud, enhanced, 3020 HE mit 8N2, 3030 Plus mit 8N1).
* **`RESPONDER`**: der Debug-Slave. Er liest wie `RX_ONLY` (Observer, Ring, Parser, Log mit `slave.observer on`) und antwortet zusätzlich auf eingestellte Frame-IDs. Er hat **kein festes Profil**: `slave.baud`, `slave.stop` und `slave.checksum` gelten (Abschnitt 7).

**RS485 (`CS`):** Slave-Geräte lassen sich wie Master-Geräte über RS485 abfragen ([RS485.md](RS485.md), Abschnitt `CS`). Der Descriptor trägt dafür eine **feste Adresse** `rs485_id` (1..14 ohne 13, je Tabelle eindeutig, 0 = keine, ändert sich nie): `inetbox` = 1, `alde_3020` = 2, `alde_3030p` = 3, `dbg_slave` ohne Adresse. Anders als beim Master gibt es keinen Hook: Die Instanz eines Slave-Geräts entsteht in `main.cpp` und wird dort unter dieser Adresse angemeldet. `inetbox` lässt sich über RS485 auch **steuern** (Heizung, Warmwasser, Energiemix, Klimaanlage, `main/truma_rs485.*`), die Alde-Beobachter sind nur lesbar. `CS` gilt, sobald das Gerät läuft, auch für den Alde-Beobachter in der Master-Rolle (`alde.tap_pin`).

## 7. Debug-Slave (`dbg_slave`)

Der Debug-Slave erleichtert die Entwicklung eines Masters: Er antwortet auf den Header einer eingestellten Frame-ID mit festen Daten, ohne dass ein echtes Gerät am Bus hängen muss. Aufbau: **zwei Adapter** an einem LIN-Bus, der eine als Master (in
Entwicklung), der andere als Slave mit `dbg_slave`. Das prüft auch die Hardware des Busses (Bustreiber, Leitung, Echo).

```
cfg set dev.dbg_slave on        (schaltet inetbox bzw. einen Alde-Beobachter aus; Rolle slave)
cfg save
reboot
slave resp set 0x21 11 22 33    am Slave-Adapter: auf Frame 0x21 mit 11 22 33 antworten
lin rx 0x21 3                   am Master-Adapter: liefert 11 22 33
```

* **Leitung:** aus `slave.baud` (Standard 9600), `slave.stop` (Standard 2) und `slave.checksum` (`classic`, `enhanced`, `enhanced-np`). Sie muss zum Master passen (`master.*` bzw. `lin baud`/`lin cs`). Es gibt keine weiteren Einstellungen. Die Antwort-Prüfsumme ist bei `enhanced` und
  `enhanced-np` die der geschützten PID, bei `classic` ohne PID.
* **Voraussetzung:** Rolle `slave` und kein anderes Slave-Device aktiv (höchstens eines läuft; `dbg_slave` steht in der Tabelle zuletzt). Der Observer läuft mit; mit `slave.observer on` zeigt das Log jeden Frame samt der eigenen Antwort.
* **Befehle (nur wenn er läuft, Tabelle nur im RAM, nach einem Neustart leer):**

```
slave resp set <id 0..63> <byte> [<byte> ...]   Antwort setzen (1 bis 8 Bytes hex, mit oder ohne 0x; die ID dezimal oder 0x..); überschreibt eine vorhandene
slave resp del <id>                              eine Antwort entfernen
slave resp clear                                 alle entfernen
slave resp list                                  alle Antworten und die Zähler (auch: slave resp)
```

`slave resp list` zeigt am Ende die Zähler: gesendete Antworten, Header anderer IDs, Header mit falscher Parität, das **Echo** (`ok` / `fehlt` / `abweichend`) und die **längste Zeit von der PID bis zum Sendebeginn**. Diese Zeit zählt ab dem Moment, in dem der Task die PID liest; eine Verzögerung im UART-Treiber davor enthält sie nicht.

**Ablauf und Grenzen**

* Der Lese-Task erkennt Break (als Byte `0x00`), Sync `0x55` und eine PID mit gültiger Parität. Steht die ID in der Tabelle, sendet er Daten und Prüfsumme sofort. Header anderer IDs bleiben unbeantwortet (sie gehören einem anderen Slave).
* LIN ist eine Einzeldraht-Leitung: Die eigene Antwort kommt als **Echo** zurück und wird mit dem Gesendeten verglichen. Weicht es ab (Kollision), zählt `abweichend`. Bleibt es aus oder kommt es zu spät (Lücke über 3 Bytezeiten), zählt `fehlt`: Entweder liefert der Bustreiber kein Echo auf RX, oder der UART-Treiber liefert die Bytes verspätet aus (RX-Timeout, siehe unten).
* Die Tabelle gilt nur für Frames, die der Slave sendet (der Master liest). Sendet der Master auf derselben ID selbst Daten, kollidiert die Antwort mit ihnen.
* Weil nur Bytes ankommen (kein Break-Ereignis), kann die Folge `00 55 <gültige PID einer Tabellen-ID>` auch in den Nutzdaten eines fremden Frames stehen und würde beantwortet. Am Prüfstand ist das unwahrscheinlich.
* **Zeitverhalten:** Die Antwort muss kurz nach der PID beginnen. Bei 9600 Baud und 8 Datenbytes bleiben nach Header und Antwort rechnerisch etwa 5 ms bis zur maximalen Frame-Zeit. Der Task läuft mit hoher Priorität (24), und der UART-Treiber liefert jedes Byte sofort aus (FIFO-Schwelle 1, RX-Timeout 1 Zeichen; mit den IDF-Standardwerten käme die PID rund 10 Zeichen zu spät). Den tatsächlichen Wert zeigt die längste Zeit in `slave resp list`. Sie ist
  nur am Gerät zu messen.
* **Hardware:** Der Slave-Adapter läuft in der Slave-Rolle (IO27 hochohmig, keine Master-Beschaltung), die Master-Beschaltung des Busses liefert der Master-Adapter (IO27 High, siehe [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md)). Der Bustreiber des Slave-Adapters bleibt wach, damit er mitlesen und senden kann.
