# Slave-Devices

Slave-Devices sind Geräte, die der Adapter am LIN-Bus **nachbildet**, während ein anderer Teilnehmer der Master ist. Das erste und bisher einzige ist die
**iNet-Box-Emulation** (Kennung `inetbox`): Der Adapter meldet sich am CP Plus von Truma als iNet Box. Das Gegenstück für Geräte, die der Adapter selbst als Master ansteuert, steht in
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

Die Kennungen sind über **Master- und Slave-Devices zusammen** eindeutig, weil `dev.<id>` ein gemeinsamer Namensraum ist. Eine Kennung hat 1..11 Zeichen aus
`a-z 0-9 _` und beginnt mit einem Buchstaben (der Schlüssel darf höchstens 15 Zeichen haben, `dev.` sind 4).

## 2. Ohne aktives Slave-Device ist der Adapter passiv

Läuft der Adapter in der Rolle **Slave**, ist aber kein Slave-Device eingeschaltet, tut er am LIN-Bus nichts: kein LIN-Stack, IO27 bleibt hochohmig und der
Bustreiber (`LBA_LIN_CS_PIN`) schläft. WLAN, MQTT, RS485, USB-Konsole und OTA laufen weiter wie im Master-Betrieb ohne Geräte. Einen eigenen Hinweis
dafür gibt es weder im Log noch in `status`.

**Wichtig nach einem Update:** Bisher startete ein Adapter in der Rolle Slave immer die iNet-Box-Emulation. Jetzt muss sie einmal eingeschaltet werden
(`cfg set dev.inetbox on`, `cfg save`, `reboot`). Bis dahin ist der Adapter passiv, und die Werte der iNet Box in Home Assistant bleiben stehen. Das gilt auch im
**Safe Mode** (dort gelten die Standardwerte, also alle Geräte aus).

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
| `an, nicht gestartet (Slave-Gerät <id> ist aktiv)` | im NVS sind mehrere eingeschaltet, ein anderes ist zuerst in der Tabelle |

Der Befehl funktioniert in beiden Rollen, es sind Firmware-Angaben. Die angezeigte Leitung ist die, die das Gerät tatsächlich benutzt. Für `inetbox` ist die
Prüfsumme `enhanced-np` (Kconfig-Standard `LBA_TRUMA_LIN_CHECKSUM_V2`: Master-Frames mit der PID ohne Paritätsbits, Slave-Frames enhanced) oder `classic` (`_V1`).

## 4. Home Assistant und MQTT

Die Entities der iNet-Box-Emulation und ihre Topics unter `<base>/slave/truma/…` (der Themenname bleibt `truma`) gibt es nur, solange `dev.inetbox` an ist und der Adapter als Slave läuft. Schaltet man das Gerät
aus, entfernt der Adapter ihre Entities **nicht** automatisch aus Home Assistant (die Heizungs- und Klimaanlagen-Entities entstehen erst zur Laufzeit, aus dem,
was der CP Plus meldet). Sie lassen sich in Home Assistant von Hand löschen.

## 5. Observer

Der Observer (`slave.observer on`, Neustart) liest einen LIN-Bus nur mit und gibt jeden Frame als INFO im Log aus (Format: [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md)).

* **Mit aktivem Slave-Gerät** läuft er daneben und benutzt die Leitung des Geräts. Er verändert dessen Betrieb und MQTT nicht.
* **Ohne aktives Slave-Gerät** besitzt er den UART und benutzt `slave.baud`, `slave.stop` und `slave.checksum` (`classic`, `enhanced` oder `enhanced-np`).
  Der Bustreiber ist an, gesendet wird nichts. Das ist der Weg, um einen fremden Bus mitzuschneiden ([USB_DEBUGGER.md](USB_DEBUGGER.md), „Observer / Sniffer
  einrichten“).
