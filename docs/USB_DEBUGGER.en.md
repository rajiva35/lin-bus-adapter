# USB Debugger and Runtime Configuration

[🇩🇪 Deutsch](USB_DEBUGGER.md) | [🇬🇧 English](USB_DEBUGGER.en.md)

Everything that can be operated and configured through the USB console (UART0) is described on this page. Settings that are **only** available through
`menuconfig` are described in [CONFIG.en.md](CONFIG.en.md).

## 1. Connection and operation

* USB serial of the board, baud rate according to `CONFIG_ESP_CONSOLE_UART_BAUDRATE`. One command per line.
* Every output line starts with `[DBG] `. Typed characters are echoed (Kconfig `LBA_CONSOLE_ECHO`); backspace and arrow keys are handled. Command names
  are not case sensitive.
* The console is only reachable via USB. It can be disabled completely with `LBA_ENABLE_CONSOLE`.

## 2. Commands

| Command | Effect |
|---|---|
| `help` | all commands |
| `status` | role, uptime, heap (free, minimum, largest block), firmware (version, slot, confirmation), reason of the last restart, **log (on/off, current and maximum possible level)**, Wi-Fi/MQTT (on/off, connected)/OTA, unsaved `cfg` changes, **safe mode notice** (start protection), **free stack of all own tasks** (see below) |
| `role` / `role set master\|slave` | show/store the role (effective after `reboot`) |
| `reboot` | restart |
| `ota` / `ota start` / `ota cancel` | **OTA update over Wi-Fi** (from GitHub or the fixed URL, see [OTA.en.md](OTA.en.md)): show status, start, cancel. Needs Wi-Fi (`wifi.enable`), but neither RS485 nor MQTT. It cannot install an image by hand via USB (deliberately) |
| `pin` / `pin <gpio>` / `pin <gpio> out\|in\|high\|low\|pulldown` | **Pin debugger:** show and change free GPIO pins, both roles, **nothing is saved**, see section 2a |
| `factory-reset` / `factory-reset confirm` | **Factory settings:** erases the entire NVS storage (role, all `cfg` values, Wi-Fi/MQTT credentials, `ota.token`) and restarts. Without `confirm` only a warning is shown. Afterwards the adapter behaves like freshly flashed (role per Kconfig, Wi-Fi off). Firmware and OTA slots are kept. USB only, not available via RS485 |
| `log on\|off` | log messages on/off (debugger output stays). `on` returns to the startup level `LBA_LOG_DEFAULT_LEVEL` |
| `log level none\|error\|warn\|info\|debug\|verbose [lin\|truma\|all\|<tag>]` | set the runtime log level (ESP-IDF scale). Without a tag for all components (see below for third-party components), otherwise only for the tag: `lin` = LIN core, `truma` = Truma application layer, or any tag. What the LIN core reports at all is fixed at compile time by `LBA_LIN_CORE_LOG_LEVEL` ([CONFIG.en.md](CONFIG.en.md)). The observer's frames appear as INFO, a lower level deliberately suppresses them |
| `log level save [off]` | saves the **current overall level** for software restarts: it applies again after `reboot`, an update, a crash (panic) and a watchdog restart, not after power-off or the reset button (the value lives in RTC RAM). Settings of single tags are not saved. `log level save off` removes it. `status` shows the saved level in the log line; at startup the firmware reports when it restored it. |
| `cfg …` | runtime configuration, see section 4 |
| `lin …` | LIN master, see section 3 (master operation only) |
| `slave` / `slave list <id>` | **Slave devices** of the firmware (id, fixed LIN line, state; with `<id>` also the setting). Both roles. See [SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md) |
| `slave resp set <id> <byte> […]` / `del <id>` / `clear` / `list` | **fixed responses of the debug slave** (`dev.dbg_slave`, role slave): it answers the header of the id with this data (1 to 8 bytes hex), so a master can be developed without a real device. `list` shows the table and the counters (echo ok/missing/differs, longest time PID to send). RAM only. See [SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md), section 7 |
| `master` / `master list <id>` | **Master devices** of the firmware (id, fixed LIN configuration, frame IDs, state; with `<id>` also the setting and scheduler counters). Both roles. See [MASTER_DEVICES.en.md](MASTER_DEVICES.en.md) |

