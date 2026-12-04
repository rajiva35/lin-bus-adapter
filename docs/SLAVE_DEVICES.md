# Slave-Devices

[🇩🇪 Deutsch](SLAVE_DEVICES.md) | [🇬🇧 English](SLAVE_DEVICES.en.md)

Slave-Devices sind Geräte, die der Adapter am LIN-Bus **nachbildet** oder **mitliest**, während ein anderer Teilnehmer der Master ist. Es gibt zwei Arten: die
**iNet-Box-Emulation** (Kennung `inetbox`): Der Adapter meldet sich am CP Plus von Truma als iNet Box. Und die **Alde-Beobachter** (Kennungen `alde_3020` und `alde_3030p`): Der Adapter liest den internen 9600-Baud-Bus
einer Alde-Heizung nur mit und sendet nichts ([CIBUS_ALDE.md](CIBUS_ALDE.md), Abschnitt 7). Das Gegenstück für Geräte, die der Adapter selbst als Master ansteuert, steht in
[MASTER_DEVICES.md](MASTER_DEVICES.md).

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

Die LIN-Leitung (Baudrate, Stoppbits, Prüfsumme) gibt das Slave-Gerät selbst vor und lässt sich nicht einstellen. Die Schlüssel `slave.baud`, `slave.stop` und
`slave.checksum` gelten nur für den Observer ohne aktives Slave-Gerät (Abschnitt 5); bei aktivem Slave-Device bleiben sie gespeichert, wirken aber nicht, und `cfg set` weist darauf hin (wie `master.*` bei aktivem Master-Device). `clock.from_cp` wirkt nur, solange `dev.inetbox` eingeschaltet ist und der
Adapter beim Start als Slave läuft.

## 3. Konsolenbefehl `slave`

```
slave                  alle Slave-Devices der Firmware
slave list             wie oben
slave list <id>        ein Gerät mit der Einstellung (Schlüssel dev.<id>)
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

Die Entities der iNet-Box-Emulation und ihre Topics unter `<base>/slave/truma/…` (der Themenname bleibt `truma`) gibt es nur, solange `dev.inetbox` an ist und der Adapter als Slave läuft. Schaltet man das Gerät
aus, entfernt der Adapter ihre Entities **nicht** automatisch aus Home Assistant (die Heizungs- und Klimaanlagen-Entities entstehen erst zur Laufzeit, aus dem,
was der CP Plus meldet). Sie lassen sich in Home Assistant von Hand löschen.

Die Alde-Beobachter veröffentlichen unter `<base>/slave/<id>/…` (`alde_3020`, `alde_3030p`, siehe [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md), Abschnitt 11). Auch deren Entities entfernt der Adapter nach dem Ausschalten nicht selbst.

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
