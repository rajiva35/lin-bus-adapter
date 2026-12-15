# Einstellungen über `menuconfig`

[🇩🇪 Deutsch](CONFIG.md) | [🇬🇧 English](CONFIG.en.md)

Diese Seite beschreibt alles, was sich **nur** beim Bauen einstellen lässt (`idf.py menuconfig` → *LIN-Bus-Adapter (lba)*). Alles, was zur Laufzeit per
USB-Konsole (`cfg set …`) geändert werden kann, steht in [USB_DEBUGGER.md](USB_DEBUGGER.md). Für diese Einstellungen legt `menuconfig` nur den
**Standardwert** fest.

```bash
. $IDF_PATH/export.sh
rm -f sdkconfig            # nach Änderungen an sdkconfig.defaults/partitions.csv nötig (siehe OTA.md)
idf.py set-target esp32
idf.py menuconfig
idf.py build
```

Flashen mit `esptool.py`, nicht mit `idf.py flash`: [ENTWICKLUNG.md](ENTWICKLUNG.md), Abschnitt „Flashen beim Entwickeln“.

Werte lassen sich auch vorab in `sdkconfig.defaults` bzw. einer `sdkconfig.defaults.local` ablegen. Zugangsdaten (WLAN, MQTT) stehen **nicht** in `menuconfig`.

## Nur beim Bauen einstellbar

| Option | Standard | Bedeutung |
|---|---|---|
| `LBA_LIN_UART_NUM`, `_TX_PIN`, `_RX_PIN` | UART2, 17, 16 | LIN-UART und Pins ([LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md)) |
| `LBA_LIN_CS_PIN`, `_INVERTED` | 4, nein | CS-/SLP-Pin des LIN-Treibers (`-1` = nicht verbunden). Gilt in **beiden Rollen** |
| `LBA_LIN_CS_WAKE_MS` | 10 | Wartezeit nach Aktivieren des CS-Pins im Master, bevor die Bus-Prüfung startet |
| `LBA_LIN_FAULT_PIN`, `_INVERTED` | 2, ja | Fault-Pin (`-1` = aus): **Ausgang** in beiden Rollen, zeigt den Busfehler an (LED, LIN oder BT). Invertiert: High = Fehler (die LED an GPIO 2 leuchtet nur bei Fehler); nicht invertiert: Low = Fehler. Siehe [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md). |
| `LBA_BOOT_FAIL_LIMIT` | 3 | Start-Schutz: Abstürze in Folge, nach denen der nächste Start die gespeicherte Konfiguration und Rolle ignoriert (Safe Mode, `0` = aus). Siehe [USB_DEBUGGER.md](USB_DEBUGGER.md) |
| `LBA_BOOT_STABLE_S` | 30 | Sekunden, nach denen ein Start als gelungen gilt und der Fehlstart-Zähler zurückgesetzt wird |
| `LBA_ROLE_PIN` | 27 | GPIO zur Rollenumschaltung |
| `LBA_DEFAULT_ROLE_MASTER` | nein | Standardrolle, wenn im NVS keine Rolle gespeichert ist |
| `LBA_MASTER_PROBE_MS` | 2000 | Bus-Prüfung vor dem Master-Start |
| `LBA_MASTER_FORCE` | nein | Master auch bei Verkehr auf dem Bus erzwingen (gefährlich) |
| `LBA_BT_ENABLE` | ja | Bluetooth (NimBLE-Stack) und BT-Devices gehören zum Build ([BT_DEVICES.md](BT_DEVICES.md)); ohne sparen Flash, IRAM und RAM (auch `CONFIG_BT_ENABLED` in `sdkconfig.defaults` entfernen) |
| `LBA_BT_MAX_CONN` | 3 | gleichzeitige Verbindungen der BT-Devices (1..9, begrenzt durch `CONFIG_BT_NIMBLE_MAX_CONNECTIONS`); passive Geräte brauchen keine |
| `LBA_ENABLE_CONSOLE`, `LBA_CONSOLE_ECHO` | ja, ja | USB-Konsole einbauen / Echo |
| `LBA_ENABLE_RS485`, `LBA_RS485_UART_NUM`/`_TX_PIN`/`_RX_PIN`/`_BAUD`/`_CMD_TIMEOUT_MS` | ja, UART1, 25, 26, 9600, 1000 | RS485 ([RS485.md](RS485.md)) |
| `LBA_LOG_DEFAULT_LEVEL` | 3 (INFO) | Laufzeit-Log-Level beim Start in der Skala von ESP-IDF (0 NONE, 1 ERROR, 2 WARN, 3 INFO, 4 DEBUG, 5 VERBOSE). Zur Laufzeit änderbar mit `log level` ([USB_DEBUGGER.md](USB_DEBUGGER.md)) |
| `LBA_LIN_CORE_LOG_LEVEL` | 5 (DEBUG) | Welche Meldungen der LIN-Kern **einkompiliert** (Übersetzungszeit, ESPHome-Skala 3 INFO … 7 VERY_VERBOSE). Gedruckt wird, was der Laufzeit-Level zulässt. 6/7 sind sehr gesprächig, nur zum Messen; 7 enthält zusätzlich die Heizungs-Statusframes. Der Observer (Sniffer) ist davon unabhängig und gibt Frames immer als INFO aus |
| `LBA_WIFI_TX_POWER_DBM`, `LBA_HOSTNAME` | 17, `lin-bus-adapter` | WLAN-Sendeleistung, Hostname |
| `LBA_MQTT_CLIENT_ID` | `lin-bus-adapter` | Bei mehreren Adaptern im selben Netz **eindeutig** wählen, am einfachsten ohne Neubau mit `cfg set id.suffix <name>` (siehe [USB_DEBUGGER.md](USB_DEBUGGER.md)) |
| `LBA_MQTT_BASE_TOPIC` | `lin_bus_adapter` | Wurzel aller Topics; Werte der Slave-Devices unter `<base>/slave/<Bereich>/…` (iNet-Box-Emulation: `slave/truma/…`, Alde-Beobachter: `slave/<id>/…`), Master-Geräte unter `<base>/master/<id>/…`, Adapter-Werte unter `<base>/status` und `<base>/info/…` |
| `LBA_HA_DISCOVERY`, `_PREFIX` | an, `homeassistant` | Home-Assistant-Discovery |
| `LBA_NODE_ID`, `LBA_DEVICE_NAME` | `lin_bus_adapter`, `LIN-Bus-Adapter` | Gerätekennung und `unique_id`-Präfix in HA (die Truma erscheint als Gerät `<node_id>_truma`, alle anderen Devices als `<node_id>_<id>`), Anzeigename. Bei mehreren Adaptern eindeutig wählen oder mit `id.suffix` erweitern |
| `LBA_NTP_SERVER` | `pool.ntp.org` | SNTP-Server |
| `LBA_TIMEZONE` | `CET-1CEST,M3.5.0,M10.5.0/3` | Standardwert für `tz` (Laufzeit: `cfg set tz …`). Die CP-Plus-Uhr wird mit **lokaler** Zeit gestellt |
| `LBA_TRUMA_LIN_CHECKSUM_V1/_V2` | V2 (`enhanced-np`) | Standardwert für `slave.checksum` (Observer ohne Slave-Gerät und Debug-Slave `dbg_slave`) und Prüfsumme des Slave-Devices `inetbox` (V1 = `classic`, V2 = `enhanced-np`) |
| `LBA_TRUMA_LIN_OBSERVER_MODE` | nein | Standardwert für `slave.observer` |
| `LBA_LANGUAGE` (Auswahl EN/DE), `LBA_LANGUAGE_CODE` (folgt der Auswahl) | EN (Vorgabe beim lokalen Build ohne Overlay; Releases je Sprache) | Sprache der Laufzeittexte (Konsole, Log), zur Compilezeit. Der Sprachcode steht im Namen des OTA-Assets (siehe [OTA.md](OTA.md), „Sprachen und Asset-Namen“) |
| `LBA_OTA_URL`, `LBA_GITHUB_OTA_TOKEN`, `LBA_GITHUB_REPO`, `LBA_GITHUB_ASSET_PREFIX` | leer, leer, `rajiva35/lin-bus-adapter`, `lin_bus_adapter` (Asset: `<Präfix>-<Sprachcode>.bin`) | OTA-Quelle, **fest in der Firmware**. Token nie einchecken, nie in ein veröffentlichtes Image bauen (Details und Sicherheitshinweise: [OTA.md](OTA.md)). Zur Laufzeit hat `cfg set ota.token` Vorrang |
| `LBA_OTA_VALIDATE_AFTER_S`, `LBA_OTA_REQUIRE_PROJECT_NAME`, `LBA_OTA_HTTP_TIMEOUT_MS` | 30, ja, 10000 | OTA-Bestätigung, Projektnamen-Prüfung, HTTP-Timeout |