At `info` (normal operation) only the adapter and its own components report; NimBLE, Wi-Fi, PHY and other parts of ESP-IDF show warnings and errors only. Their technical messages appear from `debug`, the messages of the MQTT queue (`outbox`) only at `verbose`.

## 2a. Pin debugger (`pin`)

Changes GPIO pins at runtime, in **both roles** (master and slave). **Nothing is saved**; a restart (`reboot`) restores everything.
The same exists over RS485 as `#:CP…#` ([RS485.en.md](RS485.en.md)).

```
pin                      all changeable pins with mode, level and pull
pin <gpio>               show one pin
pin <gpio> out           output (level low; if it already was an output the level stays)
pin <gpio> in            input without pull (open)
pin <gpio> high          input: pull-up | output: high
pin <gpio> low           input: no pull (open) | output: low
pin <gpio> pulldown      input: pull-down | output: low
```

Example: `pin 13 out`, `pin 13 high` (output high), `pin 13 in`, `pin 13` shows `GPIO 13: input, level 0, no pull` (the display follows the firmware language).

* **Protected** (error message, hardware untouched): RX/TX of UART0 (USB, GPIO 1/3), UART1 (RS485) and UART2 (LIN) and the role pin (default GPIO 27).
  **Not available/reserved:** GPIO 6..11 (flash) and all numbers the ESP32 does not have.
* **Changeable** are all other pins, including **CS** and **fault**. This disturbs the running function until the restart.
* GPIO 34..39 are input-only: no output, no pull-up/pull-down (message).
* The displayed level is the **real level at the pin**, also for an output (shows e.g. a short circuit). A pin that neither the debugger nor the firmware has set is
  listed as "unchanged (mode unknown)"; the firmware registers CS (output) and fault (output, LED) at start.
* GPIO 0, 2, 5, 12 and 15 are strapping pins: a level forced from outside at power-up changes the boot behaviour (see [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md)).

## 3. LIN master commands (`lin …`)

Background and timing values: [LIN_MASTER.en.md](LIN_MASTER.en.md).

