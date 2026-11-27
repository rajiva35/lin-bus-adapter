# Porting Notes

[🇩🇪 Deutsch](PORTIERUNG.md) | [🇬🇧 English](PORTIERUNG.en.md)

## 1. What was changed?

| Area | Original | Here |
|---|---|---|
| Flash layout | – | 4 MB, two OTA slots of 0x1F0000 (1984 KB), rollback (`partitions.csv`, see [OTA.en.md](OTA.en.md)) |
| Target hardware | ESP32-S3 (examples also for `esp32dev`) | ESP32-WROOM-32 (`CONFIG_IDF_TARGET="esp32"`) |
| Framework | ESPHome (ESP-IDF underneath) | plain ESP-IDF ≥ 5.2, CMake project |
| Interface | ESPHome entities (sensor, climate, number, select, …), API, YAML | MQTT: one topic per value, commands on `…/set`, HA discovery |
| Wi-Fi/time | ESPHome `wifi`, `time` | `esp_wifi` with reconnect (+ optional second network), SNTP, POSIX time zone |
| LIN core, Truma app layer | – | taken over, only the observer log is patched (section 3) |

## 2. Taken over from upstream (verified)

"Original" here means the ESPHome project [havanti/esphome-truma](https://github.com/havanti/esphome-truma) (Roland Zänger), a fork of
[Fabian Schmidt's esphome-truma_inetbox](https://github.com/Fabian-Schmidt/esphome-truma_inetbox). The files in `components/truma_inetbox/` come from there and can be kept
up to date with `update-external.sh` (origin and state: `components/truma_inetbox/UPSTREAM.md`).

At the time of porting all 28 files were **byte-identical** to the original (`cmp` comparison). Since the observer patch (section 3) there are **25 identical files and three
patched ones** (`LinBusListener.cpp`, `LinBusListener.h`, `LinBusLog.h`). LIN state machine, timeouts, checksums, response logic, UART configuration (9600 8N2), task
priorities/cores and stack sizes are therefore identical to the original.

The ESPHome interfaces the core needs are provided by `components/esphome_compat/` with the same behaviour: `micros()`/`millis()` (32 bit, wrapping),
`ESP_LOGVV/ESP_LOGV` (compiled away entirely below the log level as in ESPHome — the core relies on this), `CallbackManager`, `format_hex_pretty`, interval
scheduler (`set_interval`, `update()` every 500 ms), `RealTimeClock::now()`.

## 3. Changes to taken-over code

### 3.1 Observer patch (`patches/truma_observer_log.patch`)

Goal: the observer mode (sniffer) should output sniffed LIN frames at runtime. In the original, frame output only exists if the core is compiled with log level VERBOSE.
The patch affects three files, every location is marked with `// LBA:`:

| File | Change |
|---|---|
| `LinBusLog.h` | The fields of `QUEUE_LOG_MSG` (`current_data_valid`, `message_source_know`, `message_from_master`) are always present; macro `LBA_LOG_FRAMES` |
| `LinBusListener.cpp` | The two places that put a frame into the log queue also do so at runtime in `observer_mode_`. In observer mode `process_log_queue` prints frames, headers without a response and incomplete frames as **INFO** |
| `LinBusListener.h` | Log queue from 6 to 32 slots (the sniffer needs reserve with dense traffic) |

Without observer the behaviour does not change (a single `bool` check). Updating and conflicts: see the notes at the top of `update-external.sh` (`--check` only checks,
`--make-patch` regenerates the patch after manual merging). The core compiles at log levels 0, 3, 5, 6 and 7.

### 3.1a Proposal, not applied: error counters in the core (`vorschlag_truma_stats_errors.patch`)

The slave has no firmware-side bus error detection: the core reports checksum/ID parity errors only as an entry in the private log queue and discards UART error events
(`uartEventTask_` handles only `UART_DATA` and `UART_BREAK`). The proposal is a second, small patch (11 new lines in `LinBusListener.h`, `LinBusListener.cpp`,
`LinBusListener_esp_idf.cpp`) that only **counts** and does not change behaviour: `get_crc_error_count()` (three places: ID parity, classic checksum, enhanced checksum) and
`get_uart_error_count()` (UART events `UART_PARITY_ERR`, `UART_FIFO_OVF`, `UART_BUFFER_FULL`). It is **not** in `patches/`, because `update-external.sh` applies everything there.
Checked: the patch applies to the current state with `git apply -p1 -C1 --ignore-whitespace` and in the host test (`test_lin`) counts a wrong checksum and a wrong ID parity, not valid
frames. **Not checked:** the UART event (the host test does not know the event queue; the host stub `uart_event_type_t` needs the three values), applying it after `truma_observer_log.patch`
on the upstream state (no network) and whether the ESP-IDF driver really reports these events with the default mask (as I recall, the frame error interrupt is not active; a break is itself a
framing error, so a counter for that would be worthless anyway). The firmware side (not built): a replacement fault pin for `set_fault_pin()` whose `digital_read()` returns low when there are more
than N new errors in T seconds; the core derives `get_lin_bus_fault()` from that itself.

### 3.2 UART component

`components/esphome_compat` contains the UART component, copied from `components/uart` of the original:

| File | Change | Reason |
|---|---|---|
| `uart_component_esp_idf.h` | `set_uart_num(uart_port_t)` added | the UART number is chosen explicitly |
| `uart_component_esp_idf.cpp` | logger reconciliation and auto numbering (`next_uart_num`, starting at UART0) removed, the number comes from `set_uart_num` | UART0 is the console here; no ESPHome logger exists |

Driver installation, pins, parameters and event queue are untouched.

## 4. LIN core: errors found

**I found no error that would justify a change**, so the time-critical communication was not touched (the observer patch only affects log output). While reading, two points stood out that I deliberately
did **not** change:

1. `uartEventTask_` only handles `UART_DATA` and `UART_BREAK`. Events such as FIFO overflow or a full driver buffer are not handled (no flush). At 9600 baud, a
   256-byte buffer and priority 24 this is unlikely but not impossible if core 0 is blocked for a long time.
2. In `read_lin_frame_()` `uint8_t buf;` is uninitialized and, if `read_byte` fails, only read in log messages. No effect on the logic.

## 5. Observations on the switch S3 → classic ESP32

* The original already contained ESP32 (`esp32dev`) examples with the same pins (TX 17, RX 16) and the same UART configuration; the UART driver path is not
  chip specific.
* **Cannot be verified without hardware:** the break behaviour of the classic ESP32's UART block (the core expects the break as a 0x00 byte in the FIFO plus a
  `UART_BREAK` event, see comment in the core). This applies equally to the former ESPHome version on `esp32dev`; it is just not re-verified here.
* `CONFIG_FREERTOS_HZ=1000` is set in `sdkconfig.defaults`. The core waits with `pdMS_TO_TICKS(1)`; at the IDF default of 100 Hz that would be 0 ticks. ESPHome
  also switches to 1000 Hz.
* Not set (deliberately, to not change the timing): `CONFIG_UART_ISR_IN_IRAM`. If LIN errors occur during flash access (e.g. NVS writes — these do not occur at
  runtime here), it would be an option.

## 6. Behaviour compared to the ESPHome version

| Topic | Difference |
|---|---|
| Timer parameters | ESPHome: template entities with `restore_value` (flash). Here: staged in RAM, loaded from the CP Plus on the first status; while the timer is active the display follows the CP Plus. Energy mix in the timer is selectable (example: fixed diesel). |
| Entities | Instead of YAML configuration the bridge creates entities **automatically** via HA discovery; heater/timer/clock only after the device list, air conditioner only if reported. |
| Select values | Lower case and without spaces: `eco`, `boost`, … instead of `Eco`/`Boost`; `mix_1`, `electric_2`, … instead of `Mix 1`, `Electric 2`. |
| Energy mix select | `gas`/`diesel` depending on heater type (`combi6d` = diesel), `mix_1`, `mix_2`, `electric_1`, `electric_2`. |
| `unknown` | Unavailable numbers are `unknown` (ESPHome: NaN). |
| Command acknowledgement | New: `command_result`. |
| Retained commands | Are ignored (see interface documentation). |

### Mapping ESPHome entity → topic

| ESPHome | Topic |
|---|---|
| Sensor `CURRENT_ROOM_TEMPERATURE` / `CURRENT_WATER_TEMPERATURE` | `heater/room/current_temperature` / `heater/water/current_temperature` |
| Sensor/Number `TARGET_ROOM_TEMPERATURE` / `TARGET_WATER_TEMPERATURE` | `heater/room/target_temperature` / `heater/water/target_temperature` (+`/set`) |
| Number `ELECTRIC_POWER_LEVEL` | `heater/electric_power_level` (+`/set`) |
| Select `HEATER_FAN_MODE` / `HEATER_ENERGY_MIX` | `heater/fan_mode` / `heater/energy_mix` (+`/set`) |
| Climate Room / Water | `heater/room/{mode,fan_mode,target_temperature}`, `heater/water/{mode,target_temperature}` (+`/set`) |
| Binary sensor `HEATER_ROOM`, `HEATER_WATER`, `HEATER_GAS`, `HEATER_DIESEL`, `HEATER_MIX_1/2`, `HEATER_ELECTRICITY`, `HEATER_HAS_ERROR` | `heater/room_active`, `water_active`, `energy_gas`, `energy_diesel`, `energy_mix_1/2`, `energy_electric`, `has_error` |
| Binary sensor `TIMER_ACTIVE`, `TIMER_ROOM`, `TIMER_WATER` | `timer/active`, `timer/room_active`, `timer/water_active` |
| Binary sensor `CP_PLUS_CONNECTED` (same 90 s logic) | `lin/cp_plus_connected` |
| Sensor `HEATING_MODE`, `ENERGY_MIX`, `OPERATING_STATUS`, `HEATER_ERROR_CODE` | `heater/heating_mode_raw`, `energy_mix_raw`, `operating_status(_text)`, `error_code` |
| Aircon Number/Select/Climate | `aircon/…` |
| Aircon auto Number/Climate/Binary sensor | `aircon_auto/…` |
| Action `timer.activate` + template entities + script | `timer/…/set`, `timer/active/set` |
| Action `clock.write_time` / button | `clock/sync/set` (new: `clock/set_time/set`, `clock/from_cp/set`) |
| Text sensor version | `info/version` |

## 7. Not ported

* `components/truma_cooler` (separate component for the refrigerator/cooler).
* `time` platform `TrumaTime` (sets the ESP clock from the CP Plus clock): not ported as a platform, but the function exists as the setting `clock.from_cp` (the CP
  Plus sets the ESP clock, SNTP is then not used). The default is the opposite direction: SNTP sets the ESP clock, the bridge sets the CP Plus clock. The clock can
  additionally be set without NTP via MQTT, and without Wi-Fi via RS485.
* ESPHome automations/triggers (`on_heater_message`) and everything that only appears in the example YAMLs (scripts, `api`, `ota`, `logger`, web server, status
  LED, …).
* **OTA trigger:** the OTA updater (see [OTA.en.md](OTA.en.md), section 3.1) can be triggered via RS485 (`#:CO>#`), USB console (`ota start`) and an MQTT button (only with `ota.mqtt`). Open: an `update` entity in Home Assistant with "new version available" (the adapter would have to query the latest version).
* TLS client certificates (server verification via the CA bundle only).

## 8. Test status

| Check | Result |
|---|---|
| LIN core + shims compile (log level 0, 3, 5, 6, 7) | ok (one `unused-but-set` warning, identical in the original) |
| Bridge host test (real `TrumaiNetBoxApp`) | ok (`host_test/run_tests.sh`) |
| LIN byte stream test (break/sync/PID, heartbeat, response + CRC, faulty frame, wrong parity) | ok (`host_test/run_tests.sh`), including observer frame output |
| OTA logic (`ota_update.cpp`, pull only) against fakes of the IDF API | ok (mutation tests passed) |
| Syntax check `main.cpp`, `wifi.cpp`, `mqtt_esp.cpp`, `ota_update.cpp` against **own** API stubs | ok — checks typos/types, **not** the actual ESP-IDF API |
| Build with a real ESP-IDF | performed locally by the author (last reported: image 1,291,537 bytes), not possible here |
| Test on ESP32 / CP Plus / heater, real OTA, real rollback | **not performed** |
| Test against a real Home Assistant instance | **not performed** (discovery JSON is checked structurally: well-formedness, unique `unique_id`, largest message 990 bytes) |

Most likely to be adapted in a real build: signatures of the `esp-mqtt`/`esp_netif_sntp` calls in `mqtt_esp.cpp` and `wifi.cpp` as well as the
`esp_https_ota`/`esp_ota_*` calls in `ota_update.cpp`, if an IDF version differs. (The author's last local build, with OTA, MQTT button and ID suffix, ran through; so these files have also been compiled against a real IDF, but nothing of it has been tested on the device yet.)
