# lin_bus_adapter – LIN-Bus-Adapter für MQTT und RS485 (ESP32-WROOM, ESP-IDF)

Portierung des Projekts **esphome-truma** (Truma iNet-Box-Emulation über LIN-Bus) von **ESPHome auf
ESP32-S3** nach **reinem ESP-IDF auf ESP32-WROOM** mit **generischer MQTT-Schnittstelle** und
**Home-Assistant-Discovery**.

* LIN-Bus-Kern und Truma-Anwendungsschicht sind **unverändert** übernommen (28 Dateien, byteidentisch).
* ESPHome ist komplett entfernt; WLAN, SNTP und MQTT (`esp-mqtt`) laufen direkt auf ESP-IDF.
* Die vollständige Bedienung steht in **[MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md)**.
* OTA-Updates (zwei App-Slots, Rollback, Pull-Updater ohne festen Auslöser): **[OTA.md](OTA.md)**.
* Rollen (Slave/Master), LIN-Master, USB-Debugger, RS485: **[LIN_MASTER.md](LIN_MASTER.md)**.
* Stand der Arbeit und offene Punkte: **[HANDOVER.md](HANDOVER.md)**.
* Was sich gegenüber dem Original geändert hat, steht in **[PORTIERUNG.md](PORTIERUNG.md)**.

> **Teststand:** Der LIN-Kern und die MQTT-Bridge wurden auf dem Host gegen echte Truma-Statusframes und simulierte
> LIN-Bytefolgen getestet (siehe unten). Ein **Build mit echtem ESP-IDF und ein Test an Hardware/CP Plus haben noch
> nicht stattgefunden.** Bitte zuerst mit Beobachtermodus bzw. ohne laufende Heizung prüfen.

## Hardware

* **ESP32-WROOM-32** (klassischer ESP32, `esp32dev`). Mit PSRAM-Modulen (WROVER) funktioniert die Standardbelegung
  **nicht**, weil GPIO 16/17 dort für das PSRAM belegt sind.
* LIN-Transceiver (z. B. TJA1020-Modul / WomoLIN-Board) und Verkabelung wie im Original beschrieben
  (Ordner `hardware/` des ursprünglichen Projekts; der LIN-Transceiver braucht 12 V direkt vom Bordnetz).

| Signal | Standard-GPIO | Kconfig |
|---|---|---|
| Rollenumschaltung (High = Master) | 27 | `LBA_ROLE_PIN` |
| RS485 TX / RX (UART1) | 25 / 26 | `LBA_RS485_TX_PIN` / `_RX_PIN` |
| LIN TX (UART2) | 17 | `LBA_LIN_TX_PIN` |
| LIN RX (UART2) | 16 | `LBA_LIN_RX_PIN` |
| CS/SLP des Treibers (optional) | aus (`-1`) | `LBA_LIN_CS_PIN` |
| Fault des Treibers (optional) | aus (`-1`) | `LBA_LIN_FAULT_PIN` |

UART-Parameter wie im Original: 9600 Baud, 8N2, LIN-Prüfsumme `VERSION_2`. UART0 bleibt die Konsole (USB).
Für CS/Fault-Pins keine Strapping-Pins des ESP32 verwenden (0, 2, 5, 12, 15).

## Erstinstallation (USB-Flash)

Für die Erstinstallation auf einem neuen ESP32 benötigst du keine installierte ESP-IDF-Umgebung. Es genügt Python mit dem offiziellen `esptool`.

### 1. Vorbereitung
1. Lade die Datei **`firmware-usb-full.zip`** aus dem neuesten [Release](../../releases/latest) herunter und entpacke sie in einen Ordner.
2. Installiere das Flash-Tool von Espressif (falls noch nicht vorhanden):
   ```bash
   pip install esptool
   ```

### 2. Firmware auf den ESP32 flashen
Öffne ein Terminal in dem entpackten Ordner und führe den passenden Befehl für dein Betriebssystem aus (passe ggf. den COM-/USB-Port an):

**Unter Windows:**
```bash
esptool.py --chip esp32 -p COM3 -b 460800 --before default_reset --after hard_reset write_flash --flash_mode dio --flash_freq 40m --flash_size 4MB 0x1000 bootloader.bin 0x8000 partition-table.bin 0xf000 ota_data_initial.bin 0x20000 lin_bus_adapter.bin
```

