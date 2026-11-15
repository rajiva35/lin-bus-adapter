# LIN-Bus-Adapter: Hardware, Schnittstellen und Rollen

[🇩🇪 Deutsch](LIN_BUS_ADAPTER.md) | [🇬🇧 English](LIN_BUS_ADAPTER.en.md)

> **Teststand:** Die Firmware ist auf dem Host mit simuliertem Bus getestet. **Nicht getestet:** Build mit echtem ESP-IDF und Betrieb an
> Hardware. Zeitwerte in diesem Projekt sind **Rechenwerte**, solange sie nicht am Oszilloskop gemessen wurden.

Diese Seite beschreibt die Hardware des Adapters, seine Schnittstellen und die beiden Rollen am LIN-Bus. Die Einzelthemen stehen in eigenen
Dokumenten:

| Thema | Dokument |
|---|---|
| LIN-Master (Frames, Zeiten, Prüfsumme, Break) | [LIN_MASTER.md](LIN_MASTER.md) |
| RS485-Schnittstelle (Befehlsprotokoll) | [RS485.md](RS485.md) |
| USB-Debugger und Laufzeit-Konfiguration (`cfg`) | [USB_DEBUGGER.md](USB_DEBUGGER.md) |
| Einstellungen nur über `menuconfig` | [CONFIG.md](CONFIG.md) |
| MQTT-Schnittstelle (Truma, Home Assistant) | [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md) |
| OTA-Update | [OTA.md](OTA.md) |

## 1. Hardware

* **ESP32-WROOM-32** (klassischer ESP32, `esp32dev`). Mit PSRAM-Modulen (WROVER) funktioniert die Standardbelegung **nicht**, weil GPIO 16/17
  dort für das PSRAM belegt sind.
* **LIN-Transceiver TJA1021** auf einem eigenen Modul. Die Schaltung ist auf diese Firmware abgestimmt: LIN (UART2), Rollenumschaltung
  (Slave/Master), RS485-Schnittstelle (UART1) und USB-Debugger (UART0) sind auf dem Modul vereinigt. Der LIN-Transceiver braucht **12 V direkt
  vom Bordnetz**.
* **CS/SLP-Pin:** Der CS-Pin des ESP (`LBA_LIN_CS_PIN`, Standard GPIO 4) steuert den Pin **SLP_N** (Pin 2) des TJA1021. Aktiv (High) ist der
  Transceiver wach, sonst schläft er. Der Pin gilt in **beiden Rollen**: Im Master wird er vor der Bus-Prüfung aktiviert, danach wartet die
  Firmware `LBA_LIN_CS_WAKE_MS` (Standard 10 ms) auf den Transceiver. Die Aufwachzeit des Chips ist im Datenblatt nachzuschlagen (der Standardwert ist
  eine vorsichtige Annahme). Wird der Master abgelehnt (Bus nicht frei), geht der Pin wieder auf inaktiv, und der Slave setzt ihn selbst.
* Stückliste, Schaltplan und Aufbauhinweise folgen in einer späteren Version dieser Seite.

## 2. Schnittstellen und Pins

| Schnittstelle | UART | Standard-GPIO | Kconfig | Parameter |
|---|---|---|---|---|
| USB (Konsole, Debugger, Logs) | UART0 | USB-Seriell des Boards | – | `CONFIG_ESP_CONSOLE_UART_BAUDRATE` |
| LIN (Slave oder Master) | UART2 | TX 17, RX 16 | `LBA_LIN_TX_PIN` / `LBA_LIN_RX_PIN` | Slave: 9600 Baud, 8N2 (Master: siehe [LIN_MASTER.md](LIN_MASTER.md)) |
| RS485 | UART1 | TX 25, RX 26 | `LBA_RS485_TX_PIN` / `_RX_PIN` | 9600 Baud, 8N1, Halbduplex, kein DE/RE-Pin |
| Rollenumschaltung | – | 27 | `LBA_ROLE_PIN` | High = Master, hochohmig = Slave |
| CS/SLP des LIN-Treibers | – | 4 (`-1` = aus) | `LBA_LIN_CS_PIN` (`_INVERTED`, `LBA_LIN_CS_WAKE_MS`) | beide Rollen |
| Fault des LIN-Treibers (optional) | – | aus (`-1`) | `LBA_LIN_FAULT_PIN` | nur Slave |

Für CS/Fault-Pins keine Strapping-Pins des ESP32 verwenden (0, 2, 5, 12, 15).

## 3. Rollen

Der Adapter läuft **entweder** als **Slave** (Truma-iNet-Box-Emulation) **oder** als **Master**. Die Rolle gilt ab dem Start, ein Wechsel erfordert
einen Neustart.

