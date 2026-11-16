# Entwicklung: Projektaufbau, Namen, Tests

[🇩🇪 Deutsch](ENTWICKLUNG.md) | [🇬🇧 English](ENTWICKLUNG.en.md)

## Projektaufbau

Projektname (CMake): `lin_bus_adapter`, das Build-Ergebnis ist `build/lin_bus_adapter.bin`.

```
main/                         WLAN, SNTP, esp-mqtt, MQTT-Bridge, Home-Assistant-Discovery, Rollen, Konsole, RS485
  main.cpp                    app_main: LIN zuerst, dann WLAN/MQTT, Main-Loop-Task (Core 1)
  truma_bridge.*              Zustände ↔ Topics, Befehle ↔ Truma-Actions (kein ESP-IDF nötig, host-testbar)
  truma_bridge_discovery.cpp  HA-Discovery (Adapter-Gerät und Truma-Gerät getrennt)
  lba_version.h               LBA_ADAPTER_VERSION (Version des Adapters)
  mqtt_esp.*, wifi.*          Anbindung an esp-mqtt / WLAN+SNTP (wiederholt start-/stoppbar, SNTP sperrbar)
  net_control.*               WLAN/MQTT zur Laufzeit ein/aus (wifi.enable), host-testbar
  clock_ctl.*                 Uhr: Zeit setzen, Richtung CP Plus → ESP (clock.from_cp), host-testbar
  rs485_commands.*            RS485-Befehle CW (WLAN), CO (OTA), Ct (Uhr)
  ota_update.*                OTA-Updater (nur Pull per HTTPS, Rollback-Bestätigung)
  config*.cpp                 Laufzeit-Konfiguration (NVS), cfg-Befehle
  role.*, console*.cpp,       Rollenwahl (NVS, IO27), USB-Konsole, Debug-Befehle, RS485-Parser und -Port,
  debug_commands.*, rs485*,   MQTT im Master-Betrieb
  master_mqtt.*
partitions.csv                4 MB: nvs, otadata, phy_init, ota_0, ota_1 (je 2 MB)
components/truma_inetbox/     LIN-Kern + Truma-Anwendungsschicht aus havanti/esphome-truma (update-external.sh), drei Dateien gepatcht
patches/                      truma_observer_log.patch (Observer-Log, siehe PORTIERUNG.md)
update-external.sh            Upstream laden, Patches anwenden (--check, --make-patch)
components/lin_master/        LIN-Master (Break, Frames, Diagnose-Transport, Break-Testwerkzeug), eigenständig
components/esphome_compat/    Dünne Shims für die wenigen ESPHome-Schnittstellen, die der Kern nutzt
                              (Logging, millis/micros, Component-Scheduler, CallbackManager, GPIO, UART-Wrapper)
host_test/                    Host-Tests und Syntaxchecks (ohne ESP-IDF lauffähig)
tools/                        rs485_test.py
docs/                         Dokumentation (Deutsch und Englisch)
```

Thread-Modell (wie unter ESPHome): die zwei LIN-Tasks laufen auf **Core 0** (UART-Event-Task Priorität 24, LIN-Event-Task Priorität 2), Main-Loop und
MQTT-Bridge auf **Core 1**. Befehle aus dem MQTT-Task werden an die Main-Loop übergeben, die Truma-Actions laufen also wie bisher ausschließlich dort.
Die RS485-Befehle `Ct` rufen die Uhr-Steuerung aus dem RS485-Task auf (die Truma-Action setzt nur ein atomares Flag).

## Namen und Präfixe

| Bereich | Schema | Beispiel |
|---|---|---|
| Projekt, CMake, OTA-Projektname | `lin_bus_adapter` | `build/lin_bus_adapter.bin` |
| C++-Namespace (`main/`) | `lin_bus_adapter` | `lin_bus_adapter::TrumaBridge` |
| Kconfig und Makros | `LBA_` | `CONFIG_LBA_RS485_BAUD` |
| Truma-spezifische Kconfig | `LBA_TRUMA_` | `CONFIG_LBA_TRUMA_LIN_CHECKSUM_V2` |
| Log-Tags, Task-Namen, NVS-Namespaces | `lba_<modul>` | `lba_main`, `lba_wifi`, `lba_cfg` |
| Config-Schlüssel | `wifi.*`, `mqtt.*`, `slave.*`, `master.*`, `clock.*`, `ota.*`, `tz` | `slave.observer`, `master.baud` |
| MQTT-Basis, Hostname | `lin_bus_adapter`, `lin-bus-adapter` | `lin_bus_adapter/info/version` |

`lba` ist die Kurzform von `lin_bus_adapter`. Unverändert aus dem ESPHome-Projekt bleiben `namespace esphome::truma_inetbox`, `TRUMA_INETBOX_VERSION`,
`TRUMA_DEVICE` und alle `Truma*`-Klassen. Der Name `lin_bus_adapter` ist ein **Arbeitstitel** und bewusst vom späteren Produktnamen getrennt.
Markenrechtlich geprüft ist nichts.

**Versionen:** Adapter `LBA_ADAPTER_VERSION` in `main/lba_version.h` (MQTT: `<Basis>/info/version`), Truma-Anwendungsschicht `TRUMA_INETBOX_VERSION`
(MQTT: `<Basis>/truma/info/version`).

## Tests (ohne ESP32)

```bash
host_test/run_tests.sh            # Bridge, LIN-Slave, LIN-Master, RS485, Netz/RS485-Befehle, Konsole, Konfiguration, Uhr, MasterMqtt, GitHub-OTA, OTA
host_test/compile_core.sh 7       # LIN-Kern bei Log-Level 7 übersetzen (auch 0, 3, 5, 6)
host_test/syntax_check_main.sh    # Syntaxcheck der ESP-IDF-Dateien gegen API-Stubs (kein echter Build!)
```

Der Host-Test der Bridge verwendet die **echte** `TrumaiNetBoxApp` und speist Heater-/Timer-/Aircon-Statusframes ein (Mapping der Topics,
Discovery-Inhalte, Befehle → Truma-Actions inkl. Timer-Staging, Uhr-Befehle, Fehlerpfade, Reconnect-Abgleich, HA-Neustart). Der LIN-Test schiebt
Break/Sync/PID-Bytefolgen durch den Kern (mit Observer-Patch) und prüft die Antwort auf dem TX-Pfad inkl. Prüfsumme sowie das Verwerfen defekter Frames.

## Beitragen

Siehe [CONTRIBUTING.md](../CONTRIBUTING.md). Alle Dokumente liegen in Deutsch und Englisch vor und werden **gemeinsam** geändert.
