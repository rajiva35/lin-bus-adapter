# MQTT Interface

[🇩🇪 Deutsch](MQTT_SCHNITTSTELLE.md) | [🇬🇧 English](MQTT_SCHNITTSTELLE.en.md)

This file describes the complete MQTT interface of the LIN bus adapter: for the slave devices the iNet-Box emulation `inetbox` (sections 1 to 9, topic area `slave/truma/`) and the Alde observers (section 11), for the master devices section 10.

**Topic layout.** The adapter has a **base topic** (default `lin_bus_adapter`, fixed in the code, `menuconfig` → *LIN-Bus-Adapter (lba)* → *MQTT*; broker and
credentials via `cfg`, see [USB_DEBUGGER.en.md](USB_DEBUGGER.en.md)). Three areas live below it, separated by role:

| Area | Topic | Content |
|---|---|---|
| Adapter | `<base>/status`, `<base>/info/…`, `<base>/ota/…` | availability, image version, role, Wi-Fi, uptime, OTA (only with `ota.mqtt`). Role independent, also present in master operation. |
| Slave | `<base>/slave/<id>/…` | values (and, depending on the device, commands) of a slave device. `<id>` is the id of the device, **exception:** the iNet-Box emulation `inetbox` lives under `<id>` = `truma`; the Alde observers under `alde_3020` or `alde_3030p`. Slave operation, the Alde observers also in the master role with `alde.tap_pin`. |
| Master | `<base>/master/<id>/…` | values and commands of a master device, e.g. `<base>/master/dom_rc10/…` (section 10). Master operation only and only for active devices. |

Sections 1 to 9 describe the slave device **`inetbox`** (Truma iNet Box, "Truma area" for short). All topics in sections 2 to 6 are given **relative to `<base>/slave/truma/`**, so `heater/room/mode` means `lin_bus_adapter/slave/truma/heater/room/mode`. The adapter topics
are explicitly marked as such in section 2. The Alde observers use their own id (`alde_3020` or `alde_3030p` under `<base>/slave/<id>/…`), accept no commands and use a different topic scheme (section 11); the master devices are in section 10.

## 1. Basic rules

| Topic | Rule |
|---|---|
| Reading states | Subscribe to the respective topic. States are published **retained** (QoS 0), so a new subscriber immediately gets the last value. |
| Sending commands | Publish to `<topic>/set`. State and command share the same prefix: state `heater/room/mode`, command `heater/room/mode/set`. |
| Send commands **not retained** | Retained commands are **deliberately ignored**. Otherwise a retained command would be executed again on every reconnect of the bridge. With `mosquitto_pub` use **no** `-r` for `/set`. |
| Case | Irrelevant for commands (`HEAT`, `heat`, `Heat`), leading/trailing spaces are removed. States are always lower case (exception: `ON`/`OFF`). |
| Switches (binary) | `ON` / `OFF` |
| Numbers | Decimal point, no unit. Integers without decimals (`22`), otherwise one decimal (`21.5`). |
| Unknown | If a numeric value is not available (e.g. water temperature while the CP Plus has not delivered one yet) the payload is the text `unknown`. |
| Temperatures | °C. Decimals in commands are **truncated** (`22.7` → `22`), as in the ESPHome version. Exception air conditioner: **rounded**. |
| Adapter availability | `<base>/status` is `online` as long as the adapter is connected to the broker. If it drops, the broker sets `offline` via the last will (retained, QoS 1). |
| Update rate | The LIN core reports new states every 500 ms; the bridge publishes **changes** only. |
| Command path | A command is not "set" immediately but transmitted to the CP Plus in the next suitable bus cycle. The **state only changes once the CP Plus confirms it** (typically a few seconds). The only exception: the timer parameters (section 5). |
| Acknowledgement | Every command is acknowledged on `command_result` (see 2). This only means "accepted" or "rejected", not "confirmed by the CP Plus". |

### After connecting (order)

1. The bridge subscribes to all `…/set` topics (26) and `<discovery-prefix>/status`.
2. `<base>/status` = `online` (retained, QoS 1).
3. All Home Assistant discovery messages determined so far.
4. All cached states (complete reconciliation after every reconnect).

The heater, timer and clock entities are only published once the CP Plus has delivered the device list (see 7).

## 2. System and diagnostics

| Topic | Values | Description |
|---|---|---|
| `command_result` | `OK <topic>` or `ERROR <topic>: <reason>` | **Not retained.** Acknowledgement of the last command. `<topic>` is the command path without base, e.g. `heater/room/target_temperature/set`. |
| `lin/cp_plus_connected` | `ON`/`OFF` | `ON` if the CP Plus made a request in the last 90 s and no LIN bus fault is present. |
| `lin/bus_fault` | `ON`/`OFF` | Bus fault of the iNet Box emulation, diagnostic entity. The Alde observers have their own (section 11). `ON` when the Truma does not respond (like `lin/cp_plus_connected` = `OFF`) or the LIN stack has a setup error (see [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md)). |
| `info/version` | text | Version of the Truma application layer (`TRUMA_INETBOX_VERSION`), e.g. `1.0.52`. The image version is at `<base>/info/version` (adapter topics, see below). |
| `info/heater_device` | `none`, `combi4`, `vario`, `combi6d`, `other` | Heater type reported by the CP Plus. `combi6d` = Combi D (diesel). |
| `info/aircon_present` | `ON`/`OFF` | The CP Plus reports an air conditioner (Aventa). |

**Adapter topics** (`<base>/…`, **not** under `slave/truma/`; present in slave and master operation, see [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md)):

| Topic | Values | Description |
|---|---|---|
| `<base>/status` | `online`, `offline` | Connection status of the adapter (last will), QoS 1. Counts as availability for **all** HA entities. |
| `<base>/info/version` | text | Version of the running **image** (from `esp_app_desc_t.version`, SemVer; set from `PROJECT_VER` at build time, e.g. `0.1.5`). |
| `<base>/info/slot` | text | Current boot slot (`ota_0`, `ota_1`) from the OTA rollback context. |
| `<base>/info/fw_status` | text | Status of the running image: `new`, `pending_verify`, `confirmed`, `invalid` or `aborted`. |
| `<base>/info/role` | `slave`, `master` | Role actually running on the LIN bus. |
| `<base>/info/role_requested` | `slave`, `master` | Selected role. If it differs from `info/role`, the master was rejected (bus check) or a reboot is pending. |
| `<base>/info/ip` | text | IP address (checked every 10 s). |
| `<base>/ota/start`, `<base>/ota/cancel` | write | Only with `ota.mqtt`: start/cancel an OTA update, payload exactly `PRESS`, retained is ignored, no URL in the command. See [OTA.en.md](OTA.en.md), section 3.1. |
| `<base>/info/ota`, `info/ota_progress`, `info/ota_message` | read | Only with `ota.mqtt`: state (`idle`, `receiving`, `finishing`, `rebooting`, `failed`), progress 0..100 (5 % steps), failure reason/refusal. |
| `<base>/info/wifi_rssi` | number, dBm | Wi-Fi reception. |
| `<base>/info/uptime` | number, seconds | Uptime. |
| `<base>/lin/bus_fault` | `ON`/`OFF` | **Global LIN bus fault (both roles):** at least one **LIN** bus participant reports a fault. The fault pin (LED) and RS485 `#:CL#`, in contrast, show LIN **or** BT (BT: `<base>/bt/bus_fault`). Cause: `<base>/master/<id>/lin/bus_fault` (master device) or `<base>/slave/truma/lin/bus_fault` (slave device `inetbox`), plus `<base>/slave/<id>/lin/bus_fault` of the Alde observer (in both roles while it runs). If there is no such participant (for example a passive slave), the value stays `OFF` and `#:CL#` reports "not available". HA entity "LIN bus fault" on the adapter device. |
| `<base>/bt/bus_fault` | `ON`/`OFF` | **Global BT bus fault (both roles):** at least one BT device reports a fault (`<base>/bt/<id>/bus_fault`). Only present while a BT device runs; otherwise the HA entity "BT bus fault" on the adapter device is removed. See [BT_DEVICES.en.md](BT_DEVICES.en.md). |

