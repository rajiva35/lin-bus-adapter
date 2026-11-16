# Development: Project Layout, Names, Tests

[🇩🇪 Deutsch](ENTWICKLUNG.md) | [🇬🇧 English](ENTWICKLUNG.en.md)

## Project layout

Project name (CMake): `lin_bus_adapter`, the build result is `build/lin_bus_adapter.bin`.

```
main/                         Wi-Fi, SNTP, esp-mqtt, MQTT bridge, Home Assistant discovery, roles, console, RS485
  main.cpp                    app_main: LIN first, then Wi-Fi/MQTT, main loop task (core 1)
  truma_bridge.*              states ↔ topics, commands ↔ Truma actions (no ESP-IDF needed, host-testable)
  truma_bridge_discovery.cpp  HA discovery (adapter device and Truma device separate)
  lba_version.h               LBA_ADAPTER_VERSION (adapter version)
  mqtt_esp.*, wifi.*          connection to esp-mqtt / Wi-Fi+SNTP (restartable, SNTP can be blocked)
  net_control.*               Wi-Fi/MQTT on/off at runtime (wifi.enable), host-testable
  clock_ctl.*                 clock: set time, direction CP Plus → ESP (clock.from_cp), host-testable
  rs485_commands.*            RS485 commands CW (Wi-Fi), CO (OTA), Ct (clock)
  ota_update.*                OTA updater (pull only via HTTPS, rollback confirmation)
  config*.cpp                 runtime configuration (NVS), cfg commands
  role.*, console*.cpp,       role selection (NVS, IO27), USB console, debug commands, RS485 parser and port,
  debug_commands.*, rs485*,   MQTT in master operation
  master_mqtt.*
partitions.csv                4 MB: nvs, otadata, phy_init, ota_0, ota_1 (2 MB each)
components/truma_inetbox/     LIN core + Truma application layer from havanti/esphome-truma (update-external.sh), three files patched
patches/                      truma_observer_log.patch (observer log, see PORTIERUNG.en.md)
update-external.sh            load upstream, apply patches (--check, --make-patch)
components/lin_master/        LIN master (break, frames, diagnostic transport, break test tool), self-contained
components/esphome_compat/    thin shims for the few ESPHome interfaces the core uses
                              (logging, millis/micros, component scheduler, CallbackManager, GPIO, UART wrapper)
host_test/                    host tests and syntax checks (run without ESP-IDF)
tools/                        rs485_test.py
docs/                         documentation (German and English)
```

Thread model (as under ESPHome): the two LIN tasks run on **core 0** (UART event task priority 24, LIN event task priority 2), main loop and MQTT bridge on
**core 1**. Commands from the MQTT task are handed over to the main loop, so the Truma actions run only there as before. The RS485 `Ct` commands call the clock
control from the RS485 task (the Truma action only sets an atomic flag).

## Names and prefixes

| Area | Scheme | Example |
|---|---|---|
| Project, CMake, OTA project name | `lin_bus_adapter` | `build/lin_bus_adapter.bin` |
| C++ namespace (`main/`) | `lin_bus_adapter` | `lin_bus_adapter::TrumaBridge` |
| Kconfig and macros | `LBA_` | `CONFIG_LBA_RS485_BAUD` |
| Truma-specific Kconfig | `LBA_TRUMA_` | `CONFIG_LBA_TRUMA_LIN_CHECKSUM_V2` |
| Log tags, task names, NVS namespaces | `lba_<module>` | `lba_main`, `lba_wifi`, `lba_cfg` |
| Config keys | `wifi.*`, `mqtt.*`, `slave.*`, `master.*`, `clock.*`, `ota.*`, `tz` | `slave.observer`, `master.baud` |
| MQTT base, hostname | `lin_bus_adapter`, `lin-bus-adapter` | `lin_bus_adapter/info/version` |

`lba` is short for `lin_bus_adapter`. `namespace esphome::truma_inetbox`, `TRUMA_INETBOX_VERSION`, `TRUMA_DEVICE` and all `Truma*` classes remain unchanged from
the ESPHome project. The name `lin_bus_adapter` is a **working title** and deliberately separate from the later product name. Nothing has been checked
for trademark issues.

**Versions:** adapter `LBA_ADAPTER_VERSION` in `main/lba_version.h` (MQTT: `<base>/info/version`), Truma application layer `TRUMA_INETBOX_VERSION` (MQTT:
`<base>/truma/info/version`).

## Tests (without ESP32)

```bash
host_test/run_tests.sh            # bridge, LIN slave, LIN master, RS485, net/RS485 commands, console, configuration, clock, MasterMqtt, GitHub OTA, OTA
host_test/compile_core.sh 7       # compile the LIN core at log level 7 (also 0, 3, 5, 6)
host_test/syntax_check_main.sh    # syntax check of the ESP-IDF files against API stubs (not a real build!)
```

The bridge host test uses the **real** `TrumaiNetBoxApp` and feeds in heater/timer/aircon status frames (topic mapping, discovery content, commands → Truma
actions incl. timer staging, clock commands, error paths, reconnect reconciliation, HA restart). The LIN test pushes break/sync/PID byte sequences through
the core (with observer patch) and checks the response on the TX path including checksum as well as discarding faulty frames.

## Contributing

See [CONTRIBUTING.en.md](../CONTRIBUTING.en.md). All documents exist in German and English and are changed **together**.