| Command | Effect |
|---|---|
| `lin status` | configuration (incl. echo and trace on/off), timing, counters, bus fault (`Bus fault: on (fault pin GPIO 2)`) (master only) |
| `lin trace on\|off` | print transactions from **other sources** (e.g. `lin hdr`, later master devices). Console commands (`lin rx`, `lin tx` …) always print their own result and are not shown twice. The state is in `lin status` (`trace on/off`) |
| `lin tx <id> <hex…> [classic\|enhanced\|enhanced-np]` | send a frame, 1..8 data bytes |
| `lin rx <id> [len 0..8] [classic\|enhanced\|enhanced-np]` | read a response, `0` = automatic length |
| `lin rx <id> raw [max 1..64]` | **raw mode:** all bytes after the header until silence, at most `max` (default 32), no checksum evaluation. For debugging and reverse engineering, see [LIN_MASTER.en.md](LIN_MASTER.en.md) |
| `lin txrx <id> <hex…> rx <id> [len 0..8] [wait <ms 0..5000>] [classic\|enhanced\|enhanced-np]` | send and immediately afterwards read a response frame, one bus job without typing delay. The read also runs if the send fails. The checksum applies to both frames |
| `lin txtx <id> <hex…> tx <id> <hex…> [rx <id> [len 0..8]] [wait <ms 0..5000>] [classic\|enhanced\|enhanced-np]` | two transmit frames with a pause in between (`wait`, default 0) and optionally one read frame afterwards, one bus job. E.g. frame with a flag set, 40 ms, same frame without the flag, read the status (SYNC pulse). Every step runs even if an earlier one fails. The checksum applies to all frames |
| `lin baud [<rate 1200..20000> [1\|2]]` | show or change the master's baud rate/stop bits at runtime (the break baud rate is recalculated; RAM only) |
| `lin diag <nad> <sid> [hex…]` | diagnostic request, print the response |
| `lin brk` / `lin brk bits <10..30>` / `lin brk delim <µs>` | show/change break parameters (RAM only) |
| `lin echo on\|off` | echo check on/off. Also with "off" an existing echo is taken out of the receive buffer, just not checked (see [LIN_MASTER.en.md](LIN_MASTER.en.md)) |
| `lin cs classic\|enhanced\|enhanced-np` | default checksum |
| `lin hdr <id> [count, 0=until stop] [interval_ms]` | repeatedly send only the header (break test). Runs as a `ScheduledFrame` in the master task, without its own task. Resets the counters of `lin status` to 0 at start. With a fixed count it reports `Header test finished: N sent, M failed` at the end (not after `lin stop` and not with count 0) |
| `lin repeat <interval_ms 10..3600000> [count, 0=until stop] <tx\|rx\|txrx\|txtx\|hdr …>` | execute a job **repeatedly**, e.g. as a heartbeat or cyclic status poll. After the interval (and the optional count) come exactly the arguments of the single command (same parser, same error messages), for `hdr` only the ID. Up to 8 jobs run **side by side** (`#1` to `#8`, the first free slot is taken); each is a master device in the master task and runs in **one** bus job, so `txrx` and `txtx` have no foreign traffic in between. Example: `lin repeat 500 tx 0x1A 01 02 03` sends a control frame every 500 ms. Output: the **response of the first run**, afterwards only errors (on a new kind of error, not on every repetition) and `OK again`; with a fixed count at the end `Repeat #n finished: N sent, M failed`. `lin trace on` shows every frame (the own output is then omitted). Minimum interval 10 ms. Sending disturbs active master devices and prints the warning line (reading with `rx` does not) |
| `lin repeat status` | running repeats with interval, count, sent/failed and command |
| `lin repeat stop [<n>\|all]` | end repeat `n`, without argument or with `all` all of them |
| `lin stop` | end the header test and all repeats |

`<id>`/`<nad>`: decimal or `0x` hex. **Data bytes are always hexadecimal** (`lin tx 0x20 01 FF`). Example output:
`LIN SUB id=0x21 pid=0x61 enhanced len=3 [11 22 33] -> OK 12.3 ms`.

`lin tx` and `lin diag` send **real frames onto the bus**. On a bus with real devices they can change settings. There is deliberately no `lin scan`
(query all IDs). **`lin tx` does not fetch a response** (a publish frame has no slave response in LIN); for "send, then read" use `lin txrx`, for "send, pause, send" use `lin txtx`, e.g. for the SYNC pulse of the Dometic control frame:
`lin txtx 0x0B 22 04 80 00 00 00 00 88 tx 0x0B 22 04 80 00 00 00 00 80 rx 0x0C 8 wait 40`.

`lin brk/cs/echo/baud` change the running master and take over the state as an *unsaved* change in `cfg`; once a good value is found only `cfg save` is
needed.

**With an active master device** it fixes the line (baud rate, stop bits, checksum, break, delimiter): `lin baud/brk/cs` with a value are refused, `lin status` shows
`line set by master device(s): <ids>`, and the device's values never end up in `master.*`. `lin echo` stays free. `lin tx/txrx/txtx/hdr` and `lin repeat` (except with `rx`) send with a warning line. See [MASTER_DEVICES.en.md](MASTER_DEVICES.en.md), section 4.

## 4. Runtime configuration (`cfg`)

Everything that depends on the vehicle or environment is set here and stored in NVS. The **default values** come from `menuconfig`
([CONFIG.en.md](CONFIG.en.md)); pins, UART numbers, MQTT topic layout, discovery names and the OTA source stay fixed in the code.