Error texts in `command_result`:

| Text | Meaning |
|---|---|
| `invalid <what> '<value>'` | Payload not allowed (the parentheses name the allowed values). |
| `not accepted (no CP Plus data / device not ready)` | The core rejected the command, usually because no status data from the CP Plus is available yet or the device is not reported. |
| `timer status not received yet` | Timer parameters can only be set once the CP Plus has delivered a timer status. |
| `clock function only available as LIN slave …` | Clock commands only work while the slave device `inetbox` is active. |

## 3. Heater (`heater/…`)

### Room

| Topic | Direction | Values | Description |
|---|---|---|---|
| `heater/room/current_temperature` | read | number or `unknown` | Actual room temperature. |
| `heater/room/target_temperature` | read | number | Target temperature, **`0` = room heating off**. |
| `heater/room/target_temperature/set` | write | number | `< 5` (incl. `0`) = **off**, `5`…`29` = target, `≥ 30` = `30`. |
| `heater/room/mode` | read | `off`, `heat` | |
| `heater/room/mode/set` | write | `off`, `heat` | `heat` switches on at **5 °C** if the heater is off; if it is already running nothing happens. `off` = off. |
| `heater/room/fan_mode` | read | `off`, `low`, `medium`, `high` | Fan level as a climate facade. |
| `heater/room/fan_mode/set` | write | `off`, `low`, `medium`, `high` | See table below. For `low`/`medium`/`high` and target temperature `< 5` it is raised to **5 °C**. `off` switches room heating off. |
| `heater/fan_mode` | read | Combi: `off`, `eco`, `high`, `boost`<br>Vario Heat: `off`, `night`, `auto`, `boost` | Same function as `room/fan_mode`, with the original names. |
| `heater/fan_mode/set` | write | `off`, `eco`/`night`, `high`/`auto`, `boost` | Both spellings are always accepted. Effect like `room/fan_mode/set`. |

Fan level mapping:

| `room/fan_mode` | `fan_mode` Combi | `fan_mode` Vario Heat |
|---|---|---|
| `off` | `off` | `off` |
| `low` | `eco` | `night` |
| `medium` | `high` | `auto` |
| `high` | `boost` | `boost` |

### Hot water

| Topic | Direction | Values | Description |
|---|---|---|---|
| `heater/water/current_temperature` | read | number or `unknown` | Actual boiler temperature. |
| `heater/water/target_temperature` | read | `0`, `40`, `60`, `80` | `0` = off, `40` = eco, `60` = high, `80` = boost. |
| `heater/water/target_temperature/set` | write | number | `< 40` = off, `40`…`59` = 40, `60`…`79` = 60, `≥ 80` = 80 (boost). Only these four levels exist. |
| `heater/water/mode` | read | `off`, `heat` | |
| `heater/water/mode/set` | write | `off`, `heat` | `heat` switches on at **40 °C** if the boiler is off. |

### Energy

| Topic | Direction | Values | Description |
|---|---|---|---|
| `heater/energy_mix` | read | `gas` (`diesel` for Combi D), `mix_1`, `mix_2`, `electric_1`, `electric_2` | `mix_1`/`electric_1` = 900 W, `mix_2`/`electric_2` = 1800 W. |
| `heater/energy_mix/set` | write | `gas`, `diesel`, `mix_1`, `mix_2`, `electric_1`, `electric_2` | `gas` and `diesel` are interchangeable (same value on the bus). |
| `heater/electric_power_level` | read | `0`, `900`, `1800` | Power level of the electric heater in W. |
| `heater/electric_power_level/set` | write | `0`…`1800` | Mapped to `0` / `900` / `1800` (`< 900` → 0, `900`…`1799` → 900, `≥ 1800` → 1800). **Coupling:** a level other than 0 automatically switches from `gas` to `mix` (`electric` stays `electric`); level `0` forces `gas`. |

The core always keeps energy mix and power level consistent: `energy_mix/set` with `mix_*`/`electric_*` sets the level, `gas`/`diesel` sets it to 0.

### Binary states (read only)

| Topic | Meaning |
|---|---|
| `heater/room_active` | Room heating has a target. |
| `heater/water_active` | Boiler has a target. |
| `heater/has_error` | Heater reports an error (error code not 0). |
| `heater/energy_gas` | Energy mix = gas/diesel. (`heater/energy_diesel` is the same signal.) |
| `heater/energy_diesel` | see above |
| `heater/energy_mix_1` | Mix, 900 W |
| `heater/energy_mix_2` | Mix, 1800 W |
| `heater/energy_electric` | Electric (any level) |
| `heater/heating_demand` | *Experimental.* Heating demand from PID 0x22 (Combi 4 bus). |
| `heater/mains_power` | *Experimental.* 230 V present (PID 0x16, Combi D legacy protocol only). |

### Diagnostics (read only)

| Topic | Values | Meaning |
|---|---|---|
| `heater/error_code` | number | `high × 100 + low` of the error code, `0` = no error. |
| `heater/operating_status` | number | Raw value of the operating state. |
| `heater/operating_status_text` | text | Operating state as text (e.g. `OFF`). |
| `heater/heating_mode_raw` | number | Raw value of the heating mode. |
| `heater/energy_mix_raw` | number | Raw energy mix value (`1` gas/diesel, `2` electric, `3` mix). |
| `heater/pid22_byte0`, `heater/pid22_byte1` | number | *Experimental.* Raw bytes of PID 0x22. |
| `heater/vent_mode` | number | *Experimental.* Fan value from PID 0x20. |

## 4. Clock (`clock/…`)