| Thema | Verhalten |
|---|---|
| Wahl | NVS (Namespace `lba_role`, Schlüssel `role`), sonst Kconfig `LBA_DEFAULT_ROLE_MASTER` (Standard: Slave) |
| Ändern | USB-Konsole: `role set master` bzw. `role set slave`, dann `reboot` |
| IO27 (`LBA_ROLE_PIN`) | Ausgang des ESP. High = Master, hochohmig = Slave (externer Pulldown). Beim Start sofort hochohmig; High erst nach bestandener Bus-Prüfung |
| Bus-Prüfung | Vor dem Master-Start lauscht der Adapter `LBA_MASTER_PROBE_MS` (Standard 2 s) bei hochohmigem IO27. Hört er Verkehr, läuft bereits ein Master (z. B. der CP Plus) oder es gibt Störungen: Master wird **abgelehnt**, der Adapter läuft als Slave (`info/role` ≠ `info/role_requested`). `LBA_MASTER_FORCE` erzwingt den Master trotzdem |
| Rollenunabhängig | WLAN, MQTT, OTA, USB-Konsole, RS485, CS-Pin |
| Nur Slave | Truma-Bridge und ihre Topics (`heater/…`, `timer/…`, `clock/…`), HA-Discovery, Uhr-Funktionen (`Ct`), Observer-/Sniffer-Betrieb |
| Nur Master | `lin …`-Befehle, MQTT nur `status` und `info/…` (Gerätetopics folgen mit den Geräten) |

### Slave

Truma-iNet-Box-Emulation, 9600 Baud 8N2, LIN-Prüfsumme wahlweise `enhanced` (Standard) oder `classic` (`slave.checksum`). LIN-Kern und
Truma-Anwendungsschicht sind unverändert aus dem Originalprojekt übernommen (siehe [PORTIERUNG.md](PORTIERUNG.md)).

**Observer-Modus / Sniffer** (`slave.observer on`, Neustart): Der Slave hört nur mit und sendet nichts. Mit `slave.baud` und `slave.stop` lässt sich die
Leitung anpassen, z. B. 19200 8N1, um den Verkehr eines **anderen LIN-Masters** mitzulesen (so kann ein Adapter im Master-Betrieb von einem zweiten
Adapter im Slave-Betrieb mit Observer überwacht werden). Mit Observer **aus** gilt immer der Truma-Standard (9600 8N2), gespeicherte Werte werden
ignoriert. Die mitgehörten Frames erscheinen **im Log**, aber nur, wenn der LIN-Kern mit Log-Level **VERBOSE** übersetzt ist
(`menuconfig`: `LBA_LIN_CORE_LOG_LEVEL` = 6). Diese Ausgaben werden zur Übersetzungszeit festgelegt und lassen sich zur Laufzeit nicht nachrüsten;
`log level verbose` wirkt nur bei entsprechender Übersetzung. Die Uhr-Funktionen (`Ct`, `clock.from_cp`) sind im Observer-Betrieb nicht verfügbar.

### Master

Siehe [LIN_MASTER.md](LIN_MASTER.md). Der Master hat nichts mit dem Truma-Slave-Code zu tun: Er steuert Geräte am CI-Bus (zuerst der
Dometic-Kühlschrank, siehe [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md)). Im Master-Betrieb gibt es über MQTT nur `<base>/status` (`online`, Last-Will
`offline`) und `<base>/info/…` (`role`, `role_requested`, `ip`, `wifi_rssi`, `uptime`). Befehle werden noch ignoriert.

## 4. Kconfig (Hardware und Rolle)

| Menü | Optionen |
|---|---|
| LIN-Bus-Adapter (lba) → LIN-Bus | `LBA_LIN_UART_NUM`, `LBA_LIN_TX_PIN`, `LBA_LIN_RX_PIN`, `LBA_LIN_CS_PIN`, `LBA_LIN_CS_PIN_INVERTED`, `LBA_LIN_CS_WAKE_MS`, `LBA_LIN_FAULT_PIN`, `LBA_LIN_FAULT_PIN_INVERTED` |
| … → Rolle | `LBA_ROLE_PIN` (27), `LBA_DEFAULT_ROLE_MASTER`, `LBA_MASTER_PROBE_MS` (2000), `LBA_MASTER_FORCE` |
| … → USB-Konsole | `LBA_ENABLE_CONSOLE`, `LBA_CONSOLE_ECHO` |
| … → RS485 | `LBA_ENABLE_RS485`, `LBA_RS485_UART_NUM`/`_TX_PIN`/`_RX_PIN`/`_BAUD`/`_CMD_TIMEOUT_MS` |

Alle Optionen im Überblick: [CONFIG.md](CONFIG.md).