```
cfg                      all values (* = not saved, (default) = default value; the dev.<id> switches carry (master device) or (slave device))
cfg get <key>            value, help text, range, whether a reboot is needed
cfg set <key> <value>    sets in RAM ONLY; spaces in the value are allowed, empty = ""
cfg save                 writes the changed values to storage
cfg reset <key>|all      back to default (RAM; permanent only with cfg save)
cfg load                 safe mode only: load the saved values into RAM (see start protection)
```

After a reboot the **saved** state applies again, so a failed experiment on the bus does not stick. Values equal to the default are not stored but deleted,
so changed firmware defaults take effect after an update. Secret values (passwords) are deliberately shown in clear text since the console is only reachable
via USB; `ota.token` is never shown.

### Keys

| Key | Takes effect | Default | Meaning |
|---|---|---|---|
| `wifi.enable` | immediately | `off` | Wi-Fi (and with it MQTT/OTA) on/off; switching on requires an SSID. Also via RS485 `#:CW>#`/`#:CW<#` (stored immediately there) |
| `wifi.ssid`, `wifi.pass` | next time it is switched on | empty | primary network (empty password = open, otherwise 8..63 characters) |
| `wifi.ssid2`, `wifi.pass2` | next time it is switched on | empty | fallback network |
| `mqtt.enable` | immediately | `on` | MQTT on/off without deleting the settings (like `wifi.enable` for Wi-Fi). Off = MQTT stops (the adapter reports `offline` first), `mqtt.uri`/`user`/`pass` stay stored. MQTT only runs with Wi-Fi **and** `mqtt.uri` set. `status` shows `MQTT off (mqtt.enable)` |
| `mqtt.uri` | immediately (MQTT restarts) | empty | broker address **including the port**, e.g. `mqtt://192.168.1.10:1883` or `mqtts://broker.example:8883`. Scheme `mqtt://`, `mqtts://`, `ws://` or `wss://`. There is no separate port key. Without a port the scheme's default port applies (per `esp-mqtt`: 1883, 8883, 80, 443). Empty = MQTT off |
| `mqtt.user`, `mqtt.pass` | immediately (MQTT restarts) | empty | broker user name and password (do not put them in the URI). Empty = no login |
| `ota.token` | next OTA start | empty | GitHub token (PAT) for OTA from a private repository. Empty = default from menuconfig. Never shown; `cfg save` stores it in NVS (survives OTA). Details: [OTA.en.md](OTA.en.md) |
| `ota.mqtt` | reboot | `off` | OTA via MQTT: Home Assistant buttons *Firmware Update* / *Cancel Firmware Update* and status sensors. Off = none of this is published. Details: [OTA.en.md](OTA.en.md), section 3.1 |
| `id.suffix` | reboot | empty | Suffix for several adapters on one broker (1..16 characters: letters, digits, `-`, `_`, start/end with a letter or digit, no spaces). Appends `_<suffix>` to base topic and node id, `-<suffix>` to client id and hostname, the suffix to the HA device name. Stored in NVS with `cfg save`, survives OTA, only applies after `reboot`. Details: [MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md), section 7 |
| `tz` | reboot | Kconfig (CET/CEST) | POSIX time zone, e.g. `CET-1CEST,M3.5.0,M10.5.0/3` |
| `clock.from_cp` | immediately | `off` | Slave: the CP Plus sets the ESP clock (instead of SNTP; SNTP is then not used). Only while the slave device `inetbox` is active. Also via RS485 `#:Ct<1#`/`#:Ct<0#` and MQTT `clock/from_cp/set` (stored immediately there) |
| `slave.checksum` | reboot | `enhanced-np` | Checksum of the observer **without an active slave device**: `classic`, `enhanced` or `enhanced-np` (iNet Box variant). An active slave device brings its own checksum |
| `slave.observer` | reboot | off | Observer: listen only, send nothing. Runs next to an active slave device or alone (slave role) |
| `alde.tap_pin` | reboot | -1 (off) | Master role with `dev.alde_3020` or `dev.alde_3030p` switched on: GPIO input on which the adapter additionally listens to the internal Alde bus (read only, no pull, `-1` = off). Wiring and levels: [CIBUS_ALDE.en.md](CIBUS_ALDE.en.md), section 9 |
| `slave.baud` | reboot | 9600 | Baud rate of the observer (1200..20000), **only without an active slave device**; with an active slave device the value stays stored but has no effect (note when setting) |
| `slave.stop` | reboot | 2 | Stop bits of the observer (1..2), **only without an active slave device**; with an active slave device the value stays stored but has no effect (note when setting) |
| `master.baud` | immediately | 19200 | master baud rate (1200..20000) |
| `master.stop` | immediately | 1 | master stop bits |
| `master.checksum` | immediately | `enhanced` | default checksum (`classic`, `enhanced`, `enhanced-np`) |
| `master.brk_bits` | immediately | 13.5 | break length in bit times (10..30) |
| `master.delim` | immediately | 0 | additional high time after the break in µs |
| `master.echo` | immediately | on | check the echo of the own transmit data |
| `master.resp` | immediately | 1.4 | factor for response/frame timeout |
| `master.gap_ms` | immediately | 0 | minimum gap between frames (0 = automatic) |
| `dev.<id>` (slave) | reboot | `off` | **slave device** on/off (e.g. `dev.inetbox`), USB console only. At most one slave device is active: switching one on switches another off in RAM (the output of `cfg set` says so). Without an enabled slave device the slave role is passive. List: `slave`. Details: [SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md) |
| `dev.<id>` (master) | reboot | `off` | **master device** on/off, one key per device in the namespace `dev.` (e.g. `dev.dom_rc10`), USB console only. Enabling works only if the device fits the enabled ones (same LIN line, no shared frame IDs), otherwise a message names the devices that must go off first. List of devices: `master`. Details: [MASTER_DEVICES.en.md](MASTER_DEVICES.en.md) |