| Topic | Direction | Values | Description |
|---|---|---|---|
| `clock/time` | read | `HH:MM:SS` | Time shown by the CP Plus. |
| `clock/sync/set` | write | any (convention: `PRESS`) | Writes the **ESP clock** to the CP Plus clock immediately (local time). |
| `clock/set_time/set` | write | `HH:MM:SS` (also `HH:MM` or `HHMMSS`) | Sets the ESP clock to this time of day and writes it to the CP Plus. **Also works without internet/NTP** (MQTT needs Wi-Fi and a broker; without Wi-Fi use RS485, see [RS485.en.md](RS485.en.md)). The ESP clock keeps its date (without a valid clock the build date is used as a placeholder). |
| `clock/set_time` | read | `HH:MM:SS` | Time last set successfully (state of the HA text field). |
| `clock/from_cp` | read | `ON`/`OFF` | Direction: `ON` = the CP Plus sets the ESP clock, `OFF` = the ESP clock (SNTP or set manually) sets the CP Plus (default). |
| `clock/from_cp/set` | write | `ON`/`OFF` | Switch direction, **stored persistently** (`clock.from_cp`). With `ON` SNTP is not used. |

The clock functions only exist while the slave device `inetbox` is active (otherwise `command_result` = `ERROR …: clock function only available as LIN slave …`).
In Home Assistant *Set Clock* (text field, pattern `HH:MM[:SS]`) and the switch *Clock From CP Plus* appear. The text field is deliberately a `text`
entity like for the timer; Home Assistant now also has an MQTT `time` entity, but only in newer versions. The payload `HH:MM:SS` corresponds to the ISO format a
`time` entity would send as well.

If the direction is **ESP → CP Plus** (default), the bridge additionally synchronizes the CP Plus clock **automatically** (the LIN core does this about 30 s after
initialization, as soon as the bridge has a valid time via NTP; with retries on failure). The **local time** according to the time zone is set (`cfg set tz …`,
default from `menuconfig`). With **CP Plus → ESP** the ESP clock takes over the CP Plus time on the first status frame and afterwards on a deviation of 2 s or
more. The same functions are available via RS485 with `#:Ct…#` ([RS485.en.md](RS485.en.md)).

## 5. Timer (`timer/…`)

The CP Plus needs start, stop and all parameters in **one** telegram. Therefore the bridge works with **staged parameters**:

* The topics `timer/start`, `stop`, `room_temperature`, `heating_mode`, `water_temperature`, `energy_mix` show the parameters that will be sent on activation.
* A command on one of these topics only changes the staged value and is **immediately mirrored optimistically** in the state topic.
* If the timer is **inactive**, nothing happens on the bus. Only `timer/active/set` = `ON` sends all parameters and activates the timer.
* If the timer is **active**, every parameter change is sent **immediately** to the CP Plus (as in the ESPHome example).
* On the first timer status from the CP Plus the staged values are loaded from the CP Plus. While the timer runs the values follow the CP Plus (e.g. a change on
  the control panel); after an own change incoming status messages are not adopted for 5 s so the display does not jump back.
* The staged values are in RAM and are lost on reboot (afterwards they come from the CP Plus again). This differs from the ESPHome example, which kept them in
  flash via `restore_value`.

| Topic | Direction | Values | Description |
|---|---|---|---|
| `timer/active` | read | `ON`/`OFF` | Timer is active in the CP Plus. |
| `timer/active/set` | write | `ON`/`OFF` | `ON` = send parameters and activate, `OFF` = deactivate the timer. |
| `timer/room_active` | read | `ON`/`OFF` | Timer has a room target. |
| `timer/water_active` | read | `ON`/`OFF` | Timer has a boiler target. |
| `timer/start` | read | `HH:MM` | |
| `timer/start/set` | write | `HH:MM` (24 h) | |
| `timer/stop` | read | `HH:MM` | |
| `timer/stop/set` | write | `HH:MM` (24 h) | |
| `timer/room_temperature` | read | number | `0` = room heating off in the timer. |
| `timer/room_temperature/set` | write | `0`…`30` | `1`…`4` is treated like `0` (off) by the core, `≥ 30` = 30. |
| `timer/heating_mode` | read | Combi: `eco`, `high`, `boost`<br>Vario Heat: `night`, `auto`, `boost` | |
| `timer/heating_mode/set` | write | `eco`, `high`, `night`, `auto`, `boost` | Matching the heater type; unsuitable values are replaced by a valid one by the core. |
| `timer/water_temperature` | read | `off`, `eco`, `high`, `boost` | Corresponds to 0 / 40 / 60 / 80 °C. |
| `timer/water_temperature/set` | write | `off`, `eco`, `high`, `boost`, `0`, `40`, `60`, `80` | |
| `timer/energy_mix` | read | like `heater/energy_mix` | |
| `timer/energy_mix/set` | write | like `heater/energy_mix/set` | |

Example: timer 07:00–07:45, room 20 °C, eco, no hot water, diesel:

```bash
mosquitto_pub -t lin_bus_adapter/slave/truma/timer/start/set             -m 07:00
mosquitto_pub -t lin_bus_adapter/slave/truma/timer/stop/set              -m 07:45
mosquitto_pub -t lin_bus_adapter/slave/truma/timer/room_temperature/set  -m 20
mosquitto_pub -t lin_bus_adapter/slave/truma/timer/heating_mode/set      -m eco
mosquitto_pub -t lin_bus_adapter/slave/truma/timer/water_temperature/set -m off
mosquitto_pub -t lin_bus_adapter/slave/truma/timer/energy_mix/set        -m diesel
mosquitto_pub -t lin_bus_adapter/slave/truma/timer/active/set            -m ON      # only now it goes to the CP Plus
```

## 6. Aventa air conditioner (`aircon/…`, `aircon_auto/…`)

These topics are only published or created via discovery if the CP Plus reports an air conditioner (`info/aircon_present` = `ON`). The command topics are
always subscribed.

### Manual (`aircon/…`)

| Topic | Direction | Values | Description |
|---|---|---|---|
| `aircon/mode` | read | `off`, `ventilation`, `cooling`, `heating`, `auto` | |
| `aircon/mode/set` | write | as above | |
| `aircon/vent_mode` | read | `low`, `mid`, `high`, `night`, `auto` | |
| `aircon/vent_mode/set` | write | as above | |
| `aircon/target_temperature` | read | number | Target. **`15`** means "off/not set" (as in the ESPHome version). |
| `aircon/target_temperature/set` | write | number | **Rounded** to whole °C. `< 16` = off, `≥ 31` = 31. |
| `aircon/current_temperature` | read | number or `unknown` | Actual temperature. |
| `aircon/light` | read | `0`…`5` | Brightness level of the lighting. |
| `aircon/light/set` | write | `0`…`5` | |
| `aircon/climate_mode` | read | `off`, `cool`, `heat`, `heat_cool`, `fan_only` | Climate facade for Home Assistant. |
| `aircon/climate_mode/set` | write | `off`, `cool`, `heat`, `heat_cool` (also `auto`), `fan_only` | `cool` = cooling, `heat` = heating, `heat_cool` = auto, `fan_only` = ventilation. |
| `aircon/climate_fan_mode` | read | `auto`, `low`, `medium`, `high` | `night` is reported as `low`. |
| `aircon/climate_fan_mode/set` | write | `auto`, `low`, `medium`, `high` | `medium` = `mid`. |