**Unter Linux / macOS:**
```bash
esptool.py --chip esp32 -p /dev/ttyUSB0 -b 460800 --before default_reset --after hard_reset write_flash --flash_mode dio --flash_freq 40m --flash_size 4MB 0x1000 bootloader.bin 0x8000 partition-table.bin 0xf000 ota_data_initial.bin 0x20000 lin_bus_adapter.bin
```

## Aus den Sourcen Bauen und Flashen

Benötigt **ESP-IDF ≥ 5.2** (verwendet `esp_netif_sntp` und die Config-Struktur von `esp-mqtt` 5.x).

```bash
. $IDF_PATH/export.sh
rm -f sdkconfig            # nach Änderungen an sdkconfig.defaults/partitions.csv nötig (siehe OTA.md)
idf.py set-target esp32
idf.py menuconfig          # Menü "LIN-Bus-Adapter (lba)": Pins, Basis-Topic, Standardwerte (WLAN/MQTT-Zugang: siehe CONFIG.md)
idf.py build flash monitor
```

Alternativ die Werte vorab in `sdkconfig.defaults` bzw. einer `sdkconfig.defaults.local` ablegen.

### Wichtige Einstellungen (`menuconfig` → *LIN-Bus-Adapter (lba)*)

| Einstellung | Standard | Bedeutung |
|---|---|---|
| WLAN, MQTT-Broker, Zugangsdaten | – | **Nicht in menuconfig**, sondern zur Laufzeit per `cfg set …` (USB-Konsole), siehe `CONFIG.md`. WLAN ist standardmäßig aus (`wifi.enable`, zur Laufzeit schaltbar, auch per RS485 `#:CW>#`/`#:CW<#`) |
| OTA-Quelle | Token leer, URL leer | Fest in der Firmware, nicht zur Laufzeit änderbar. `LBA_GITHUB_OTA_TOKEN` leer = direkter https-Link (`LBA_OTA_URL`, leer = GitHub-„latest“-Link von `LBA_GITHUB_REPO`); gesetzt = GitHub-API für ein privates Repository (Details und **Sicherheitshinweise** in `OTA.md`). Zur Laufzeit hat `cfg set ota.token` Vorrang. Token nie einchecken, nie in ein veröffentlichtes Image bauen |
| Basis-Topic | `lin_bus_adapter` | Wurzel aller Topics; Truma-Werte unter `<Basis>/truma/…`, Adapter-Werte unter `<Basis>/status` und `<Basis>/info/…` |
| HA-Discovery / Prefix | an / `homeassistant` | |
| Node-ID | `lin_bus_adapter` | Gerätekennung des Adapters und `unique_id`-Präfix in HA (die Truma erscheint als Gerät `<Node-ID>_truma`). Bei mehreren Adaptern **eindeutig** wählen |
| Zeitzone | `CET-1CEST,M3.5.0,M10.5.0/3` | Standardwert, zur Laufzeit `cfg set tz …`. Die CP-Plus-Uhr wird mit **lokaler** Zeit gestellt |
| LIN-Observer-Modus | aus | Standardwert, zur Laufzeit `cfg set truma.observer on` |
| Log-Level des LIN-Kerns | 5 (DEBUG) | 6/7 sind sehr gesprächig, nur zum Messen |

Bei mehreren Adaptern im selben Netz außerdem **Client-ID** und **Basis-Topic** unterscheiden.

## Namen und Präfixe

| Bereich | Schema | Beispiel |
|---|---|---|
| Projekt, CMake, OTA-Projektname | `lin_bus_adapter` | `build/lin_bus_adapter.bin` |
| C++-Namespace (`main/`) | `lin_bus_adapter` | `lin_bus_adapter::TrumaBridge` |
| Kconfig und Makros | `LBA_` | `CONFIG_LBA_RS485_BAUD` |
| Truma-spezifische Kconfig | `LBA_TRUMA_` | `CONFIG_LBA_TRUMA_LIN_CHECKSUM_V2` |
| Log-Tags, Task-Namen, NVS-Namespaces | `lba_<modul>` | `lba_main`, `lba_wifi`, `lba_cfg` |
| Config-Schlüssel der Truma-Anwendung | `truma.*` | `truma.checksum`, `truma.observer` |
| MQTT-Basis, Hostname | `lin_bus_adapter`, `lin-bus-adapter` | `lin_bus_adapter/info/version` |

