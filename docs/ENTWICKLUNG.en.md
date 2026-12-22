# Development: Project Layout, Names, Tests

[🇩🇪 Deutsch](ENTWICKLUNG.md) | [🇬🇧 English](ENTWICKLUNG.en.md)

## Project layout

Project name (CMake): `lin_bus_adapter`, the build result is `build/lin_bus_adapter.bin`.

```
main/                         Wi-Fi, SNTP, esp-mqtt, MQTT bridge, Home Assistant discovery, roles, console, RS485
  main.cpp                    app_main: LIN first, then Wi-Fi/MQTT, main loop task (core 1)
  truma_bridge.*              states ↔ topics, commands ↔ Truma actions (no ESP-IDF needed, host-testable)
  truma_bridge_discovery.cpp  HA discovery of the Truma device (slave)
  truma_rs485.*               RS485 interface of the iNet Box (`CS` slave 1): snapshot of the status frames for reading, queue of the write wishes for the main loop (host-testable)
  adapter_discovery.*         HA discovery of the adapter device (incl. OTA entities with ota.mqtt), shared by the slave with `inetbox` (TrumaBridge) and all other cases (MasterMqtt: master, passive slave, Alde observer)
  adapter_identity.*          identity with id.suffix (base topic, node id, device name, client id, hostname), suffix check, host-testable
  adapter_commands.h          commands to the adapter itself via MQTT (OTA button): only "PRESS", never retained, executed in the main loop
  ota_control.*               start/cancel OTA for console and MQTT (preconditions, texts, state words), host-testable
  lba_version.h               LBA_ADAPTER_VERSION (adapter version)
  mqtt_esp.*, wifi.*          connection to esp-mqtt / Wi-Fi+SNTP (restartable, SNTP can be blocked)
  net_control.*               Wi-Fi/MQTT on/off at runtime (wifi.enable), host-testable
  clock_ctl.*                 clock: set time, direction CP Plus → ESP (clock.from_cp), host-testable
  rs485_commands.*            RS485 commands CW (Wi-Fi), CO (OTA), Ct (clock), CR (reboot), CP (pin debugger), CL (bus fault), CM (master devices), CS (slave devices)
  pin_control.*, pin_hw.*     pin debugger: logic (host-testable, protection list, pull/level) and ESP-IDF GPIO binding; console `pin`, RS485 `CP`
  boot_guard.*, boot_store_nvs.*  start protection: failed-start counter (host-testable) and NVS storage (`lba_boot`/`cnt`), safe mode
  ota_update.*                OTA updater (pull only via HTTPS, rollback confirmation)
  github_asset.*, github_resolve.*  OTA source: direct link or GitHub API with token (selection host-testable, HTTP calls in github_resolve.cpp)
  status_info.h               formatting for "status" (task stacks, network line, IDF version), host-testable
  json.h, mqtt_transport.h,   small helper modules: JSON builder for the discovery, MQTT interface (fake in the host test),
  mqtt_backoff.h, wifi_reason.h  wait time/plain text for a rejected MQTT login, plain text for the Wi-Fi disconnect reason
  config*.cpp                 runtime configuration (NVS), cfg commands
  role.*, console*.cpp,       role selection (NVS, IO27), USB console, debug commands, RS485 parser and port,
  debug_commands.*, rs485*,   MQTT in master operation
  master_mqtt.*
  master_registry.*, master_devices.*, master_commands.*  registry of the master devices (descriptor, switch `dev.<id>`, compatibility), table of the devices, console command `master`
  slave_registry.*, slave_devices.*, slave_commands.*     registry of the slave devices (descriptor, switch `dev.<id>`, at most one device active), table of the devices (`inetbox`, `alde_3020`, `alde_3030p`, `dbg_slave`; kind `TX_STACK`/`RX_ONLY`/`RESPONDER`), console commands `slave` and `slave resp`
  bt_types.*, bt_device.h, bt_registry.*, bt_devices.*   BT devices (third category, [BT_DEVICES.en.md](BT_DEVICES.en.md)): MAC, interface `BtDevice`, descriptor, keys, guards, selection, table
  bt_host.*, bt_nimble.*, bt_commands.*                   BT host (scan, connections, backoff) behind `BtLink`, NimBLE binding (ESP-IDF only), console `bt`
  ruuvi.*, ruuvi_proto.*                                  BT device `ruuvi` ([BT_RUUVI.en.md](BT_RUUVI.en.md)): decoding of the Ruuvi advertisements (format 5 and 3), slots, `Ca`, MQTT, discovery
  tpms.*, tpms_proto.*                                    BT device `tpms` ([BT_TPMS.en.md](BT_TPMS.en.md)): three tire pressure formats, slots, `Ca`, MQTT, discovery
  bt_cooler.*, bt_cooler_proto.*                          BT devices `cooler_c44`, `cooler_c69` ([BT_COOLER.en.md](BT_COOLER.en.md))
  discovery_memory*.*                                     discovery memory: removals only for what was published (transport between senders and MQTT client)
  lin_observer.*, lin_observer_port.cpp                observer: byte tap -> ring buffer -> parser -> log lines and frame sink; reader task without a slave device, with a response branch for the debug slave (`lin_responder_rx_start`)
  (components/lin_slave) lin_responder.*             debug slave: detect header (break, sync, PID), fixed responses with checksum, echo check; pure logic (host-tested)
  master_device_mqtt.h        `MqttDevice`: MQTT interface of a master device (publish values, accept commands), generic
  rs485_device.h              `Rs485Device`: RS485 interface of a device (read/write functions, write state), generic for master and slave devices (`CM`, `CS`)
  dometic_proto.*             Dometic refrigerator, protocol as pure functions (host-testable)
  dometic_fridge.*, dometic_discovery.cpp  Dometic refrigerator: device (read status, write with SYNC pulse, MQTT) and HA discovery
  dometic_absorber*.*         Dometic absorber RM 10 (`dom_rm10`, read only): protocol, device, HA discovery
  thetford_proto.*, thetford_fridge.*, thetford_discovery.cpp  Thetford T2000/N4000 (`thet_t2000`, `thet_n4000`): protocol, device, HA discovery
  alde_proto.*, alde_ci.*, alde_discovery.cpp  Alde heater on the CI bus as a master device (`alde_3020`, `alde_3030p`)
  alde_bus.*, alde_bus_mqtt.*  Alde observer: decoder of the internal 9600 baud bus (pure functions) and device (values, availability, HA entities under `<base>/slave/<id>/…`, RS485 `CS`, state behind a mutex)
  lin_edge.*, lin_edge_port.*, alde_tap.*  observer input on a pin (`alde.tap_pin`, master role): edges -> bytes, ESP interrupt and task, pin check
partitions.csv                4 MB: nvs, otadata, phy_init, ota_0, ota_1 (0x1F0000 = 1984 KB each)
components/truma_inetbox/     LIN core + Truma application layer from havanti/esphome-truma (tools/update-external.sh), unchanged
components/lin_slave/         frame parser, ring buffer and line format of the observer (receive only), standalone
components/lin_master/        LIN master (break, frames, diagnostic transport, break test tool), self-contained
components/esphome_compat/    thin shims for the few ESPHome interfaces the core uses
                              (logging, millis/micros, component scheduler, CallbackManager, GPIO, UART wrapper)
host_test/                    host tests and syntax checks (run without ESP-IDF)
tools/                        rs485_test.py (RS485 test client), update-external.sh (load upstream, apply patches if present:
                              --check, --make-patch), check_texts.* and check_doc_language.* (language checks, run in run_tests.sh)
docs/                         documentation (German and English)
```

