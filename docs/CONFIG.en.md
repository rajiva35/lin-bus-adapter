# Settings via `menuconfig`

[🇩🇪 Deutsch](CONFIG.md) | [🇬🇧 English](CONFIG.en.md)

This page describes everything that can **only** be set at build time (`idf.py menuconfig` → *LIN-Bus-Adapter (lba)*). Everything that can be changed at
runtime through the USB console (`cfg set …`) is described in [USB_DEBUGGER.en.md](USB_DEBUGGER.en.md). For those settings `menuconfig` only defines the
**default value**.

```bash
. $IDF_PATH/export.sh
rm -f sdkconfig            # required after changes to sdkconfig.defaults/partitions.csv (see OTA.en.md)
idf.py set-target esp32
idf.py menuconfig
idf.py build
```

Flash with `esptool.py`, not with `idf.py flash`: [ENTWICKLUNG.en.md](ENTWICKLUNG.en.md), section "Flashing during development".

Values can also be placed beforehand in `sdkconfig.defaults` or a `sdkconfig.defaults.local`. Credentials (Wi-Fi, MQTT) are **not** in `menuconfig`.

## Build-time only

| Option | Default | Meaning |
|---|---|---|
| `LBA_LIN_UART_NUM`, `_TX_PIN`, `_RX_PIN` | UART2, 17, 16 | LIN UART and pins ([LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md)) |
| `LBA_LIN_CS_PIN`, `_INVERTED` | 4, no | CS/SLP pin of the LIN driver (`-1` = not connected). Applies in **both roles** |
| `LBA_LIN_CS_WAKE_MS` | 10 | wait after activating the CS pin in the master before the bus check starts |
| `LBA_LIN_FAULT_PIN`, `_INVERTED` | 2, yes | fault pin (`-1` = off): **output** in both roles, shows the bus fault (LED, LIN or BT). Inverted: high = fault (the LED on GPIO 2 lights only on a fault); not inverted: low = fault. See [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md). |
| `LBA_BOOT_FAIL_LIMIT` | 3 | start protection: crashes in a row after which the next start ignores the saved configuration and role (safe mode, `0` = off). See [USB_DEBUGGER.en.md](USB_DEBUGGER.en.md) |
| `LBA_BOOT_STABLE_S` | 30 | seconds after which a start counts as successful and the failed-start counter is reset |
| `LBA_ROLE_PIN` | 27 | GPIO for role switching |
| `LBA_DEFAULT_ROLE_MASTER` | no | default role if no role is stored in NVS |
| `LBA_MASTER_PROBE_MS` | 2000 | bus check before the master starts |
| `LBA_MASTER_FORCE` | no | force the master even with traffic on the bus (dangerous) |
| `LBA_BT_ENABLE` | yes | Bluetooth (NimBLE stack) and BT devices are part of the build ([BT_DEVICES.en.md](BT_DEVICES.en.md)); without it you save flash, IRAM and RAM (also remove `CONFIG_BT_ENABLED` from `sdkconfig.defaults`) |
| `LBA_BT_MAX_CONN` | 3 | simultaneous connections of the BT devices (1..9, limited by `CONFIG_BT_NIMBLE_MAX_CONNECTIONS`); passive devices need none |
| `LBA_ENABLE_CONSOLE`, `LBA_CONSOLE_ECHO` | yes, yes | include the USB console / echo |
| `LBA_ENABLE_RS485`, `LBA_RS485_UART_NUM`/`_TX_PIN`/`_RX_PIN`/`_BAUD`/`_CMD_TIMEOUT_MS` | yes, UART1, 25, 26, 9600, 1000 | RS485 ([RS485.en.md](RS485.en.md)) |
| `LBA_LOG_DEFAULT_LEVEL` | 3 (INFO) | runtime log level at startup in the ESP-IDF scale (0 NONE, 1 ERROR, 2 WARN, 3 INFO, 4 DEBUG, 5 VERBOSE). Changeable at runtime with `log level` ([USB_DEBUGGER.en.md](USB_DEBUGGER.en.md)) |
| `LBA_LIN_CORE_LOG_LEVEL` | 5 (DEBUG) | which messages the LIN core **compiles in** (compile time, ESPHome scale 3 INFO … 7 VERY_VERBOSE). What gets printed is what the runtime level allows. 6/7 are very chatty, for measuring only; 7 additionally contains the heater status frames. The observer (sniffer) is independent of it and always prints frames as INFO |
| `LBA_WIFI_TX_POWER_DBM`, `LBA_HOSTNAME` | 17, `lin-bus-adapter` | Wi-Fi transmit power, hostname |
| `LBA_MQTT_CLIENT_ID` | `lin-bus-adapter` | choose **uniquely** when several adapters share a network, easiest without a rebuild with `cfg set id.suffix <name>` (see [USB_DEBUGGER.en.md](USB_DEBUGGER.en.md)) |
| `LBA_MQTT_BASE_TOPIC` | `lin_bus_adapter` | root of all topics; values of the slave devices under `<base>/slave/<area>/…` (iNet Box emulation: `slave/truma/…`, Alde observers: `slave/<id>/…`), master devices under `<base>/master/<id>/…`, adapter values under `<base>/status` and `<base>/info/…` |
| `LBA_HA_DISCOVERY`, `_PREFIX` | on, `homeassistant` | Home Assistant discovery |
| `LBA_NODE_ID`, `LBA_DEVICE_NAME` | `lin_bus_adapter`, `LIN-Bus-Adapter` | device identifier and `unique_id` prefix in HA (the Truma appears as device `<node_id>_truma`, all other devices as `<node_id>_<id>`), display name. Choose uniquely with several adapters or extend with `id.suffix` |
| `LBA_NTP_SERVER` | `pool.ntp.org` | SNTP server |
| `LBA_TIMEZONE` | `CET-1CEST,M3.5.0,M10.5.0/3` | default for `tz` (runtime: `cfg set tz …`). The CP Plus clock is set with **local** time |
| `LBA_TRUMA_LIN_CHECKSUM_V1/_V2` | V2 (`enhanced-np`) | default for `slave.checksum` (observer without a slave device and debug slave `dbg_slave`) and checksum of the slave device `inetbox` (V1 = `classic`, V2 = `enhanced-np`) |
| `LBA_TRUMA_LIN_OBSERVER_MODE` | no | default for `slave.observer` |
| `LBA_LANGUAGE` (choice EN/DE), `LBA_LANGUAGE_CODE` (follows the choice) | EN (default for a local build without overlay; releases per language) | Language of the runtime texts (console, log), chosen at build time. The language code is part of the OTA asset name (see [OTA.en.md](OTA.en.md), "Languages and asset names") |
| `LBA_OTA_URL`, `LBA_GITHUB_OTA_TOKEN`, `LBA_GITHUB_REPO`, `LBA_GITHUB_ASSET_PREFIX` | empty, empty, `rajiva35/lin-bus-adapter`, `lin_bus_adapter` (asset: `<prefix>-<language code>.bin`) | OTA source, **fixed in the firmware**. Never commit the token, never build it into a published image (details and security notes: [OTA.en.md](OTA.en.md)). At runtime `cfg set ota.token` takes precedence |
| `LBA_OTA_VALIDATE_AFTER_S`, `LBA_OTA_REQUIRE_PROJECT_NAME`, `LBA_OTA_HTTP_TIMEOUT_MS` | 30, yes, 10000 | OTA confirmation, project-name check, HTTP timeout |

### LIN master (`components/lin_master`, own Kconfig)

| Option | Default | Meaning |
|---|---|---|
| `LIN_MASTER_BAUD`, `LIN_MASTER_STOP_BITS` | 19200, 1 | defaults for `master.baud`/`master.stop` |
| `LIN_MASTER_BREAK_BITS_X10` | 135 | break length in tenths of a bit time (`master.brk_bits`) |
| `LIN_MASTER_DELIMITER_EXTRA_US` | 0 | additional high time after the break (`master.delim`) |
| `LIN_MASTER_RESPONSE_FACTOR_X10` | 14 | response/frame timeout factor (`master.resp`) |
| `LIN_MASTER_FRAME_GAP_MS` | 0 | minimum gap between frames, 0 = automatic (`master.gap_ms`) |
| `LIN_MASTER_TX_ECHO` | on | echo check (`master.echo`) |
| `LIN_MASTER_DEFAULT_CHECKSUM` | enhanced | default checksum (`master.checksum`) |
| `LIN_MASTER_BREAK_TESTER` | on | include the break test tool (`lin hdr`) |

The LIN pins and UART number of the master are the same as for the slave (`LBA_LIN_*`).