`master.*` can also be set in the slave role but only takes effect once the master runs; likewise `slave.*` in the master. With an active master device the line values (`master.baud/stop/checksum/brk_bits/delim`) stay stored but have no effect (a note appears when setting them). The role itself is stored in the
NVS namespace `lba_role` (`role set …`). The RS485 baud rate is fixed.

### Setting up observer / sniffer

1. Without an active slave device (default, `dev.inetbox` off) and in the slave role: `cfg set slave.observer on`, plus the line of the foreign bus, e.g.
   `cfg set slave.baud 19200`, `cfg set slave.stop 1` and `cfg set slave.checksum enhanced` (or `classic`, `enhanced-np` for a Truma bus)
2. `cfg save`, `reboot`
3. The sniffed frames appear **as INFO in the log** (tag `lin_observer`). A lower runtime level (e.g. `log level warn`) deliberately suppresses them, `log level info`
   brings them back. At startup the firmware reports that the observer is active.

Next to an active slave device (e.g. `dev.inetbox` on) the observer uses the settings of the device; `slave.baud`, `slave.stop` and `slave.checksum` do not apply then. Exception: the debug slave (`dev.dbg_slave`) has no fixed profile and uses these values. The read task sets the UART driver so that every byte is delivered immediately (FIFO threshold 1, RX timeout 1 character); with the IDF defaults the bytes would arrive bundled and late, and the timestamps and gaps in the log would be wrong.
Description of the output: [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md).

### Switching Wi-Fi, MQTT, OTA on and off

* **Wi-Fi is off by default.** The switch is `wifi.enable`. It takes effect **immediately without a reboot** and switches Wi-Fi, MQTT and OTA together. A
  configured SSID alone switches nothing on.
* **Switching on requires `wifi.ssid`.** `cfg set wifi.enable on` without an SSID is rejected; credentials must therefore be set through the USB console
  first (they cannot be set via RS485).