Thread model (as under ESPHome): the two LIN tasks run on **core 0** (UART event task priority 24, LIN event task priority 2), main loop and MQTT bridge on
**core 1**. Commands from the MQTT task are handed over to the main loop, so the Truma actions run only there. The RS485 `Ct` commands call the clock
control from the RS485 task (the Truma action only sets an atomic flag).

## Names and prefixes

| Area | Scheme | Example |
|---|---|---|
| Project, CMake, OTA project name | `lin_bus_adapter` | `build/lin_bus_adapter.bin` |
| C++ namespace (`main/`) | `lin_bus_adapter` | `lin_bus_adapter::TrumaBridge` |
| Kconfig and macros | `LBA_` | `CONFIG_LBA_RS485_BAUD` |
| Truma-specific Kconfig | `LBA_TRUMA_` | `CONFIG_LBA_TRUMA_LIN_CHECKSUM_V2` |
| Log tags, task names, NVS namespaces | `lba_<module>` | `lba_main`, `lba_wifi`, `lba_cfg` |
| Config keys | `wifi.*`, `mqtt.*`, `slave.*`, `master.*`, `clock.*`, `ota.*`, `id.*`, `tz` | `slave.observer`, `master.baud` |
| MQTT base, hostname (default; with `id.suffix` `_<suffix>`/`-<suffix>`) | `lin_bus_adapter`, `lin-bus-adapter` | `lin_bus_adapter/info/version` |

`lba` is short for `lin_bus_adapter`. `namespace esphome::truma_inetbox`, `TRUMA_INETBOX_VERSION`, `TRUMA_DEVICE` and all `Truma*` classes remain unchanged from
the ESPHome project. The name `lin_bus_adapter` is a **working title** and deliberately separate from the later product name. Nothing has been checked
for trademark issues.