`lba` ist die Kurzform von `lin_bus_adapter`. Unverändert aus dem ESPHome-Projekt bleiben `namespace esphome::truma_inetbox`,
`TRUMA_INETBOX_VERSION`, `TRUMA_DEVICE` und alle `Truma*`-Klassen. Der Name `lin_bus_adapter` ist ein **Arbeitstitel** und bewusst vom späteren
Produktnamen getrennt. Markenrechtlich geprüft ist nichts.

**Versionen:** Adapter `LBA_ADAPTER_VERSION` in `main/lba_version.h` (MQTT: `<Basis>/info/version`), Truma-Anwendungsschicht
`TRUMA_INETBOX_VERSION` (MQTT: `<Basis>/truma/info/version`). Versionen weiterer Geräte kommen bei den jeweiligen Gerätekomponenten dazu.

## Projektaufbau

Projektname (CMake): `lin_bus_adapter`, das Build-Ergebnis ist `build/lin_bus_adapter.bin`.

```
main/                         Neu: WLAN, SNTP, esp-mqtt, MQTT-Bridge, Home-Assistant-Discovery
  main.cpp                    app_main: LIN zuerst, dann WLAN/MQTT, Main-Loop-Task (Core 1)
  truma_bridge.*              Zustände ↔ Topics, Befehle ↔ Truma-Actions (kein ESP-IDF nötig, host-testbar)
  truma_bridge_discovery.cpp  HA-Discovery (Adapter-Gerät und Truma-Gerät getrennt)
  lba_version.h               LBA_ADAPTER_VERSION (Version des Adapters)
  mqtt_esp.*, wifi.*          Anbindung an esp-mqtt / WLAN+SNTP (wiederholt start-/stoppbar)
  net_control.*               WLAN/MQTT zur Laufzeit ein/aus (wifi.enable), host-testbar
  rs485_commands.*            RS485-Befehle CW (WLAN) und CO (OTA)
  ota_update.*                OTA-Updater (nur Pull per HTTPS, Rollback-Bestätigung)
  role.*, console*.cpp,       Rollenwahl (NVS, IO27), USB-Konsole, Debug-Befehle, RS485-Parser und -Port,
  debug_commands.*, rs485*,   MQTT im Master-Betrieb
  master_mqtt.*
partitions.csv                4 MB: nvs, otadata, phy_init, ota_0, ota_1 (je 2 MB)
components/truma_inetbox/     UNVERÄNDERT: LIN-Kern + Truma-Anwendungsschicht
components/lin_master/        LIN-Master (Break, Frames, Diagnose-Transport, Break-Testwerkzeug), eigenständig
components/esphome_compat/    Dünne Shims für die wenigen ESPHome-Schnittstellen, die der Kern nutzt
                              (Logging, millis/micros, Component-Scheduler, CallbackManager, GPIO, UART-Wrapper)
host_test/                    Host-Tests und Syntaxchecks (ohne ESP-IDF lauffähig)
```

Thread-Modell (wie unter ESPHome): die zwei LIN-Tasks laufen auf **Core 0** (UART-Event-Task Priorität 24,
LIN-Event-Task Priorität 2), Main-Loop und MQTT-Bridge auf **Core 1**. Befehle aus dem MQTT-Task werden an die Main-Loop übergeben, die Truma-Actions laufen also wie bisher
ausschließlich dort.

## Tests (ohne ESP32)

```bash
host_test/run_tests.sh            # Bridge 197, LIN-Slave 9, LIN-Master 120, RS485 103, Netz/RS485-Befehle 90, Konsole 113, Konfiguration 177, MasterMqtt 10, GitHub-OTA 102, OTA 95 Prüfungen
host_test/compile_core.sh 7       # LIN-Kern bei Log-Level 7 übersetzen (auch 3, 5, 6)
host_test/syntax_check_main.sh    # Syntaxcheck der ESP-IDF-Dateien gegen API-Stubs (kein echter Build!)
```

Der Host-Test der Bridge verwendet die **echte** `TrumaiNetBoxApp` und speist Heater-/Timer-/Aircon-Statusframes ein
(Mapping der Topics, Discovery-Inhalte, Befehle → Truma-Actions inkl. Timer-Staging, Fehlerpfade, Reconnect-Abgleich,
HA-Neustart). Der LIN-Test schiebt Break/Sync/PID-Bytefolgen durch den unveränderten Kern und prüft die Antwort auf dem
TX-Pfad inkl. Prüfsumme sowie das Verwerfen defekter Frames.

## Lizenz

GPL-3.0, wie das Originalprojekt (siehe `LICENSE`).