* MQTT runs when Wi-Fi runs, `mqtt.uri` is set **and** `mqtt.enable` is on (default on); it is only started once Wi-Fi is connected. `cfg set mqtt.enable off` switches MQTT off without deleting the configuration. When switching off, the adapter first reports `offline` on `<base>/status`.
* If `mqtt.uri`, `mqtt.user` or `mqtt.pass` change while Wi-Fi is running, MQTT restarts immediately with the new data.
* **Login refused** (wrong user or password, not authorized): the adapter logs the reason and does not retry every 5 s but after 60 s, then 2, 4, 8 and at most every 15 minutes. Other errors (broker unreachable) are still retried every 5 s.
* **Switching off during a running OTA is not possible** (console: rejected, RS485: error `0x05`). Cancel the update first.
* `wifi.*` and `mqtt.*` are read from the **current RAM state** on every switch-on, even unsaved. Changes during operation apply from the next off/on, not only
  after a reboot.
* **Permanent or test only:** `cfg set wifi.enable on` only applies in RAM, `cfg save` makes it permanent. RS485 `#:CW>#`/`#:CW<#` set **and save**
  immediately, but only `wifi.enable`; other unsaved changes stay unsaved.
* At startup Wi-Fi runs if the **saved** value is `on` and an SSID is set (otherwise a log warning, Wi-Fi stays off).
* `wifi.ssid2`/`wifi.pass2` = fallback network (alternating after 5 failed attempts). A configured `ssid2` alone activates nothing.
* **First start:** `cfg set wifi.ssid …`, `cfg set wifi.pass …`, `cfg set mqtt.uri mqtt://host:1883`, `cfg set wifi.enable on` (test), and when everything works
  `cfg save`. No reboot needed.

### Clock without Wi-Fi

Without Wi-Fi the clock can only be set via RS485 (`#:Ct>HHMMSS#`, see [RS485.en.md](RS485.en.md)). MQTT (`clock/set_time/set`) needs Wi-Fi and a broker, but no
internet and no NTP (e.g. a local Wi-Fi with a broker). With `clock.from_cp on` the ESP clock takes over the CP Plus time (preferred way without Wi-Fi and without NTP).

### Behaviour on updates and rollback

* The NVS partition lies outside the OTA slots; an update does not change it. The configuration is only lost on `factory-reset` or a complete flash erase.
* **Additive schema:** new keys get default values; unknown keys from another firmware are ignored. Key names are at most 15 characters long (NVS limit,
  checked by the test).
* On loading every value is checked; an invalid one falls back to its default individually and is reported in the log. Startup never aborts because of the
  configuration. If the configuration was written by a newer firmware a warning appears in the log.

### Start protection (safe mode)

A boot counter protects against a configuration that makes the adapter crash permanently:

* **Consecutive restarts caused by a crash** are counted (panic, watchdog, brownout). Planned restarts (`reboot`, RS485 `#:CR>#`, OTA, `role set`
  followed by `reboot`, `factory-reset`), power-on and the EN button do **not** count and reset the counter to 0.
* After `LBA_BOOT_FAIL_LIMIT` (default **3**, 0 = off) crashes in a row the next start runs in **safe mode**: the saved `cfg` configuration **and** the saved role are ignored,
  the defaults apply (role per Kconfig, Wi-Fi off). **Nothing is deleted.** The log reports `SAFE MODE …`, `status` shows a `SAFE MODE: …` line.
* Safe mode applies to **this start only**. If it crashes too, counting starts over. A start that survives `LBA_BOOT_STABLE_S` seconds (default 30) counts as successful and the counter is reset to 0.
  In normal operation the counter never writes to flash (only after a crash and when it is reset).
* **Repair:** in safe mode `cfg load` shows the saved values (loads them into RAM, effective only after the next restart, invalid values are reported).
  Fix the wrong value with `cfg set`, `cfg save` (writes only the changed keys), `reboot`. Or `factory-reset confirm` for everything. `role set` saves the role in
  safe mode too. Outside safe mode `cfg load` only answers that it works in safe mode only.