**Versions:**
- **Image version** (running binary): `PROJECT_VER` from `CMakeLists.txt` → `esp_app_desc_t.version`, MQTT: `<base>/info/version`, Home Assistant `sw_version`.
- **Adapter version** (hardware version): `LBA_ADAPTER_VERSION` in `main/lba_version.h`, Home Assistant `hw_version` (not on MQTT).
- **Truma application layer**: `TRUMA_INETBOX_VERSION` (MQTT: `<base>/slave/truma/info/version`).

## Flashing during development (esptool.py)

Flash with `esptool.py`, not with `idf.py flash` and not with the flash button in VS Code: many boards do not enter the bootloader by themselves
(no DTR/RTS circuit). **Bootloader mode by hand** (with the `BOOT` button, or with a GPIO0-to-ground jumper on the hardware adapter, see [README](../README.en.md), section "First installation (USB flash)"), then start the command; after flashing press reset or remove the jumper and press reset.
Adjust the port in the examples (`COM3`, `/dev/ttyUSB0`). In PowerShell put `"@flash_args"` in quotes. Building still uses `idf.py build`.

* **Complete (bootloader, partition table, otadata, app; NVS untouched):** in the `build` folder
  `esptool.py --chip esp32 -p COM3 -b 460800 write_flash "@flash_args"`. The build generates `flash_args` with the correct addresses and flash
  parameters. The NVS area is not part of it, so the stored configuration is preserved. After every change to `partitions.csv` or the bootloader options flash
  completely (and `rm sdkconfig` first, see [OTA.en.md](OTA.en.md)).
* **Without an overlay file English is built** (Kconfig preset; the build log shows "Firmware language: …", `status` shows `Firmware: … | language …`).
* **Build a language variant locally:** delete `sdkconfig` and build with the overlay file of the language, e.g. German: `idf.py -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.de" build`
  (setting `LBA_LANGUAGE` in menuconfig). Release builds per language are done by the workflow (`.github/workflows/release.yml`, list `lang`).
  The complete image of the releases (`lin_bus_adapter-full-<code>.bin`) is only for the first installation by end users; during development you flash selectively as described here.
* **App only (fastest):** `esptool.py --chip esp32 -p COM3 -b 460800 write_flash 0x20000 build/lin_bus_adapter.bin`. If the device last ran from `ota_1` after an
  OTA update it keeps booting from there and not your new build in `ota_0`. In that case also reset the slot selection:
  `write_flash 0xf000 build/ota_data_initial.bin 0x20000 build/lin_bus_adapter.bin`.
* **Delete stored configuration:** firmware command `factory-reset confirm`, or only the NVS area: `esptool.py -p COM3 erase_region 0x9000 0x6000`
  (offset and size from the partition table, [OTA.en.md](OTA.en.md) section 1). Erase everything: `esptool.py -p COM3 erase_flash`.
* From version 5 on, esptool prefers hyphens in commands and options (`write-flash`, `no-reset`); to my knowledge the underscore spelling still works, please check with your version.

## Building your own master device

How to build a master device for a device on the LIN/CI bus, from the protocol (reverse engineering, sniffer) through verification with the USB debugger to the C++ class and the host tests,
is described in [MASTER_HOWTO.en.md](MASTER_HOWTO.en.md) using the Dometic refrigerator as the example (protocol: [CIBUS_DOMETIC.en.md](CIBUS_DOMETIC.en.md)). The howto is **kept up to date** while the project grows on the real device:
whoever confirms a step on the device or finds a deviation enters it there (German and English together) and in the device's protocol file.
The counterpart for devices the adapter only listens to (slave role, example: Alde heater) is the [SLAVE_HOWTO.en.md](SLAVE_HOWTO.en.md).

## Tests (without ESP32)

```bash
host_test/run_tests.sh            # bridge, LIN slave, LIN master, RS485, net/RS485 commands, console, configuration, master devices (registry), Dometic refrigerator, clock, MasterMqtt, adapter identity/OTA control, GitHub OTA, OTA
host_test/compile_core.sh 7       # compile the LIN core at log level 7 (also 0, 3, 5, 6)
host_test/syntax_check_main.sh    # compile check of the ESP-IDF files against API stubs, per language, with -O2 and -Werror=format-truncation like the IDF build (not a real build!)
tools/check_texts.sh             # language tables: same texts and printf placeholders in all languages (also runs in run_tests.sh), see LANGUAGE.en.md
tools/check_doc_language.sh      # guides: console messages in the language of the guide (also runs in run_tests.sh)
```

The bridge host test uses the **real** `TrumaiNetBoxApp` and feeds in heater/timer/aircon status frames (topic mapping, discovery content, commands → Truma
actions incl. timer staging, clock commands, error paths, reconnect reconciliation, HA restart). The LIN test pushes break/sync/PID byte sequences through
the core and checks the response on the TX path including checksum as well as discarding faulty frames.

## Contributing

See [CONTRIBUTING.en.md](../CONTRIBUTING.en.md). All documents exist in German and English and are changed **together**.
