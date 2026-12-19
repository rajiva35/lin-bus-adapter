# Master devices: registry, activation, shared LIN bus

[🇩🇪 Deutsch](MASTER_DEVICES.md) | [🇬🇧 English](MASTER_DEVICES.en.md)

In master operation several **master devices** (e.g. a Dometic fridge) can run on the same LIN bus at the same time. This document describes how the firmware manages them.
How to build a new device: [MASTER_HOWTO.en.md](MASTER_HOWTO.en.md).

The master devices of the firmware at a glance (`master list` shows the same table live):

| Id (`dev.<id>`) | Name | LIN line | Frame-IDs | Topic area |
|---|---|---|---|---|
| `dom_rc10` | Dometic RC 10 | 19200 8N1, enhanced, break 13.5 bit | 0x0B 0x0C | `<base>/master/dom_rc10/…` |
| `alde_3020` | Alde Compact 3020 | 19200 8N1, enhanced, break 13.5 bit | 0x1A 0x1B | `<base>/master/alde_3020/…` |
| `alde_3030p` | Alde Compact 3030 Plus | 19200 8N1, enhanced, break 13.5 bit | 0x1A 0x1B | `<base>/master/alde_3030p/…` |
| `thet_t2000` | Thetford T2000 | 19200 8N1, enhanced, break 13.5 bit | 0x00 0x0B 0x0C | `<base>/master/thet_t2000/…` |
| `thet_n4000` | Thetford N4000 | 19200 8N1, enhanced, break 13.5 bit | 0x00 0x0B 0x0C | `<base>/master/thet_n4000/…` |
| `dom_rm10` | Dometic RM 10 | 19200 8N1, enhanced, break 13.5 bit | 0x0B 0x0C | `<base>/master/dom_rm10/…` |

## 1. Principle

* A master device is a **fixed part of the firmware**. Everything device-specific is a `constexpr` in the device's source: name, version, the LIN line
  (baud rate, stop bits, checksum, break, delimiter), the frame IDs it uses and behaviour values such as the polling interval. **None** of this can be changed at runtime.
* **Exactly one value per device** is changeable: the switch `dev.<id>` (on/off), i.e. the key itself. It lives in NVS (`cfg save`), survives an OTA and applies **after `reboot`**.
  The default is **off**; NVS only holds what differs from the default.
* It is changed **only over the USB console** (`cfg`). Not over RS485, not over MQTT or Home Assistant.
* An **inactive** device is treated as if it did not exist: no bus traffic, no MQTT topics, no Home Assistant entities (earlier ones are removed).

## 2. Listing devices: `master`

```
master                 all devices in the firmware (short form)
master list <id>       one device with setting and scheduler counters
```

Example:

```
6 master device(s) in this firmware (adapter role: master)
dom_rc10  Dometic RC 10  v0.1.0
  line: 19200 8N1, enhanced, break 13.5 bit | frame IDs: 0x0B 0x0C
  state: off
...
```

States: `off` · `active` · `active, off after reboot` · `on, active after reboot` · `on, not started (adapter does not run as master)` ·
`on, not started (conflict with <id>)`. The command works in both roles (it shows firmware facts). For an active device `master list <id>` shows the
scheduler counters (see section 6) and **resets them afterwards**: the numbers always cover the interval since the last display (the line names its length, e.g.
`scheduler (last 125 s, reset after display): 250 runs, 0 failed, delay last 1 ms (max 4 ms), longest bus time 52 ms`). This keeps the values small and readable. `master` without an argument shows no counters and resets nothing.

## 3. Several devices: same line, separate frame IDs

Several devices may be active if

1. their **LIN line matches**: baud rate, stop bits, default checksum, break length and delimiter, and
2. their **frame IDs do not overlap** (a 64-bit mask in the descriptor; the diagnostic IDs 60..63 are used by all and do not count).

Echo check, response factor and frame gap (`master.echo`, `master.resp`, `master.gap_ms`) belong to the adapter and apply to all.

Whoever tries to enable a device that does not fit gets a message with the solution at `cfg set`, and the value stays off:

```
cfg set dev.aaa on
Cannot enable 'aaa' (19200 8N1, enhanced, break 13.5 bit): not compatible with enabled device(s): bbb (line 9600 8N2, classic, break 13.5 bit).
Disable those first (cfg set dev.<id> off).
```