* RS485 `#:CW>#` works in safe mode only if an SSID is set (true after `cfg load` and `cfg save`); otherwise `0x04 0x1B`.
* Counter: NVS namespace `lba_boot`, key `cnt`; separate from `lba_cfg`/`lba_role`. The counter survives OTA.

## Status and stack display

Besides role and heap, `status` shows the **smallest free stack since start** of every own task (bytes). The value is a low-water mark (high-water mark in FreeRTOS terms): it never grows until the task restarts. It is only meaningful after the critical operations have run once (e.g. `cfg save`, Wi-Fi on/off, OTA). Below 512 bytes free `<-- LOW` appears (own threshold, not a vendor value). In between, the log reports the stack **only in the critical range**: a warning `Console stack LOW: only N of M bytes free` (likewise for the network worker) appears as soon as a task falls below 512 bytes and again when it loses another 64 bytes. In the normal range there are no stack messages any more, the overview in `status` is enough.

Shown: `lba_main` (main loop), `console`, `rs485`, `lba_netw` (network worker: Wi-Fi/MQTT on/off), `ota_pull` (only during an update; afterwards the value of the last run, before that "not run yet") and the LIN tasks of the active role (slave device `inetbox`: `uart_event_task`, `lin_event_task`; observer without `inetbox`, also with an Alde observer: `lin_obs_rx`; observer input on a pin (master role, `alde.tap_pin`): `lin_edge_rx`; master: `lin_master`). ESP-IDF's own tasks (Wi-Fi, MQTT, timer) are not included.

**Log line:** `Log: on` means output is enabled. `Log: OFF | level none` means `log off` (or `log level none`) is active, then no messages appear, and the line names the command to switch it on (`log on`). "level" is the current runtime level, "maximum possible" the highest level compiled into the image (`CONFIG_LOG_MAXIMUM_LEVEL`, menuconfig: Component config → Log → Maximum log verbosity): the level cannot be set above it, such messages are removed from the image. "at start" is the level every restart falls back to (`LBA_LOG_DEFAULT_LEVEL`); **a value set with `log level` or `log off` only lasts until the next restart**, which is why the log often looks quieter after a restart or OTA than before. The line only shows the general level; a tag set individually (`log level debug lin`) is not included.

The IDF version comes from the IDF version macros. If the image carries a different description as well (e.g. only a commit hash when the IDF directory has no git tags), it follows: `IDF 5.5.6, 3ea97e75`.

**Network line:** When the adapter is connected to a Wi-Fi network, the name of the network it is connected to (`wifi.ssid` or the fallback network `wifi.ssid2`) appears in place of "Wi-Fi", e.g. `Network: HomeNet connected (…)`. This shows which of the two networks the adapter is using. When Wi-Fi is off or not connected, the line still reads `Wi-Fi off` or `Wi-Fi on, not connected`. Control characters in the network name are replaced by `?`.

**Author line:** Below the version line (`Firmware:`) there is always the line `Author: Rajiva Stevenson, Support: https://github.com/rajiva35/lin-bus-adapter`. It is the same in every language and is an author and origin attribution that must not be removed (see the License section in the [README](../README.en.md#license)).

Example (layout; the numbers are made-up examples):

```
role requested=slave active=slave | uptime 812s | free heap 142288 bytes
Heap: minimum since start 120000 bytes, largest free block 90000 bytes
Firmware: Adapter 0.1.0 | Image 0.1.5 (IDF 5.5.6) | Slot ota_0 (confirmed)
Author: Rajiva Stevenson, Support: https://github.com/rajiva35/lin-bus-adapter
Last restart: power-on
Log: on | level info | maximum possible verbose | at start info
Network: HomeNet connected (192.168.1.7, -61 dBm) | MQTT connected | OTA ready
Stack per task (smallest free remainder since the task started):
  lba_main         at least  5200 of  8192 bytes free (peak 37 % used)
  console          at least  4144 of  8192 bytes free (peak 49 % used)
  ...
```