### CP Plus climate automatic (`aircon_auto/…`, experimental)

As in the original **not confirmed on real hardware**; disabled by default in Home Assistant.

| Topic | Direction | Values | Description |
|---|---|---|---|
| `aircon_auto/active` | read | `ON`/`OFF` | |
| `aircon_auto/mode` | read | `off`, `auto` | |
| `aircon_auto/mode/set` | write | `off`, `auto` | `auto` switches on with the last known target temperature, otherwise **22 °C**. |
| `aircon_auto/target_temperature` | read | number | `0` = off. |
| `aircon_auto/target_temperature/set` | write | number | Rounded to whole °C; `< 18` = off, `≥ 25` = 25. |
| `aircon_auto/current_temperature` | read | number or `unknown` | Room temperature. |

## 7. Home Assistant discovery

Active if *Send Home Assistant MQTT discovery* is enabled in `menuconfig` (default).

* **Topic:** `<discovery-prefix>/<component>/<node_id>/<object_id>/config`, retained, QoS 1. `object_id` is the topic path with `_` instead of `/`, e.g.
  `homeassistant/climate/lin_bus_adapter_truma/heater_room/config`.
* **Devices:** The **adapter** (`identifiers` = node id, name = *device name*, `sw_version` = image version,
  `hw_version` = adapter version, fixed: `manufacturer` = `Rajiva Stevenson`, `configuration_url` = `https://github.com/rajiva35/lin-bus-adapter`) carries
  `info/role`, `info/ip`, `info/wifi_rssi`, `info/uptime`. The image version is in `sw_version`, the adapter version in `hw_version`. The topic `<base>/info/version` also contains the image version (the adapter version is only available as `hw_version` in the device). Every active device is a **device of its own** with `via_device` = adapter: the **Truma** (iNet Box emulation, `identifiers` = `<node_id>_truma`,
  `sw_version` = Truma version) carries all entities of the `slave/truma/` area, master devices and Alde observers appear as `<node_id>_<id>` (sections 10 and 11).
  `unique_id` = `<node_id>_<object_id>` (adapter) or `<node_id>_truma_<object_id>` (Truma); for master devices `<node_id>_<id>_<object_id>`, for Alde observers `<node_id>_<id>_bus_<key>`. The
  topic segment `<node_id>` is also `<node_id>_truma` for the Truma device.
* **Switching MQTT off without deleting the configuration:** `cfg set mqtt.enable off` (immediately, permanent with `cfg save`). The adapter reports `offline` on `<base>/status` first; `mqtt.uri`, `user` and `pass` stay stored. `status` shows `MQTT off (mqtt.enable)`.
* **OTA via MQTT (`ota.mqtt`):** Only when enabled, the buttons *Firmware Update* and *Cancel Firmware Update* (`button`, diagnostic, `command_topic`
  `<base>/ota/start` or `/cancel`, `payload_press` `PRESS`) and the sensors *OTA State*, *OTA Progress*, *OTA Message* are added to the adapter device.
  If `ota.mqtt` is off, none of this is published; entities created earlier are removed with an empty retained message on their discovery topic.
* **Several adapters (`id.suffix`):** With `cfg set id.suffix <name>`, `cfg save`, `reboot` each adapter gets its own identifiers without rebuilding the
  firmware; the value is stored in NVS and survives OTA. With a suffix set, these change: base topic `lin_bus_adapter_<name>`, node id
  `lin_bus_adapter_<name>` (Truma: `lin_bus_adapter_<name>_truma`), device name `LIN-Bus-Adapter <name>`, MQTT client id and hostname
  `lin-bus-adapter-<name>` (`_` becomes `-` in the hostname). Allowed are letters, digits, `-` and `_` (1 to 16 characters, start and end with a letter or
  digit, no spaces). Without a suffix (default) everything stays as in Kconfig. The client id must be unique per broker, otherwise two adapters
  knock each other off the connection. After a change the retained discovery entries of the **old** identifiers stay in the broker (entities "unavailable")
  until they are deleted (`mosquitto_pub -r -n -t <topic>`).
* **Master operation:** the **adapter device** (`info/role`, `info/ip`, `info/wifi_rssi`, `info/uptime`, additionally `lin/bus_fault`) is created in both roles, even if no master device
  exists yet. In master operation the adapter subscribes to `<discovery-prefix>/status` for this and resends after every (re)connect and on Home Assistant's
  "online" message: first `<base>/status`, then the discovery, then the `info/…` values. The **Truma** entities exist only in slave operation **and only with `dev.inetbox` switched on** ([SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md)); the entities
  of master devices (e.g. Dometic) are added together with the devices: only **active** devices (`dev.<id>`) are reported, devices reported earlier and now inactive are removed with empty retained discovery messages ([MASTER_DEVICES.en.md](MASTER_DEVICES.en.md), section 5).
* **Availability:** `<base>/status` (`online`/`offline`) applies to all devices; the Alde observers additionally have their own `availability` (section 11).
* **Unknown values:** numeric sensors and climate actual temperatures have a `value_template` that displays the payload `unknown` as "unknown".
* **Resending:** after every (re)connect and when Home Assistant sends its "online" message on `<discovery-prefix>/status`.
* **Removing entities:** send an empty retained payload to the respective `…/config` topic, e.g.
  `mosquitto_pub -r -n -t homeassistant/sensor/lin_bus_adapter/info_ip/config`.

### When do the entities appear?

| Group | Time |
|---|---|
| Adapter device (`info/…`) | immediately after connecting, in both roles |
| Bus status of the Truma (`lin/…`, `info/version`, …) | immediately after connecting (slave operation only, `inetbox` only) |
| Heater, timer, clock | as soon as the CP Plus has delivered the device list (heater type known) |
| Air conditioner | as soon as the CP Plus reports an air conditioner |
| Alde observers (`slave/alde_…`) | values after the first received value, `lin/bus_fault` immediately (section 11) |
| Master devices | immediately after connecting, active devices only (section 10) |

The timing is deliberately deferred because options depend on the type: Combi vs. Vario Heat (fan levels `eco/high/boost` vs. `night/auto/boost`) and gas vs.
diesel (`gas`/`diesel` in the energy mix). If the type changes after the first publication (different CP Plus) the discovery topics must be deleted and the
bridge restarted.

### Entities created

