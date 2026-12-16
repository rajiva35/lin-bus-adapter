# LIN-Bus-Adapter: Hardware, Schnittstellen und Rollen

[🇩🇪 Deutsch](LIN_BUS_ADAPTER.md) | [🇬🇧 English](LIN_BUS_ADAPTER.en.md)

> ⚠️ **Privates Hobbyprojekt: Nachbau, Einbau und Nutzung erfolgen vollständig auf eigene Gefahr und eigene Verantwortung.** Der LIN-Bus-Adapter ist keine
> Sicherheitseinrichtung. Bitte unbedingt den [Haftungsausschluss](#haftungsausschluss) am Ende dieser Seite lesen.

Dieses Dokument beschreibt den Aufbau des Hardware-Adapters, der einen ESP32 über den LIN-Bus mit LIN-Bus-fähigen Geräten verbindet und die Steuerung per MQTT oder
RS485 im Wohnmobil ermöglicht. Der LIN-Bus-Adapter ist Teil der DIY smart Camper Steuerung (<https://camper.biber-mania.eu/?control>), und das RS485-Interface wird
z. B. von dieser Selbstbausteuerung genutzt. Falls du dir den Aufbau nicht selbst zutraust, nimm gerne Kontakt mit mir auf, z.B. über die [Telegram Supportgruppe](<https://telegram.me/SmartCamperControl>), da findet sich eine Lösung.

Die Seite beschreibt außerdem die Schnittstellen und die beiden Rollen am LIN-Bus. Die Einzelthemen stehen in eigenen Dokumenten:

| Thema | Dokument |
|---|---|
| LIN-Master (Frames, Zeiten, Prüfsumme, Break) | [LIN_MASTER.md](LIN_MASTER.md) |
| RS485-Schnittstelle (Befehlsprotokoll) | [RS485.md](RS485.md) |
| USB-Debugger und Laufzeit-Konfiguration (`cfg`) | [USB_DEBUGGER.md](USB_DEBUGGER.md) |
| Einstellungen nur über `menuconfig` | [CONFIG.md](CONFIG.md) |
| MQTT-Schnittstelle (alle Devices, Home Assistant) | [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md) |
| OTA-Update | [OTA.md](OTA.md) |

<br/>

<p style="text-align: left;">
  <img src="images/LIN-Bus-Adapter-PCB.png" style="width: 400; height: auto;" alt="LIN-Bus-Adapter PCB" />
</p>

## 1. Hardware-Aufbau

### Benötigte Teile

| Nr. | Komponente | Modell / Hinweis |
|---|---|---|
| 1 | Platine (inkl. U3, IC1) | [Eco PCB](https://shop.biber-mania.eu/de/25/lin-bus-adapter-modul-eco-platine?sRef=GitHub) oder [Pro PCB inkl. U3 und IC1](https://shop.biber-mania.eu/de/26/lin-bus-adapter-modul-pro-platine?sRef=GitHub) |
| 2 | ESP32 Mini | WROOM-32 (4MB), <https://link.amazon/B0egIELUL> \* |
| 3 | Kleinteile laut Bestückungsplan | z. B. [Reichelt-Warenkorb](https://www.reichelt.de/my/2403999) (bei Pro PCB ohne IC1) |
| 4 | Kabel | Litze ≥ 0,5 mm², verschiedene Farben empfohlen |
| 5 | Sicherung | 1 A Flachsicherung inkl. Halter, <https://link.amazon/B02iKM3Lj> \* |
| 6 | Optional: RS485-Modul | <https://link.amazon/B02buIWNw> \* |
| 7 | Optional: Anschlusskabel | RJ12-Stecker 6-polig (Truma-Port), <https://link.amazon/B05qvsGRq> \* |

\* Hinter den mit \* gekennzeichneten Links stecken sogenannte Affiliate-Links. Wenn du ein Produkt über den Link kaufst, erhält der Autor eine kleine Provision.
Für dich bleibt der Preis gleich, und du kannst das Projekt so unterstützen.

### Bestückungsplan

![Bestückungsplan LIN-Bus-Adapter](images/LIN-Bus-Adapter.png)

| Bauteil | Bezeichnung |
|---|---|
| U1 | ESP32 Mini |
| U2 | RS485-Modul |
| U3 | TJA1021 |
| IC1 | LM 340 MP-5.0 |
| T1 | BC547C |
| T2 | ZVP 2106 A |
| C1, C2, C4 | Z5U-2,5 100N |
| C3 | Z5U-5 470N |
| C5 | NPO-2,5 220P |
| D1 | P6KE 24CA |
| D2 | 1N 4148 |
| D3 | 1N 4007 |
| D4 | 1N 5817 |
| R1, R2 | METALL 100 |
| R3, R5, R6, R8 | METALL 10,0K |
| R4 | METALL 4,70K |
| R7 | METALL 1,00K |
| R9 (optional) | METALL 120 |
| LIN, Power, RS485 | CTB0509-6 |
| Stiftleiste ESP | 2 × MPE 087-2-020 |
| Stiftleiste RS485 | MPE 087-1-005 |
| Stiftleiste RS485 | MPE 087-1-004 |
| Buchsenleiste RS485 | BKL 10120947 |
| Buchsenleiste RS485 | BKL 10120946 |
| Gehäuse | GEH KS 28 |

### Anschlüsse für den Anwender

Der Anwender hat nur **6 Anschlüsse** an der Box (drei Schraubklemmen mit je 2 Polen). Alle Pins des ESP32 sind auf der Platine **fest verdrahtet und dürfen nicht
geändert werden**. Die Pin-Beschreibung in Abschnitt 3 ist nur intern gedacht und für den Fall, dass der ESP32 auf einem anderen Hardwareboard betrieben wird.

| Klemme | Pol | Signal |
|---|---|---|
| RS485 | 1 | B− |
| RS485 | 2 | A+ |
| POWER | 1 | +12 V (direkt vom Bordnetz) |
| POWER | 2 | GND |
| LIN | 1 | GND |
| LIN | 2 | LIN |

Auf der Platine gibt es außerdem (siehe Bestückungsplan):

- **Stiftleisten „RS485“:** eine 4-polige (VCC, TXD, RXD, GND, Pin 1 bis 4) und eine gegenüberliegende 3-polige. Hier wird das optionale RS485-Modul (U2) aufgesteckt.
- **2 × 10-polige Stiftleisten:** Hier wird der ESP32 (U1) aufgesteckt.
- **PAD1 bis PAD3:** Sie liefern die internen Spannungen (PAD1 = +5 V, PAD2 = GND, PAD3 = 3,3 V). Sie werden aktuell nicht verwendet.


---

### Prinzip Hardware & Verdrahtung (Master Modus)

```
 Dometic Kühlschrank ── LIN ── LIN-Bus-Adapter
```
Der LIN-Bus-Adapter hängt als **einziger** Master am LIN-Bus, kein weiterer Master im Bus erlaubt.

### Prinzip Hardware & Verdrahtung (Slave Modus)

```
 Truma Heizung ── LIN ── CP Plus (Master)
                   │
                   └── LIN-Bus-Adapter
```
Der LIN-Bus-Adapter hängt **parallel** am LIN-Bus, so wie eine echte iNet Box. Er ersetzt nichts und schaltet nichts um. Es gibt keinen Umschalter und keine Unterbrechung der Verbindung CP Plus ↔ Heizung.
Das Beispiel zeigt die iNet-Box-Emulation (`inetbox`). Ein Alde-Beobachter hängt ebenso parallel an einem Bus, liest aber nur mit (Anschlüsse unten, [CIBUS_ALDE.md](CIBUS_ALDE.md), Abschnitt 7).


### LIN-Bus-Adapter → RJ12 (Truma-Port)

<img src="./images/PIN.png" width="300" alt="RJ12 Pin-Belegung">

| Kabel | Von | Zu |
|---|---|---|
| Orange | LBA => LIN | RJ12 **Pin 3** |
| Blau | LBA => GND | RJ12 **Pin 5** |


### LIN Bus adapter → RJ12 (Alde Gelber Anschluss - in die Buchse schauend )
```
┌─────────────────┐
│ 6  5  4  3  2  1│
└─────────────────┘
        │
        └───── Pin 4: LIN bus signal (10.5V idle) ← LBA => LIN
                             Stromversorgung GND  ← LBA => GND
```


### LIN Bus adapter → RJ12 (Alde Roter Anschluss - in die Buchse schauend)
```
┌─────────────────┐
│ 6  5  4  3  2  1│
└─────────────────┘
     │  │     │
     │  │     └── Pin 2: LBA => GND
     │  └──────── Pin 4: LIN bus signal ← LBA => LIN (oder alde.tap_pin mit zweitem TJA1021 - nur RX)
     └─────────── Pin 5: 12V Versorgung (LBA => +12V)
```


### LIN Bus adapter → Tap-Pin Anschluss ohne zweiten TJA1021

<img src="./images/Tap-Pin.png" alt="Tap Pin Alternative">

| Bauteil | Wert |
|---|---|
| R11 | 10 kΩ |
| R10 | 22 kΩ |
| D5 | Z-Diode 3,3V |

---

## Sicherheitshinweise

> ⚠️ **Plus (+) und Minus (−) niemals vertauschen** — das beschädigt den LIN-Bus-Adapter sofort und dauerhaft.

> ⚠️ **Der LIN-Bus-Adapter benötigt 12V direkt vom Bordnetz** — keine 5V von der Camper Steuerung

> ✅ **Erst alle Verbindungen herstellen, dann Strom einschalten.**

> ✅ **1A-Sicherung** in der 12V Plus-Leitung empfohlen, möglichst nahe an der Batterie.

---

## Vor dem ersten Einschalten

- [ ] Plus und Minus überall korrekt gepolt?
- [ ] Kein Kabel eingeklemmt oder beschädigt?
- [ ] LIN RJ12-Stecker fest eingesteckt?
- [ ] Sicherung eingesetzt?

---

## 2. Hardware-Überblick

* **ESP32-WROOM-32** (klassischer ESP32, `esp32dev`). Mit PSRAM-Modulen (WROVER) funktioniert die Standardbelegung **nicht**, weil GPIO 16/17
  dort für das PSRAM belegt sind.
* **LIN-Transceiver TJA1021** auf einem eigenen Modul. Die Schaltung ist auf diese Firmware abgestimmt: LIN (UART2), Rollenumschaltung
  (Slave/Master), RS485-Schnittstelle (UART1) und USB-Debugger (UART0) sind auf dem Modul vereinigt. Der LIN-Transceiver braucht **12 V direkt
  vom Bordnetz**.
* **CS/SLP-Pin:** Der CS-Pin des ESP (`LBA_LIN_CS_PIN`, Standard GPIO 4) steuert den Pin **SLP_N** (Pin 2) des TJA1021. Aktiv (High) ist der
  Transceiver wach, sonst schläft er. Der Pin gilt in **beiden Rollen**: Im Master wird er vor der Bus-Prüfung aktiviert, danach wartet die
  Firmware `LBA_LIN_CS_WAKE_MS` (Standard 10 ms) auf den Transceiver. Die Aufwachzeit des Chips ist im Datenblatt nachzuschlagen (der Standardwert ist
  eine vorsichtige Annahme). Wird der Master abgelehnt (Bus nicht frei), geht der Pin wieder auf inaktiv, und der Slave setzt ihn selbst.

## 3. Schnittstellen und Pins

| Schnittstelle | UART | Standard-GPIO | Kconfig | Parameter |
|---|---|---|---|---|
| USB (Konsole, Debugger, Logs) | UART0 | USB-Seriell des Boards | – | `CONFIG_ESP_CONSOLE_UART_BAUDRATE` |
| LIN (Slave oder Master) | UART2 | TX 17, RX 16 | `LBA_LIN_TX_PIN` / `LBA_LIN_RX_PIN` | Slave: je Device fest, z. B. 9600 Baud, 8N2 ([SLAVE_DEVICES.md](SLAVE_DEVICES.md)); Master: siehe [LIN_MASTER.md](LIN_MASTER.md) |
| RS485 | UART1 | TX 25, RX 26 | `LBA_RS485_TX_PIN` / `_RX_PIN` | 9600 Baud, 8N1, Halbduplex, kein DE/RE-Pin |
| Rollenumschaltung | – | 27 | `LBA_ROLE_PIN` | High = Master, hochohmig = Slave |
| CS/SLP des LIN-Treibers | – | 4 (`-1` = aus) | `LBA_LIN_CS_PIN` (`_INVERTED`, `LBA_LIN_CS_WAKE_MS`) | beide Rollen |
| Fault des LIN-Treibers (optional) | – | 2 (`-1` = aus), invertiert | `LBA_LIN_FAULT_PIN` (`_INVERTED`) | beide Rollen (Ausgang, LED) |

**Fault-Pin (LED):** Standard ist **GPIO 2** (dort hängt auf vielen ESP32-Boards die On-Board-LED), **invertiert**. Der Pin ist in **beiden Rollen ein Ausgang** und zeigt **jeden Busfehler** an, **LIN oder BT**: Invertiert ist High = Fehler (die LED leuchtet nur, solange ein Fehler gemeldet wird), ohne `_INVERTED` ist Low = Fehler (an GPIO 2 würde die LED dann im
Ruhezustand leuchten). Mit `LBA_LIN_FAULT_PIN = -1` ist die Anzeige aus. Die Firmware **liest** den Pin nicht; ein Fehlersignal einer Hardware kann an diesem Pin nicht
angeschlossen werden.

Jeder Busteilnehmer hat sein **eigenes Fehler-Flag**, der Adapter einen **globalen Wert** als ODER aller Flags. Der globale Wert geht erst aus, wenn kein Teilnehmer mehr einen Fehler meldet:

| Wert | MQTT | Bedeutung |
|---|---|---|
| global LIN | `<base>/lin/bus_fault` | mindestens ein **LIN**-Teilnehmer meldet einen Fehler (ohne BT); wie `lin status` |
| global BT | `<base>/bt/bus_fault` | mindestens ein BT-Device meldet einen Fehler ([BT_DEVICES.md](BT_DEVICES.md)); nur vorhanden, solange ein BT-Device läuft |
| **LED/Fault-Pin**, RS485 `#:CL#` | – | **LIN oder BT**; die Quelle sagt `#:CL1#` ([RS485.md](RS485.md)) |
| Master-Gerät | `<base>/master/<id>/lin/bus_fault` | nur dieses Gerät (z. B. `dom_rc10`), Diagnose-Entität in Home Assistant |
| Slave-Device `inetbox` | `<base>/slave/truma/lin/bus_fault` | nur dieses Device, Diagnose-Entität in Home Assistant |
| Alde-Beobachter | `<base>/slave/<id>/lin/bus_fault` | nur dieses Device, Diagnose-Entität in Home Assistant |
| BT-Device | `<base>/bt/<id>/bus_fault` | nur dieses Device, Diagnose-Entität in Home Assistant ([BT_DEVICES.md](BT_DEVICES.md)) |

* **Master-Geräte:** Ein Fehler wird gesetzt, wenn eine Sequenz des Geräts mit `TIMEOUT`, `CHECKSUM`, `ECHO_ERROR` oder `UART_ERROR` endet, und von der **nächsten vollständig erfolgreichen
  Sequenz desselben Geräts** wieder gelöscht. Ein anderes Gerät löscht ihn nicht. Ein ungültiger Auftrag (`INVALID`, der Bus wurde nicht berührt) ändert nichts. Ein nicht
  angeschlossener oder ausgeschalteter Kühlschrank (`TIMEOUT`) hält seinen Fehler und damit die LED dauerhaft an.
* **Alde-Beobachter (beide Rollen):** Der Fehler wird gesetzt, wenn **30 s lang kein gültiger Frame** kam, gerechnet ab dem Start, solange noch keiner kam; ein gültiger Frame löscht ihn. Dieselbe Frist wie „offline“ in `<base>/slave/<id>/availability`. Eine abgeschaltete Heizung oder ein nicht angeschlossener Abgriff hält den Fehler und damit die LED also dauerhaft an.
* **Slave-Rolle, Device `inetbox`:** Der Fehler wird gesetzt, wenn (1) sich die Truma **nicht meldet** (nach dem Start bis zur ersten CP-Plus-Anfrage, danach 90 s ohne Anfrage, dieselbe Bedingung wie
  `lin/cp_plus_connected` = `OFF`; das entspricht dem Timeout eines Master-Geräts) oder (2) der **LIN-Stack einen Setup-Fehler** hat (UART-Treiber oder LIN-Tasks). Er geht aus, sobald die Truma
  wieder anfragt. Eine abgestellte oder stromlose Truma hält den Fehler und damit die LED also dauerhaft an. Prüfsummen-, Frame- und Overflow-Fehler im Betrieb erkennt die Firmware im Slave
  **nicht**: Die UART-Ereignisse gehen an den Kern, der sie verwirft (ohne Änderung am Kern nicht abgreifbar), die Parität ist aus und der Frame-Fehler-Interrupt des Treibers nicht aktiv.

**Strapping-Pins (0, 2, 5, 12, 15):** Sie legen beim Einschalten das Startverhalten fest. GPIO 2 muss laut ESP32-Datenblatt zum Einspielen per USB (Download-Modus) Low oder offen sein;
ein Fehlersignal, das den Pin beim Einschalten auf High hält, kann das Flashen verhindern. Für CS und weitere Pins nach Möglichkeit keine Strapping-Pins verwenden.

**Pin-Debugger:** Alle freien Pins lassen sich zur Laufzeit ändern (nichts wird gespeichert): USB `pin` ([USB_DEBUGGER.md](USB_DEBUGGER.md)), RS485 `#:CP…#` ([RS485.md](RS485.md)).
Geschützt sind RX/TX von UART0 bis UART2 und der Rollen-Pin; CS und Fault lassen sich ändern.

## 4. Rollen

Der Adapter läuft **entweder** als **Slave** (ein Slave-Device nachbilden oder mitlesen, z. B. die Truma-iNet-Box-Emulation) **oder** als **Master**. Die Rolle gilt ab dem Start, ein Wechsel erfordert
einen Neustart.

| Thema | Verhalten |
|---|---|
| Wahl | NVS (Namespace `lba_role`, Schlüssel `role`), sonst Kconfig `LBA_DEFAULT_ROLE_MASTER` (Standard: Slave) |
| Ändern | USB-Konsole: `role set master` bzw. `role set slave`, dann `reboot` |
| IO27 (`LBA_ROLE_PIN`) | Ausgang des ESP. High = Master, hochohmig = Slave (externer Pulldown). Beim Start sofort hochohmig; High erst nach bestandener Bus-Prüfung |
| Bus-Prüfung | Vor dem Master-Start lauscht der Adapter `LBA_MASTER_PROBE_MS` (Standard 2 s) bei hochohmigem IO27. Hört er Verkehr, läuft bereits ein Master (z. B. der CP Plus) oder es gibt Störungen: Master wird **abgelehnt**, der Adapter läuft als Slave (`info/role` ≠ `info/role_requested`). `LBA_MASTER_FORCE` erzwingt den Master trotzdem |
| Rollenunabhängig | WLAN, MQTT, OTA, USB-Konsole, RS485, CS-Pin, HA-Discovery des Adapter-Geräts |
| Nur Slave | der Observer (mit oder ohne Slave-Gerät); mit eingeschaltetem `dev.inetbox` zusätzlich die Truma-Bridge und ihre Topics (`heater/…`, `timer/…`, `clock/…`), die HA-Discovery der Truma und die Uhr-Funktionen (`Ct`); mit eingeschaltetem `dev.alde_3020` oder `dev.alde_3030p` stattdessen der Alde-Beobachter und seine Topics (`<base>/slave/<id>/…`) |
| Nur Master | `lin …`-Befehle; bei einem Alde-Master-Device mit `alde.tap_pin` zusätzlich der Beobachter-Eingang und seine Topics (`<base>/slave/<id>/…`); MQTT: `status`, `info/…`, die HA-Discovery des Adapter-Geräts und die Topics der eingeschalteten Master-Devices (`<base>/master/<id>/…`) |

### Slave

In der Slave-Rolle ist höchstens ein **Slave-Device** aktiv (Schalter `dev.<id>`, Liste und Leitung je Device: [SLAVE_DEVICES.md](SLAVE_DEVICES.md)). Die LIN-Leitung (Baudrate, Stoppbits, Prüfsumme) gibt das Device vor:

* **`inetbox`** (Truma-iNet-Box-Emulation, Slave-Stack mit Antworten): 9600 Baud 8N2. Die Prüfsumme ist `enhanced-np` (Standard: Master-Frames mit der PID ohne Paritätsbits, Slave-Frames enhanced) oder `classic` (Kconfig
  `LBA_TRUMA_LIN_CHECKSUM_V1`). LIN-Kern und Truma-Anwendungsschicht stammen aus [havanti/esphome-truma](https://github.com/havanti/esphome-truma) und sind
  **unverändert** (siehe [PORTIERUNG.md](PORTIERUNG.md)).
* **`alde_3020`, `alde_3030p`** (Alde-Beobachter, reiner Empfänger, sendet nichts): 9600 Baud, enhanced, 3020 mit 8N2, 3030 Plus mit 8N1 ([CIBUS_ALDE.md](CIBUS_ALDE.md), Abschnitt 7).
* **`dbg_slave`** (Debug-Slave, antwortet auf eingestellte Frame-IDs mit festen Daten): die Leitung kommt aus `slave.baud`, `slave.stop` und `slave.checksum` ([SLAVE_DEVICES.md](SLAVE_DEVICES.md), Abschnitt 7).

**Observer / Sniffer** (`slave.observer on`, Neustart): Der Observer hört nur mit und sendet nichts. Er liest den Bus unabhängig vom Slave-Stack eines Devices:

* **Neben einem aktiven Slave-Gerät** (z. B. `dev.inetbox` an) liest er die Bytes mit, die das Gerät empfängt, mit den Einstellungen des Geräts. Das Gerät
  arbeitet unverändert weiter, auch die Uhr-Funktionen (`Ct`, `clock.from_cp`) bleiben verfügbar.
* **Ohne aktives Slave-Gerät** (Standard) besitzt der Observer den UART und benutzt `slave.baud`, `slave.stop` und `slave.checksum`, z. B. 19200 8N1, um den
  Verkehr eines **anderen LIN-Masters** mitzulesen (so kann ein Adapter im Master-Betrieb von einem zweiten Adapter im Slave-Betrieb überwacht werden).
  Der Bustreiber ist dabei an, gesendet wird nichts.

Die Frames erscheinen **als INFO im Log** mit dem Tag `lin_observer` (ein kleinerer Laufzeit-Log-Level unterdrückt sie bewusst, siehe `log level` in
[USB_DEBUGGER.md](USB_DEBUGGER.md)). Eine Zeile je Frame: `PID 0C      22.05.00.01.00.00.80.80` (ID und Datenbytes), mit ` - MASTER` oder ` - SLAVE` nur
bei der Prüfsumme `enhanced-np` (Truma-Profil), `INVALID` bei falscher Prüfsumme, `order no answer` für einen Kopf ohne Antwort und `partial data received` für einen
unvollständigen Frame. Weil der Observer nur Bytes sieht, erkennt er den Frame-Anfang an der Folge `00 55 <PID mit gültiger Parität>` und einer Lücke davor;
steht diese Folge zufällig in den Nutzdaten, können in seltenen Fällen ein bis zwei falsche Zeilen entstehen, danach stimmt die Ausgabe wieder. Ist der interne
Puffer voll, meldet der Observer, wie viele Bytes er nicht aufzeichnen konnte; das Slave-Gerät verliert dabei nie Bytes.

### Master

Siehe [LIN_MASTER.md](LIN_MASTER.md). Der Master hat nichts mit den Slave-Devices zu tun: Er steuert Geräte am CI-Bus (siehe [MASTER_DEVICES.md](MASTER_DEVICES.md), Beispiel [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md)). Im Master-Betrieb liefert der Adapter über MQTT `<base>/status` (`online`, Last-Will
`offline`) und `<base>/info/…` (`role`, `role_requested`, `ip`, `wifi_rssi`, `uptime`) sowie die Home-Assistant-Discovery des Adapter-Geräts, damit der Adapter auch ohne Master-Device in HA erscheint. Die Topics und Befehle eines eingeschalteten Master-Devices liegen unter `<base>/master/<id>/…` ([MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md)); die OTA-Befehle ([OTA.md](OTA.md)) und ihre Status-Topics kommen nur mit `ota.mqtt` dazu.

## 5. Kconfig (Hardware und Rolle)

| Menü | Optionen |
|---|---|
| LIN-Bus-Adapter (lba) → LIN-Bus | `LBA_LIN_UART_NUM`, `LBA_LIN_TX_PIN`, `LBA_LIN_RX_PIN`, `LBA_LIN_CS_PIN`, `LBA_LIN_CS_PIN_INVERTED`, `LBA_LIN_CS_WAKE_MS`, `LBA_LIN_FAULT_PIN`, `LBA_LIN_FAULT_PIN_INVERTED` |
| … → Rolle | `LBA_ROLE_PIN` (27), `LBA_DEFAULT_ROLE_MASTER`, `LBA_MASTER_PROBE_MS` (2000), `LBA_MASTER_FORCE` |
| … → USB-Konsole | `LBA_ENABLE_CONSOLE`, `LBA_CONSOLE_ECHO` |
| … → RS485 | `LBA_ENABLE_RS485`, `LBA_RS485_UART_NUM`/`_TX_PIN`/`_RX_PIN`/`_BAUD`/`_CMD_TIMEOUT_MS` |

Alle Optionen im Überblick: [CONFIG.md](CONFIG.md).

## Haftungsausschluss

**Nutzung auf eigene Gefahr.** Nicht alles ist bis ins Detail getestet.

Der LIN-Bus-Adapter in diesem GitHub-Repository ist ein privates Hobbyprojekt, unentgeltlich und ohne Geschäftstätigkeit. Er überwacht und schaltet echte Technik im
Fahrzeug (Heizung, Gas- und Wassertank, Wasserpumpe, Dachhaube und Dachlüfter, Batterien). Fehler in Software, Einstellungen, Hardware oder Einbau können Geräte, das
Fahrzeug oder andere Sachen beschädigen und Menschen gefährden.

- Nachbau, Einbau und Nutzung erfolgen vollständig auf eigene Gefahr und eigene Verantwortung.
- Der LIN-Bus-Adapter ist keine Sicherheitseinrichtung. Er ersetzt weder die Steuerungen und Schutzfunktionen der Hersteller noch Gas-, CO- oder Rauchmelder, das
  Frostwächter-Ventil oder regelmäßige Kontrollen. Angezeigte Werte und Warnungen können falsch sein, zu spät kommen oder ausbleiben. Verlass dich nicht darauf.
- Arbeiten an Gasanlage, 230 V und Fahrzeugelektrik nur durch Fachkundige, unter Beachtung der geltenden Vorschriften und der Anleitungen der Hersteller. Der Anschluss
  an fremde Geräte kann deren Garantie, Gewährleistung oder Zulassung gefährden.
- Soweit gesetzlich zulässig, haftet der Autor nicht für Schäden jeder Art, die aus der Nutzung des LIN-Bus-Adapters, seiner Dokumentation oder damit gebauter Geräte
  entstehen oder daraus, dass sie nicht genutzt werden können (siehe auch Abschnitte 15 und 16 der GNU GPL v3). Unberührt bleibt nur die Haftung, die gesetzlich nicht
  ausgeschlossen werden kann, insbesondere bei Vorsatz und grober Fahrlässigkeit, bei Verletzung von Leben, Körper oder Gesundheit und nach zwingendem
  Produkthaftungsrecht, soweit es anwendbar ist.