Disable the conflicting devices first (`cfg set dev.bbb off`), then enable the new one, `cfg save`, `reboot`. Disabling is always allowed.

**Check at start:** The same rule applies again at start (e.g. when a firmware update changes a device's profile). On a conflict the device that comes first in the table
`main/master_devices.cpp` wins; the others do not start (warning in the log, state `conflict` in `master list`). Nothing is deleted in NVS.
In **safe mode** the defaults apply, so all devices are off and the bus is free for the debugger.

Master devices run only when the adapter runs as **master**. If `dev.<id>` is set but the adapter is a slave (role `slave`, or the master was rejected by the bus check at start),
`master list` shows `not started (adapter does not run as master)`.

## 4. USB debugger and the LIN line

* **Without an active device:** `lin baud/brk/cs` and `master.*` set the line.
* **With an active device** the debugger takes over the line of the active devices (they all share it). `lin status` shows `line set by master device(s): <ids>`.
  `lin baud`, `lin brk bits|delim` and `lin cs` with a value are **refused** with a note (queries without a value still work).
  `cfg set master.baud` etc. stays **stored** but only takes effect when no device is active (a note appears with every such `cfg set`). The devices' values are **never**
  copied into `master.*`, not by `lin echo` and not by `cfg save`.
* `lin echo`, `master.echo`, `master.resp` and `master.gap_ms` stay free.
* Debugger frames that can disturb an active device (`lin tx`, `txrx`, `txtx`, `hdr`) are sent with a warning line. Reading (`lin rx`) does not disturb.

## 5. Home Assistant

The adapter reports **active** master devices only. For **inactive** devices it publishes **empty retained messages** on the entities' discovery topics at every connect
(as with `ota.mqtt` off). This removes earlier created entities from Home Assistant. Every active device appears as its own HA device.
The device `dom_rc10` brings 13 entities, `alde_3020` 17, `alde_3030p` 14, `thet_t2000` 9, `thet_n4000` 13 and `dom_rm10` 9 (lists in [MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md), section 10).

**MQTT topics:** A device that publishes values and accepts commands additionally inherits from `MqttDevice` (`main/master_device_mqtt.h`) and registers in its descriptor (`mqtt_of`). `MasterMqtt` creates
its topics under `<base>/master/<id>/…`, subscribes to the commands, passes them on to the main loop and publishes the values (with retry when the broker does not accept). The device only knows suffixes such as `state` or `power/set`.
Interface and topics of the refrigerator: [MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md), section 10.

**RS485 (`CM`):** A device that can also be operated over RS485 additionally inherits from `Rs485Device` (`main/rs485_device.h`) and registers in its descriptor with a **fixed address** `rs485_id` (1..14 except 13, unique,
never changes) and the hook `rs485_of`. The command `CM` ([RS485.en.md](RS485.en.md)) addresses the device through this number, the device defines its functions itself. Addresses: `dom_rc10` = 1, `alde_3020` = 2, `alde_3030p` = 3, `thet_t2000` = 4, `thet_n4000` = 5, `dom_rm10` = 6. Master 0 is the adapter: `#:CM#` lists the active masters as a bit mask. The slave devices use the same interface (`Rs485Device`) with the command `CS` and a separate address space ([SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md)).

**Note:** While a slave emulation runs in slave operation (`dev.inetbox` on), this clean-up message is not sent. Entities created by an earlier master run
(e.g. those of the refrigerator) then stay there until the adapter is restarted without a switched-on slave device (passive) or as master with the device switched off (`dev.<id>` off).

## 6. Scheduler

Several devices share one bus. In the master task the **scheduler** (`LinMaster::run_devices`, `components/lin_master/lin_scheduler.cpp`) asks all active devices with
`next(now_ms, Slot*)`: what do you want on the bus next? A **slot** is a sequence of 1..8 steps (runs in **one** bus job, no foreign traffic in between),
a **priority** (0 = highest) and the time it was due. The scheduler picks the ready slot with the smallest priority (round robin on a tie), runs
**exactly one** sequence and reports the result with `on_done()`. A device never blocks on the bus itself.

Per device the scheduler counts: sequences run, failed ones, delay (last and largest, start minus due time) and the longest bus time. They appear in
`master list <id>`; on the device this shows whether devices get in each other's way. Every display starts the counters (and the interval) over; they live in RAM only and also start at 0 after every reboot.

Deliberately **not** built: deadlines, estimated bus time, schedules with many frames. The interface (`Slot`) can be extended with such fields later without rewriting the devices.
The debugger still calls `execute()` directly (bus mutex) and is not a registry device.

## 7. Structure in the code

| File | Content |
|---|---|
| `main/master_registry.*` | descriptor (`MasterDeviceDesc`), compatibility, write guard `check_master_enable`, selection `resolve_master_devices`, states, discovery (pure logic) |
| `main/master_devices.*` | table of the devices in this firmware (order = precedence on conflicts) |
| `main/master_device_mqtt.h` | `MqttDevice`: MQTT interface of a device (command suffixes, accept command, deliver values) |
| `main/rs485_device.h` | `Rs485Device`: RS485 interface of a device (meta values, read/write functions, write state) |
| `main/dometic_proto.*` | Dometic refrigerator: protocol as pure functions (decode status, control frame, error texts, JSON, RS485 status word) |
| `main/dometic_fridge.*` | device `dom_rc10`: profile and IDs as `constexpr`, read status, write with SYNC pulse, `MqttDevice`, `Rs485Device` |
| `main/alde_proto.*` | Alde heater (CI bus): protocol as pure functions (decode status, control frame, log-on frame, inputs, JSON, RS485 status word), see [CIBUS_ALDE.en.md](CIBUS_ALDE.en.md) |
| `main/alde_ci.*` | devices `alde_3020` and `alde_3030p`: one code, two descriptors (same frame IDs, mutually exclusive); log-on, read, read-modify-write with read-back, `MqttDevice`, `Rs485Device` |
| `main/alde_discovery.cpp` | Home Assistant discovery of the Alde heater (3020: 17, 3030 Plus: 14 entities) |
| `main/thetford_proto.*` | Thetford refrigerator (CI bus): protocol as pure functions (decode status, control frame, error texts, JSON, RS485 status word), see [CIBUS_THETFORD.en.md](CIBUS_THETFORD.en.md) |
| `main/thetford_fridge.*` | devices `thet_t2000` and `thet_n4000` (class `ThetfordFridge`): one code, two descriptors (same frame IDs, mutually exclusive, also with `dom_rc10`); waking, reading with checksum detection, read-modify-write with read-back, `MqttDevice`, `Rs485Device` |
| `main/thetford_discovery.cpp` | Home Assistant discovery of the Thetford refrigerators (T2000: 9, N4000: 13 entities) |
| `main/dometic_absorber_proto.*` | Dometic absorption refrigerator RM 10 (CI bus): protocol as pure functions (decode status, error texts, JSON, RS485 status word), see [CIBUS_DOMETIC.en.md](CIBUS_DOMETIC.en.md), part 2 |
| `main/dometic_absorber.*` | device `dom_rm10` (class `DometicAbsorber`): read only; reading with checksum detection, `MqttDevice` without commands, `Rs485Device` read only. Its own device next to `DometicFridge` (`dom_rc10`): same frame IDs, different byte layout, mutually exclusive |
| `main/dometic_absorber_discovery.cpp` | Home Assistant discovery of the Dometic absorber (9 entities, all read only) |
| `main/dometic_discovery.cpp` | Home Assistant discovery of the refrigerator |
| `main/master_commands.*` | console command `master` |
| `components/lin_master/lin_profile.h` | `LinProfile`, frame ID masks |
| `components/lin_master/lin_scheduler.cpp` | scheduler, counters |

The **id** has 1..11 characters from `a-z 0-9 _` (starting with a letter) because the key `dev.<id>` may have at most 15 characters (NVS limit, `dev.` is 4 characters). A `static_assert` at the
device breaks the build for an id that is too long.

The switch lives in its own namespace `dev.`; the ids are fixed in the source code. A device key therefore cannot collide with `wifi.enable`, `mqtt.enable` or any other fixed key. A fixed key with the prefix `dev.` is therefore not allowed.

The switch applies to the master role (`cfg list`: "(master device)"). If the same id also appears in the slave table (the same device), it applies in both roles ("(master and slave device)"), see [SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md).