### LIN-Master (`components/lin_master`, eigene Kconfig)

| Option | Standard | Bedeutung |
|---|---|---|
| `LIN_MASTER_BAUD`, `LIN_MASTER_STOP_BITS` | 19200, 1 | Standardwerte für `master.baud`/`master.stop` |
| `LIN_MASTER_BREAK_BITS_X10` | 135 | Break-Länge in Zehntel-Bitzeiten (`master.brk_bits`) |
| `LIN_MASTER_DELIMITER_EXTRA_US` | 0 | Zusätzliche High-Zeit nach dem Break (`master.delim`) |
| `LIN_MASTER_RESPONSE_FACTOR_X10` | 14 | Faktor Antwort-/Frame-Timeout (`master.resp`) |
| `LIN_MASTER_FRAME_GAP_MS` | 0 | Mindestabstand zwischen Frames, 0 = automatisch (`master.gap_ms`) |
| `LIN_MASTER_TX_ECHO` | an | Echo-Prüfung (`master.echo`) |
| `LIN_MASTER_DEFAULT_CHECKSUM` | enhanced | Standard-Prüfsumme (`master.checksum`) |
| `LIN_MASTER_BREAK_TESTER` | an | Break-Testwerkzeug (`lin hdr`) einbauen |

Die LIN-Pins und die UART-Nummer des Masters sind dieselben wie beim Slave (`LBA_LIN_*`).