| HA type | Entities |
|---|---|
| `climate` | *Room* (`heater/room`, modes off/heat, fan off/low/medium/high, 5–30 °C), *Water* (`heater/water`, off/heat, 40–80 °C in steps of 20), *Aircon* (`aircon`, off/cool/heat/heat_cool/fan_only, fan auto/low/medium/high, 16–31 °C), *Aircon Auto* (`aircon_auto`, experimental, disabled by default) |
| `sensor` | room/water temperature, aircon temperature, error code, operating state (number/text), CP Plus clock, iNet Box software, heater type, IP, Wi-Fi signal, uptime; disabled: raw values, PID 22 bytes, vent mode |
| `binary_sensor` | CP Plus connected, LIN bus fault, room/water heating active, heater error, energy mix (gas **or** diesel depending on type, mix 1/2, electric), timer room/water, air conditioner present; disabled: heating demand, 230 V, aircon auto active |
| `number` | room target (0–30), water target (0–80, step 20), electric power (0–1800, step 900), timer room temperature (0–30), aircon target (15–31), aircon light (0–5); disabled: aircon auto target |
| `select` | fan (heater type dependent), energy mix, timer fan, timer water, timer energy mix, aircon mode, aircon fan |
| `switch` | Timer (`timer/active`), Clock From CP Plus (`clock/from_cp`) |
| `text` | Timer Start, Timer Stop (pattern `HH:MM`), Set Clock (pattern `HH:MM[:SS]`) |
| `button` | Sync CP Plus clock |

Note on display: the climate entities show the target as "unknown" while the respective heater/air conditioner is switched off (target `0` or `15`); this matches
the behaviour of the ESPHome climate entities.

**Remove only what was published:** the adapter remembers in NVS for which discovery topics it sent content and sends a removal only for those (device switched off, slot freed). A topic is forgotten only after the
broker has confirmed the removal. Without a stored state (first start with this function, erased flash) it sends all removals once. If those do not reach the broker after an erased flash, entries of devices
that are off stay; you can delete them in Home Assistant. At log level `debug`, `status` shows the number of remembered entries and of skipped removals.

## 8. Examples

```bash
# Read everything
mosquitto_sub -v -t 'lin_bus_adapter/#'

# Room heating to 21 °C, fan boost (example for the Truma area: <base>/slave/truma/…)
mosquitto_pub -t lin_bus_adapter/slave/truma/heater/room/target_temperature/set -m 21
mosquitto_pub -t lin_bus_adapter/slave/truma/heater/fan_mode/set -m boost

# Room heating off (also example for the Truma area)
mosquitto_pub -t lin_bus_adapter/slave/truma/heater/room/mode/set -m off

# Hot water boost (80 °C) (Truma area)
mosquitto_pub -t lin_bus_adapter/slave/truma/heater/water/target_temperature/set -m 80

# Gas + 900 W extra (Truma area)
mosquitto_pub -t lin_bus_adapter/slave/truma/heater/energy_mix/set -m mix_1

# Set the CP Plus clock (transfer ESP clock) or set a time, also without internet/NTP (Truma area)
mosquitto_pub -t lin_bus_adapter/slave/truma/clock/sync/set -m PRESS
mosquitto_pub -t lin_bus_adapter/slave/truma/clock/set_time/set -m 13:45:00

# The CP Plus sets the ESP clock (SNTP off) (Truma area)
mosquitto_pub -t lin_bus_adapter/slave/truma/clock/from_cp/set -m ON

# Watch acknowledgements
mosquitto_sub -v -t lin_bus_adapter/slave/truma/command_result
```

The topics of the slave devices all lie under `<base>/slave/<id>/…`. The iNet Box emulation is the case `<id>` = `truma`; the Alde observers have their own case (`<id>` = `alde_3020` or `alde_3030p`, see section 11).

## 9. Troubleshooting

| Symptom | Cause / remedy |
|---|---|
| No heater entities in HA | The CP Plus has not delivered the device list yet: check `lin/cp_plus_connected` and `info/heater_device`, check LIN wiring/driver. |
| Command has no effect, `command_result` = `OK …` | The command was accepted, the CP Plus has not (yet) adopted it. Watch the state topic. |
| `ERROR …: not accepted …` | No status data from the CP Plus yet (heater type unknown). |
| Nothing happens on a `…/set` command, no acknowledgement | The command was sent **retained** (ignored) or the topic is misspelled. |
| After a bridge reboot values only become current after a few seconds | Normal: cached states come first, current values only after the first CP Plus frames. |

## 10. Master devices (`master/<id>/…`)

The same functions are available purely passively without events over RS485 (`#:CM…#`, [RS485.en.md](RS485.en.md)). Changes made there appear here like any change on the device.

In master operation every **active** master device with an MQTT interface provides its values under `<base>/master/<id>/…` (`<id>` is the id of the device, e.g. `dom_rc10`; it becomes active with `dev.<id>`,
see [MASTER_DEVICES.en.md](MASTER_DEVICES.en.md)). In Home Assistant it appears as its own device `<node_id>_<id>`, linked to the adapter. The rules of section 1 apply accordingly:
commands on `…/set`, **not retained** (retained commands are ignored), case does not matter.

Every master device with MQTT has these topics (relative to `<base>/master/<id>/`):

| Topic | Direction | Content |
|---|---|---|
| `state` | state | all values as one JSON object, retained (QoS 0), only on change, complete after every reconnect |
| `availability` | state | `online` / `offline`, retained: whether the device answers on the bus |
| `lin/bus_fault` | state | `ON` / `OFF`, retained, only on a change (always after a reconnect): bus fault of **this** device (last sequence ended with `TIMEOUT`, `CHECKSUM`, `ECHO_ERROR` or `UART_ERROR`, cleared by the next successful sequence of this device). A device with MQTT gets it automatically; the global value is `<base>/lin/bus_fault` |
| `<name>/set` | command | the commands of the device (see there), not retained |
| `command_result` | acknowledgement | one line per command, not retained: `OK master/<id>/<name>/set` or `ERROR master/<id>/<name>/set: <reason>` (path without base topic) |

### Dometic RC 10 (`master/dom_rc10/…`)

The adapter reads the status of the refrigerator every 2 seconds and publishes changes. If the refrigerator does not answer three times in a row it is `offline`; with the first valid status it is `online` again. The `state` is also published if no status was ever read (refrigerator not reachable): `diagnostics.alive` is `offline`, `diagnostics.error` is `No response from fridge`.
The values come from frame `0x0C`, see [CIBUS_DOMETIC.en.md](CIBUS_DOMETIC.en.md).

Example for `state`:

```json
{"status":{"power_on":true,"power_source":"DC12","user_mode":"performance","set_step":3,"compressor_on":true,"condenser_fan_on":true,"door_status":false},
 "diagnostics":{"alive":"online","error_code":0,"error":"none","fan1_available":true,"fan2_available":false,"lock":false,"c_mode":true,"sync":false,"page":0}}
```

| Field | Values |
|---|---|
| `status.power_on` | `true` = switched on |
| `status.power_source` | `AC`, `DC12`, `DC24`, `unknown` |
| `status.user_mode` | `performance`, `silent`, `turbo`, `unknown` |
| `status.set_step` | cooling level 1 to 5 (0 = not read plausibly) |
| `status.compressor_on`, `status.condenser_fan_on` | compressor or condenser fan running |
| `status.door_status` | `true` = door open |
| `diagnostics.alive` | `online` / `offline` (like `availability`; with `offline`, `status` holds the values read last, or the defaults if no status was ever read) |
| `diagnostics.error_code`, `diagnostics.error` | error code 0 to 127 and plain text (`none`, `W04 No connection to CI master`, `unknown` for codes that are not described). Texts are always English. With `offline` the text is `No response from fridge`, the code stays the one read last (0 if no status was read). |
| `diagnostics.fan1_available`, `diagnostics.fan2_available` | fan 1 / 2 present |
| `diagnostics.lock`, `diagnostics.c_mode`, `diagnostics.sync`, `diagnostics.page` | bits from status byte D7 (read only), side 0 to 3 |

Commands:

| Topic | Payload | Effect |
|---|---|---|
| `power/set` | `ON`, `OFF` | switch the refrigerator on or off |
| `mode/set` | `performance`, `silent`, `turbo` | operating mode |
| `setting/set` | `1` to `5` | cooling level |

Course of a command: the adapter first reads the status fresh, changes only what is wanted, sends it with the SYNC pulse and reads back to check (at most three attempts). Several commands in quick succession
are combined into one write. If the target value is already reached nothing is written and `OK` is acknowledged. The acknowledgement `OK` means: the refrigerator reports the new value.

Reasons for `ERROR`:

| Reason | Meaning |
|---|---|
| `offline` | the refrigerator does not answer; nothing is kept in reserve |
| `invalid value` | invalid payload (e.g. `setting/set` with `6`) |
| `no status` | the fresh status before writing could not be read; nothing was written |
| `not applied` | after three attempts the refrigerator does not report the value |

**Home Assistant entities** (device "Dometic RC 10"):

| Type | Name | Source |
|---|---|---|
| Switch | Power | `status.power_on`, command `power/set` |
| Select | Mode, Setting | `status.user_mode` / `status.set_step`, commands `mode/set` / `setting/set` |
| Binary sensor | Compressor running (icon `mdi:fridge-industrial`), Door, Condenser fan running (icon `mdi:fan`) | `status.compressor_on`, `status.door_status`, `status.condenser_fan_on` |
| Binary sensor | Online | `diagnostics.alive` |
| Binary sensor (diagnostic) | Fan 1 present, Fan 2 present | `diagnostics.fan1_available`, `diagnostics.fan2_available` |
| Binary sensor (diagnostic) | LIN bus fault | `lin/bus_fault` (own topic, depends only on the adapter) |
| Sensor | Power source, Error | `status.power_source`, `diagnostics.error` |
| Sensor (diagnostic) | Error code | `diagnostics.error_code` |

`lock`, `c_mode`, `sync` and `page` have no entity, they appear only in the JSON. All entities except "Online", "Error" and "LIN bus fault" additionally depend on `availability` and count as unavailable with `offline`; "Online", "Error" and "LIN bus fault" depend
only on the adapter (`<base>/status`).

Examples:

```
mosquitto_sub -v -t 'lin_bus_adapter/master/dom_rc10/#'
mosquitto_pub -t lin_bus_adapter/master/dom_rc10/power/set   -m OFF
mosquitto_pub -t lin_bus_adapter/master/dom_rc10/mode/set    -m silent
mosquitto_pub -t lin_bus_adapter/master/dom_rc10/setting/set -m 4
```

### Alde Compact 3020 / 3030 Plus (`master/alde_3020/…`, `master/alde_3030p/…`)

Both devices have the same topics; they exclude each other (one heater). The adapter reads the status (frame `0x1B`) every second and publishes changes. If the heater does not answer three times in a row it is `offline`;
with the first valid status it is `online` again. While it is offline the log-on frame precedes every read. Frames, assumptions and model differences: [CIBUS_ALDE.en.md](CIBUS_ALDE.en.md). **Both devices are untested on the bus.**

Example for `state` (3030 Plus):

```json
{"status":{"panel_on":true,"zone1_temp":21.5,"zone1_setpoint":20.0,"outdoor_temp":5.0,"gas_on":false,"gas_valve_open":false,"electric_power":"off","water_mode":"normal","pump_running":true,"ac_available":true,"error":false},
 "diagnostics":{"alive":"online","panel_busy":false}}
```

| Field | Values |
|---|---|
| `status.panel_on` | `true` = panel on |
| `status.zone1_temp`, `status.outdoor_temp` | degrees Celsius, `null` without a valid value (no sensor, out of range) |
| `status.zone1_setpoint` | setpoint 5.0 to 30.0 in 0.5 steps, `null` without a valid value |
| `status.gas_on` | gas requested |
| `status.gas_valve_open` | feedback from the heater (not writable) |
| `status.electric_power` | `off`, `1kW`, `2kW`, `3kW` |
| `status.water_mode` | `off`, `normal`, `boost`, on the 3020 also `auto` (on the 3030 Plus a value read as auto counts as `normal`) |
| `status.pump_running`, `status.ac_available`, `status.error` | pump running, mains voltage (AC) present, error (no code) |
| `status.zone2_temp`, `status.zone2_setpoint`, `status.ac_auto` | **3020 only** |
| `diagnostics.alive` | `online` / `offline` (like `availability`; when `offline`, `status` holds the values read last) |
| `diagnostics.panel_busy` | panel busy (read only) |

Commands:

| Topic | Payload | Effect |
|---|---|---|
| `panel/set` | `ON`, `OFF` | switch the panel on or off |
| `setpoint/set` | `5` to `30`, multiples of 0.5 only (`20`, `20.5`) | setpoint zone 1 |
| `gas/set` | `ON`, `OFF` | request gas |
| `electric/set` | `off`, `1kW`, `2kW`, `3kW` (also `0` to `3`) | electric power |
| `water/set` | `off`, `normal`, `boost`, on the 3020 also `auto` | hot water |
| `setpoint2/set` | like `setpoint/set` | setpoint zone 2 (**3020 only**) |
| `ac_auto/set` | `ON`, `OFF` | AC auto (**3020 only**) |

How a command runs: the adapter first reads the status fresh, changes only what was asked, sends the complete control frame and reads back after 300 ms to check (at most three tries). Several commands
in quick succession are merged into one frame. If the target is already reached nothing is written and it is acknowledged with `OK`. The adapter never sends by itself (no heartbeat).

Reasons for `ERROR`:

| Reason | Meaning |
|---|---|
| `offline` | The heater does not answer; nothing is held in reserve |
| `invalid value` | Invalid payload (e.g. `setpoint/set` with `20.3` or `31`) |
| `not supported` | The value does not exist on this model (`water/set` with `auto` on the 3030 Plus) |
| `no status` | The fresh status before writing could not be read; nothing was written |
| `bus error` | The control frame did not reach the bus after three tries |
| `not applied` | After three tries the heater does not report the value |

**Home Assistant entities** (device "Alde Compact 3020" or "Alde Compact 3030 Plus"; 3020: 17, 3030 Plus: 14):

| Type | Name | Source |
|---|---|---|
| Switch | Panel, Gas, (3020: AC auto) | `status.panel_on`, `status.gas_on`, `status.ac_auto`; commands `panel/set`, `gas/set`, `ac_auto/set` |
| Number | Setpoint, (3020: Setpoint zone 2) | `status.zone1_setpoint`, `status.zone2_setpoint`; 5 to 30 °C, step 0.5 |
| Select | Electric power, Water mode | `status.electric_power`, `status.water_mode`; commands `electric/set`, `water/set` |
| Sensor | Temperature, Outdoor temperature, (3020: Temperature zone 2) | `status.zone1_temp`, `status.outdoor_temp`, `status.zone2_temp` |
| Binary sensor | Gas valve open (`mdi:valve`), Pump running (`mdi:pump`), AC power available, Error, Panel busy (diagnostic), Online | `status.gas_valve_open`, `status.pump_running`, `status.ac_available`, `status.error`, `diagnostics.panel_busy`, `diagnostics.alive` |
| Binary sensor | LIN bus fault (diagnostic) | `lin/bus_fault` of this device |

### Thetford T2000 / N4000 (`master/thet_t2000/…`, `master/thet_n4000/…`)

Both devices have almost the same topics; they exclude each other (one refrigerator), as do they with `dom_rc10` (same frame IDs). The adapter reads the status (frame `0x0C`) every 5 s and publishes changes.
If the refrigerator does not answer three times in a row it is `offline`; with the first valid status it is `online` again. While it is offline a wake header precedes every read. Frames, assumptions and differences between the models:
[CIBUS_THETFORD.en.md](CIBUS_THETFORD.en.md). **Both devices are untested on a bus.**

Example for `state` (N4000):

```json
{"status":{"power_on":true,"mode":"dc12","night":false,"fridge_level":3,"freezer_level":1,"dc_voltage":12.9,"ac_voltage":0,"d_plus":true,"door_heater":false},
 "diagnostics":{"alive":"online","error_code":0,"error":"none","frame":"05 02 40 00 00 81 00 00"}}
```

| Field | Values |
|---|---|
| `status.power_on` | `true` = on (operating mode auto, gas, 12 V or 230 V) |
| `status.mode` | `off`, `auto`, `gas`, `dc12`, `ac230`, `unknown` (on the T2000 only `off` and `auto`) |
| `status.night` | night mode (`true` only while the device is running) |
| `status.fridge_level`, `status.freezer_level` | level 1 to 5, `0` = implausible value read |
| `status.dc_voltage` | on-board voltage in volts (byte 5 × 0.1) |
| `status.ac_voltage` | mains voltage in volts, **N4000 only** (`0` = none reported) |
| `status.d_plus`, `status.door_heater` | D+ signal, door heater, **N4000 only** |
| `diagnostics.alive` | `online` / `offline` (like `availability`; while `offline`, `status` holds the values read last) |
| `diagnostics.error_code`, `diagnostics.error` | error code (byte 3) and text (table in [CIBUS_THETFORD.en.md](CIBUS_THETFORD.en.md), section 4); while `offline` the text is `No response from fridge` |
| `diagnostics.frame` | the raw frame read last as hex (empty until one has been read), for captures |

Commands:

| Topic | Payload | Effect |
|---|---|---|
| `power/set` | `ON`, `OFF` | switch on or off (switching on: auto) |
| `night/set` | `ON`, `OFF` | night mode (while the device is off only together with switching on) |
| `fridge_level/set` | `1` to `5` | fridge level |
| `freezer_level/set` | `1` to `5` | freezer level |
| `mode/set` | `off`, `auto`, `gas`, `dc12`, `ac230` (**N4000 only**) | operating mode; `off` switches off, everything else switches on |
| `door_heater/set` | `ON`, `OFF` (**N4000 only**) | door heater |

Sequence of a command: The adapter first reads the status fresh, changes only what was requested, sends the complete control frame and reads back after 1 s to check (at most three tries). Several commands in quick
succession are merged into one frame. If the target value is already set, nothing is written and `OK` is returned. The adapter never sends on its own (no heartbeat).

Reasons for `ERROR`:

| Reason | Meaning |
|---|---|
| `offline` | The refrigerator does not answer; nothing is held in reserve |
| `invalid value` | Invalid payload (e.g. `fridge_level/set` with `6`) |
| `fridge is off` | Night mode switched on although the refrigerator is off and not switched on at the same time |
| `no status` | The fresh status before writing could not be read; nothing was written |
| `bus error` | The control frame did not get onto the bus after three tries |
| `not applied` | After three tries the refrigerator does not report the value |

**Home Assistant entities** (device "Thetford T2000" or "Thetford N4000"; T2000: 9, N4000: 13):

| Type | Name | Source |
|---|---|---|
| Switch | Power, Night mode, (N4000: Door heater) | `status.power_on`, `status.night`, `status.door_heater`; commands `power/set`, `night/set`, `door_heater/set` |
| Select | Fridge level, Freezer level, (N4000: Mode) | `status.fridge_level`, `status.freezer_level`, `status.mode`; commands `fridge_level/set`, `freezer_level/set`, `mode/set` |
| Sensor | DC voltage, (N4000: AC voltage), Error | `status.dc_voltage`, `status.ac_voltage`, `diagnostics.error` |
| Sensor (diagnostic) | Error code | `diagnostics.error_code` |
| Binary Sensor | Online, (N4000: D+ signal) | `diagnostics.alive`, `status.d_plus` |
| Binary Sensor (diagnostic) | LIN bus fault | `lin/bus_fault` (own topic, depends only on the adapter) |

`diagnostics.frame` has no entity, it is only in the JSON. All entities except "Online", "Error" and "LIN bus fault" also depend on `availability`.

### Dometic RM 10 (`master/dom_rm10/…`)

Absorption refrigerator of the 10 series. **Read only**: there are no command topics and no `command_result`. It excludes the other refrigerator devices (`dom_rc10`, `thet_t2000`, `thet_n4000`) and they exclude it (same frame IDs).
The adapter reads the status (frame `0x0C`) every second and publishes changes. If the refrigerator does not answer three times in a row it is `offline`; with the first valid status it is `online` again.
Frames, assumptions and checklist: [CIBUS_DOMETIC.en.md](CIBUS_DOMETIC.en.md), part 2. **Untested on a bus.**

Example for `state`:

```json
{"status":{"power_on":true,"mode":"auto","active_source":"ac230","level":4,"door_open":false},
 "diagnostics":{"alive":"online","error_code":0,"error":"none","frame":"19 04 02 00 06 15 00 00"}}
```

| Field | Values |
|---|---|
| `status.power_on` | `true` = on (mode auto, gas, 12 V or 230 V) |
| `status.mode` | selected mode: `off`, `auto`, `gas`, `dc12`, `ac230`, `unknown` |
| `status.active_source` | energy source in use (**assumption**, [CIBUS_DOMETIC.en.md](CIBUS_DOMETIC.en.md) part 2, no. 4): `none`, `gas`, `dc12`, `ac230` |
| `status.level` | level 1 to 5, `0` = implausible value read |
| `status.door_open` | door open |
| `diagnostics.alive` | `online` / `offline` (like `availability`; while `offline`, `status` holds the values read last) |
| `diagnostics.error_code`, `diagnostics.error` | error code (byte 3) and text: `none`, `12 V cables disconnected` (6), `No gas` (50), otherwise `unknown`; while `offline` the text is `No response from fridge` |
| `diagnostics.frame` | the raw frame read last as hex (empty until one has been read), for captures |

**Home Assistant entities** (device "Dometic RM 10", 9 of them, all read only):

| Type | Name | Source |
|---|---|---|
| Binary Sensor | Power, Door, Online | `status.power_on`, `status.door_open`, `diagnostics.alive` |
| Sensor | Mode, Level, Error | `status.mode`, `status.level`, `diagnostics.error` |
| Sensor (diagnostic) | Active source, Error code | `status.active_source`, `diagnostics.error_code` |
| Binary Sensor (diagnostic) | LIN bus fault | `lin/bus_fault` (own topic, depends only on the adapter) |

`diagnostics.frame` has no entity, it is only in the JSON. All entities except "Online", "Error" and "LIN bus fault" also depend on `availability`.

## 11. Alde observer (`slave/alde_3020/…`, `slave/alde_3030p/…`)

When the adapter runs as a **slave** and `dev.alde_3020` or `dev.alde_3030p` is on (see [SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md)), it only listens to the internal 9600 baud bus of the Alde heater and publishes the decoded
values under `<base>/slave/<id>/…`. The adapter sends nothing. This is the counterpart of section 10: same id, other role. In the master role the same topics exist when `alde.tap_pin` is set ([CIBUS_ALDE.en.md](CIBUS_ALDE.en.md), section 9). In Home Assistant a device `<node_id>_<id>` appears, linked to the adapter.
Frames, units and limits of the values: [CIBUS_ALDE.en.md](CIBUS_ALDE.en.md), section 7. **The observer is untested on the bus.**

| Topic | Direction | Content |
|---|---|---|
| `state` | state | All values received so far as one JSON object, retained (QoS 0), at most once per second and only on change, complete after every reconnect and after Home Assistant restarts |
| `availability` | state | `online` while valid frames arrive; `offline` when no valid frame came for 30 s (bus silent, for example control panel disconnected); retained |
| `lin/bus_fault` | state | `ON`/`OFF`, retained. `ON` when no valid frame came for 30 s, counted from the start as long as none has come (same timeout as `availability`). Diagnostic entity "LIN bus fault" from the start; its availability depends on the adapter only (`<base>/status`), so it stays visible when the bus is silent. Feeds into the global `<base>/lin/bus_fault`. |

There are no command topics.

Keys in `state` (a key only appears in the JSON once its value has been received for the first time):

| Key | Value | 3020 HE | 3030 Plus |
|---|---|---|---|
| `glycol_temp` | glycol, °C | yes | yes |
| `hot_water_temp` | hot water, °C | no | yes |
| `heat_command` | heat command, °C (setpoint only without active air conditioning) | yes | no |
| `hot_water_target` | hot water target, °C (0 = off) | yes | no |
| `room_temp` | room temperature, °C | yes | no |
| `hot_water_boost` | `true` / `false` | yes | no |
| `gas_on` | `true` / `false` | yes | no |
| `electric_allowed` | permitted electric power, W | yes | no |
| `electric_applied` | applied electric power, W | yes | no |
| `pcb_temp` | PCB temperature, °C | yes | no |
| `water_temp` | water temperature, °C | yes | no |
| `battery_voltage` | battery voltage, V | yes | no |
| `mains_current` | mains current, A | yes | no |
| `burner_fan` | burner fan, rpm | yes | no |

Example (3030 Plus): `{"glycol_temp":45.2,"hot_water_temp":57.2}`

**Home Assistant entities:** An entity only appears once its value has been received for the first time. A model that does not deliver a value never gets that entity. All of them use the availability of the adapter and of
the observer. The names are `Glycol temperature`, `Hot water temperature`, `Heat command`, `Hot water target`, `Room temperature`, `Hot water boost` (binary sensor), `Gas` (binary sensor),
`Electric power allowed`, `Electric power applied`, `PCB temperature` (diagnostic), `Water temperature`, `Battery voltage` (diagnostic), `Mains current` and `Burner fan`. Unique id `<node_id>_<id>_bus_<key>`, discovery topic
`<discovery_prefix>/sensor/<node_id>_<id>/bus_<key>/config` (`binary_sensor` for the two binary sensors).

| Symptom | Cause / remedy |
|---|---|
| No entities, `availability` = `online` | Wrong model switched on (the same frame ID has different content on the 3020 HE and the 3030 Plus) or the values are outside the limits. `slave.observer on` shows the frames in the log. |
| No entities, `availability` missing | No valid frames arrive: check wiring, LIN transceiver and line (3020 HE: 9600 8N2, 3030 Plus: 9600 8N1, enhanced). `slave.observer on` shows what arrives. After 30 s `lin/bus_fault` goes `ON`. |
| `availability` = `offline` | No valid frame for 30 s: control panel disconnected or bus silent. The values stay in `state`, the value entities are unavailable in Home Assistant. At the same time `lin/bus_fault` goes `ON` (also shortly after the start if no frame ever came). |

## 12. BT devices (`bt/<id>/…`)

Each **active** BT device with an MQTT interface provides its values under `<base>/bt/<id>/…` (`<id>` is the identifier of the device; it becomes active with `dev.<id>` and `<id>.mac`, see [BT_DEVICES.en.md](BT_DEVICES.en.md)).
This holds **in every role**, also in slave operation with `inetbox`. In Home Assistant it appears as its own device `<node_id>_<id>`, linked to the adapter. The rules and the topics `state`, `availability`, `<n>/set` and `command_result`
are those of the master area (section 10, with `bt/<id>` instead of `master/<id>`); the bus fault is called **`bt/<id>/bus_fault`** here (not `lin/bus_fault`), `ON`/`OFF`, retained, only on change. The values of a device
are described with the device. The same functions exist over RS485 (`#:CA…#` and `#:Ca…#`, [RS485.en.md](RS485.en.md)).
