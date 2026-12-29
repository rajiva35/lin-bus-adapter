# Howto: From Protocol to Your Own Master Device (Example: Dometic Refrigerator on the CI Bus)

[🇩🇪 Deutsch](MASTER_HOWTO.md) | [🇬🇧 English](MASTER_HOWTO.en.md)

> **Goal:** This document shows how to build a **master device** for this adapter for any device on a LIN/CI bus: from finding out the protocol (reverse engineering)
> through verifying it with the USB debugger to a C++ class that runs autonomously. The example is the **Dometic refrigerator** (RC/RCL/RCS/RCD 10).
> The howto shows only the **steps**; the frames, bits and error codes of the refrigerator are in [CIBUS_DOMETIC.en.md](CIBUS_DOMETIC.en.md).

> **Warning:** The Dometic protocol comes from community sources (project `Morett85/esphome-dometic-cibus`, tested on an RCL 10.4EP) and is **not published by
> Dometic**. Check it on the device (enable the CI option in the menu, pin assignment per installation manual). A wrong control frame can change operating mode and level.
> **Build at your own risk.**

> **Maintenance:** German and English are changed **together**.

---

## Overview

| Phase | Goal | Tool |
|---|---|---|
| 1. Collect the protocol | baud rate, IDs, checksum, meaning of the bytes | community sources, manual, **observer/sniffer** of the adapter |
| 2. Prepare the adapter | master role, parameters | `role`, `lin …`, `cfg …` |
| 3. Check the bus | break, sync, echo, timing | `lin hdr`, oscilloscope |
| 4. Read | slave answers, checksum and bytes plausible | `lin rx` |
| 5. Write | control frame works, device confirms | `lin tx`, `lin txrx` |
| 6. Store values | configuration survives restart and OTA | `cfg save` |
| 7. C++ device | status reading, write logic, MQTT autonomous | `MasterDevice` |
| 8. Host test | secure the logic without hardware | `host_test/` |
| 9. MQTT/HA, endurance test | operation and reliability | MQTT, `status`, log |

Phases 2 to 6 are done **by hand with the USB debugger**. Only when every detail is confirmed on the device does it become code in phase 7. That way you do not look for protocol errors in your own program.

## 0. Prerequisites

| What | Where |
|---|---|
| Adapter hardware (ESP32 + TJA1021) | [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md) |
| Firmware flashed, USB console reachable (115200 baud) | [ENTWICKLUNG.en.md](ENTWICKLUNG.en.md), section "Flashing during development" |
| Device on the bus, 12 V supplied, **for the refrigerator: CI option enabled in the menu** | device manual, installation instructions |
| Oscilloscope or logic analyzer (optional, for break and timing) | [LIN_MASTER.en.md](LIN_MASTER.en.md), section "Measuring the break" |

---

## 1. Find out the protocol (reverse engineering)

The goal is a **protocol description** as its own file in the style of [CIBUS_DOMETIC.en.md](CIBUS_DOMETIC.en.md): sources, physical parameters, frames byte by byte, error codes and
a **status per statement** ("source" or "confirmed on the device"). Everything that comes from a single source counts as unverified until it is confirmed on the device.

**1.1 Collect sources.** Device manufacturers rarely publish CI/LIN protocols. Helpful are:

* Community projects (ESPHome, Home Assistant, forums) and their spreadsheets. For the Dometic that is `Morett85/esphome-dometic-cibus`.
* Installation and operating manual: which connector, which option must be enabled on the device, which error codes exist?
* Note the type plate and model series: a protocol often applies to one series only, not to every model.

**1.2 Record it yourself (sniffer).** If there is already a working master on the bus (e.g. the original control panel), the adapter can **only listen** and sends nothing:

```bash
cfg set slave.observer on       # slave role, no slave device active (dev.inetbox off, the default)
cfg set slave.baud 19200        # assumed baud rate, vary if needed
cfg set slave.stop 1
cfg set slave.checksum enhanced # or classic; enhanced-np for a Truma bus
cfg save
reboot
```

The frames appear in the log as INFO (description: [USB_DEBUGGER.en.md](USB_DEBUGGER.en.md), "Setting up observer / sniffer"). Connect in parallel to the bus, send nothing else.
If you guess the baud rate, the right one shows when headers and checksums look clean and no incomplete frames are reported. Alternatively use a logic analyzer with a LIN decoder.

**1.3 Find out the meaning of the bytes.** Change one thing on the device (level, mode, on/off), **compare the frames before and after** and note which bit moved.
Also find out: which IDs does the master send, which does the slave send (status)? At what interval does the master frame come (heartbeat)? What does the device show when the master is missing (refrigerator: **W04 "no CI master"**)?

**1.4 Write it down.** Everything goes into the protocol file, with date and status. Example from [CIBUS_DOMETIC.en.md](CIBUS_DOMETIC.en.md) (according to the source): LIN 2.x, adapter is master, 19200 8N1,
**enhanced** checksum, status in ID `0x0C` from the refrigerator, control in ID `0x0B` from the master, changes via a **SYNC pulse** in the control frame.

---

## 2. Prepare the adapter as master (once)

```bash
role set master
reboot
role                   # output: "Selected: master, active: master"
```

> The role is stored in NVS (namespace `lba_role`) and survives updates and OTA. "active" differs if the bus check failed at start (see [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md)).

**Check the master parameters.** The defaults come from `menuconfig` and already fit the Dometic (19200, 8N1, enhanced, break 13.5 bits, echo on). For another device set the values from phase 1
(effective immediately in RAM, stored only in §6):

| Setting | Command | Default | `cfg` key |
|---|---|---|---|
| Baud rate, stop bits | `lin baud 19200 1` | 19200, 1 | `master.baud`, `master.stop` |
| Checksum | `lin cs enhanced` | enhanced (PID **with** parity) | `master.checksum` |
| Break length | `lin brk bits 13.5` | 13.5 bits | `master.brk_bits` |
| Extra delimiter | `lin brk delim 0` | 0 µs | `master.delim` |
| Echo check | `lin echo on` | on | `master.echo` |
| Response timeout factor | (only `cfg set master.resp 1.4`) | 1.4 | `master.resp` |

`lin status` shows all calculated times (break, delimiter, header, frame maximum, response timeout) and the counters.

---

## 3. Check the bus: header only, **no** data frames

```bash
lin hdr 0x3D 100 50     # 100 headers (break + sync + PID 0x7D) at 50 ms intervals; count 0 = until "lin stop"
lin status              # counters: expect ok=100 echo=0
```

* Every `lin hdr` resets the counters of `lin status` to 0. With a fixed count the adapter reports `Header test finished: N sent, M failed` at the end.
* **`ECHO_ERROR`:** The adapter reads its own transmit data back on RX. If the echo is missing, something is wrong with the hardware (transceiver missing or defective, collision, short circuit).
  With `lin hdr`, `lin trace on` shows the bytes that were actually read back (`echo rx=[00 55]`, `echo rx=none` if none); console commands such as `lin rx` and `lin tx` print this in their own output. Use `lin echo off` only for experiments without a transceiver.
* With an oscilloscope (trigger on the falling edge at the TX pin, 1 ms/div) at **19200 baud** (1 bit time = 52.1 µs):
  * Break low at least 13 bit times (specification: 677 µs), the adapter sends 13.5 bits = 703 µs by default. The Dometic source sends about 18 bits (937 µs).
  * Delimiter (high after the break) at least 1 bit time (52 µs).
  * Sync byte `0x55`: bit width 52 µs.
  * Total header nominally about 1.8 ms, specification at most 2.48 ms.
* If the break is too short or unstable (the device does not answer): try `lin brk bits 18`, permanently via `cfg set master.brk_bits 18` and `cfg save` (or Kconfig `LIN_MASTER_BREAK_BITS_X10 = 180`).
  Small deviations between calculation and measurement are normal; as long as the minimum values are met, no adjustment is needed.

---

## 4. Address the slave and read (`lin rx`)

> `lin rx 0x0C 8` is **not** passive listening but a **master request** (SUBSCRIBE): the master sends the header, the slave answers. Here we check whether the slave
> is present and validate the protocol (checksum, bytes, timing) **before** we write anything.

```bash
lin status                 # check the master configuration
lin rx 0x0C 8              # request status (PID 0x4C, 8 data bytes)
```

Example output (Dometic: on, DC12, Performance, level 5, compressor off):

```
LIN SUB id=0x0C pid=0x4C enhanced len=8 [22 05 00 01 00 00 80 80] -> OK 3.2 ms
```

**Error cases (stop here, do not write):**

| Output | Meaning |
|---|---|
| `TIMEOUT` | slave does not answer: baud rate, break, option on the device (CI enabled?), wiring |
| `CHECKSUM` | answer came, checksum wrong: try `lin cs enhanced-np` (PID without parity) or `classic`, test other baud rates |
| `ECHO_ERROR` | hardware, see §3 |

**Plausibility (Dometic, excerpt):** D0 `0x22` = supply DC12 (bits 0–1 = 2), mode Performance (bits 3–4 = 0), bit 5 = 1, compressor off (bit 6 = 0). D1 `0x05` = level 5.
D6 `0x80` = error code 0 (bits 0–6), D7 `0x80` = switched on. **If you change something on the device, the matching bit must change in the next status.** That is the proof that bytes and interpretation are right.
Deviations from what is documented belong in the protocol file.

---

## 5. Control: first write frame

> Before the first write: the status from §4 looks plausible. A control frame with wrong values can change operating mode and level. **Always** take the bits that the device specifies itself (for the refrigerator
> the supply bits from D0 of the status) from the most recently read status.

Three commands write (all of them run **in one bus job**, no other traffic gets in between, and the pauses do not depend on typing speed):

| Command | Sequence |
|---|---|
| `lin tx <id> <bytes…>` | send one frame |
| `lin txrx <id> <bytes…> rx <id> [len] [wait <ms>]` | send a frame, wait `wait` ms, **read** one frame |
| `lin txtx <id> <bytes…> tx <id> <bytes…> [rx <id> [len]] [wait <ms>]` | send a frame, wait `wait` ms, **send a second frame**, optionally read one frame afterwards |

Dometic example (level 4, Performance, on, DC12), frame `0x0B`; the bytes are in [CIBUS_DOMETIC.en.md](CIBUS_DOMETIC.en.md). The source's **SYNC pulse** (*frame with SYNC, wait about 40 ms, same frame without SYNC, then read the status*) is exactly one `lin txtx`:

```bash
lin txtx 0x0B 22 04 80 00 00 00 00 88 tx 0x0B 22 04 80 00 00 00 00 80 rx 0x0C 8 wait 40
```

If the status then shows **level 4**, the write direction is verified. To cross-check the source, pause and order can be varied (`wait 20`, `wait 80`, only the first frame with `lin txrx`):
that shows how exactly the refrigerator takes the 40 ms and whether the SYNC frame alone is enough. **Enter the results here.**

> The pause runs on the FreeRTOS tick (1 ms) and overlaps with the master's normal frame gap; it is therefore accurate to about 1 ms and at least `wait` long. Measure it with an oscilloscope
> between the two headers if you want to know.
>
> During the manual experiments nobody sends control frames. The refrigerator may therefore show **W04 "no CI master"**. That is expected here and disappears with the device from §7.

---

## 6. Store good values **permanently**

```bash
cfg set master.baud 19200
cfg set master.stop 1
cfg set master.checksum enhanced
cfg set master.brk_bits 13.5      # or 18, if measured
cfg set master.delim 0
cfg set master.echo on
cfg set master.resp 1.4
cfg save
```

After every `reboot` and OTA this configuration applies. Then repeat everything from §2 to §5 once without manual intervention (`lin status`, `lin rx`).

---

## 7. The C++ device (`MasterDevice`)

The USB debugger was the **verification**. In operation a `MasterDevice` takes over the bus. The device `dom_rc10` (refrigerator) in `main/dometic_fridge.*` is the complete template. Its tasks:

1. **Read the status:** frame `0x0C` cyclically (every 2 s), publish state and availability on change. Several errors in a row make the device "offline".
2. **Write:** only on command and only on the basis of a **freshly read** status (all unchanged values and the supply bits come from there, so settings made on the device itself are not overwritten). Then the SYNC pulse (frame with SYNC, 40 ms, frame without SYNC), then read `0x0C` and check; repeat a limited number of times on deviation.
3. **Handle errors:** count timeouts and checksum errors and never write because of them. When the device is offline, reject commands at once and keep nothing in reserve.
4. **Heartbeat:** the source of the protocol additionally sends the control frame cyclically. `dom_rc10` does not. If the device shows W04 in operation, add a cyclic frame with the values read last (a second slot with lower priority). Whether and at what interval the device needs a heartbeat can be tried beforehand with `lin repeat <interval_ms> tx …` (see [USB_DEBUGGER.en.md](USB_DEBUGGER.en.md)). Without a real device a second adapter as **debug slave** (`dev.dbg_slave`, fixed responses to a frame id, [SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md), section 7) helps.
5. **MQTT:** state (JSON), availability, commands and acknowledgements through the generic interface `MqttDevice` (step 6).
6. **RS485:** read and write functions and the write state through the generic interface `Rs485Device` (step 7).

**Building blocks in the project:**

| File | Purpose |
|---|---|
| `components/lin_master/lin_master.h` | `MasterDevice` (`type()`, `name()`, `next(now_ms, Slot*)`, `on_done(...)`), `Slot`, `Request`, `Result`, `LinMaster::execute()`, `execute_pair()`, `execute_sequence()`, `add_device()`, `enum class MASTER_DEVICE` |
| `components/lin_master/lin_profile.h` | `LinProfile` (the device's fixed LIN line), frame ID masks `ids()` / `id_range()` |
| `components/lin_master/lin_scheduler.cpp` | scheduler: asks all active devices with `next()`, runs one sequence, counts per device |
| `components/lin_master/lin_scheduled.*` | `ScheduledFrame`: smallest template for a device (cyclic frame, grid about 1 ms, no catching up when late) |
| `main/master_registry.*`, `main/master_devices.*` | registry (descriptor, compatibility, switch `dev.<id>`, discovery) and the table of devices, see [MASTER_DEVICES.en.md](MASTER_DEVICES.en.md) |
| `main/dometic_fridge.*`, `main/dometic_proto.*` | `dom_rc10` as a template: profile, frame IDs, descriptor, state machine (read, write, MQTT); protocol as pure functions |
| `main/master_device_mqtt.h` | `MqttDevice`: MQTT interface of a device (generic) |
| `main/rs485_device.h` | `Rs485Device`: RS485 interface of a device (generic) |
| `main/master_mqtt.*` | MQTT in master operation: `status`, `info/…`, discovery of the adapter and the active devices, topics of the devices under `<base>/master/<id>/…` |
| `host_test/test_lin_master.cpp`, `host_test/test_master.cpp`, `host_test/test_dometic.cpp` | slave simulation and scheduler (§8), registry, refrigerator device against a refrigerator simulation |
| `host_test/test_rs485_master.cpp`, `host_test/dometic_sim.h` | RS485 command `CM` against a fake device and against the refrigerator simulation (`dometic_sim.h` is shared with `test_dometic.cpp`) |

**Steps:**

1. Derive a class from `MasterDevice` (`type()` = `DEVICE`, `name()` = id), create the files under `main/` and add them to `main/CMakeLists.txt` (template: `main/dometic_fridge.*`).
2. **Id** (1..11 characters from `a-z 0-9 _`, because `dev.<id>` may have at most 15 characters) and **all fixed values as `constexpr`**: `LinProfile` (baud rate, stop bits, checksum, break, delimiter), frame ID mask, version, polling interval and the like. `static_assert(master_id_valid(kId))`. There is no configuration key except the switch.
3. Create a `MasterDeviceDesc` with a factory function (and, if the device has entities, the discovery function) and add it to the table in `main/master_devices.cpp`. That is all: the switch `dev.<id>`, `master list`, write guard, start, line and discovery clean-up come from the entry. Do **not** register it in `main.cpp`.
4. Keep the **frame-building function pure** (bytes in, bytes out, no UART calls): it is then testable on the host.
5. Texts (console, log) go through the tables `lba_text_*.h` as everywhere (see [LANGUAGE.en.md](LANGUAGE.en.md)).
6. **MQTT connection:** additionally inherit from `MqttDevice` (`main/master_device_mqtt.h`): `command_suffixes()` (e.g. `power/set`), `on_command()` (main loop, short, never wait on the bus), `collect(full, out)` (deliver changes only, everything with `full`; the next query only comes once the previous output has been accepted. A device with many values spreads them over several queries and remembers `full` itself). Set `mqtt_of` in the descriptor and, if the device has entities, the discovery function. `MasterMqtt` creates the topics under `<base>/master/<id>/…`, subscribes to the commands and publishes the values; the device only knows suffixes such as `state`.

7. **RS485 connection (optional):** additionally inherit from `Rs485Device` (`main/rs485_device.h`) and set a **fixed address** `rs485_id` (1..14 except 13, unique, never change it) together with the hook `rs485_of` in the descriptor; the command `CM` ([RS485.en.md](RS485.en.md)) needs nothing more. The device delivers the meta values (`rs485_online()`, `rs485_bus_fault()`, `rs485_write_state()`) and defines the functions from `0x10` itself (`0x01`..`0x0F` are meta and never to be used by the device): `rs485_read(fn, &value)` returns 16 bits from the state of the cyclic poll, without bus traffic (offline: `rs485_dev::OFFLINE`, no stale values). `rs485_write(fn, value)` checks, remembers the wish **like an MQTT command** and answers at once (not writable or invalid value: `BAD_PARAM`, unknown: `UNKNOWN_FUNCTION`, offline: `OFFLINE`). Functions from `0xC0` are **wide** (11-bit value, [RS485.en.md](RS485.en.md), section "Wide functions"): reading goes through `rs485_read` with the function identifier (`rs485_wide_fn(n)` = `0xC0`, `0xC8`, …), writing through `rs485_write16(fn, value)`. A device without wide functions need not do anything (default: `UNKNOWN_FUNCTION`) and defines its own functions only in the range `0x10`..`0xBF`. The write state reports the result: `RS485_WS_RUNNING` at once on acceptance, `RS485_WS_OK` or `RS485_WS_FAILED` at the end; a wish remembered later must not report the result of an earlier one as finished (template: `finish_rs485()`). The methods run in the RS485 task, short and without blocking, the state is behind the device's mutex. The result is not in `command_result` (MQTT only); changes reach MQTT through the status that was read.

**Minimal skeleton** (shortened, after `main/dometic_fridge.*`; `next()` and `on_done()` run in the master task, may only perform short actions and never wait blocking, so the schedule runs on `now_ms` instead of `vTaskDelay`; the MQTT methods run in the main loop, the RS485 methods in the RS485 task, the shared state sits behind a mutex):

```cpp
class DometicFridge : public lin::MasterDevice, public MqttDevice, public Rs485Device {
 public:
  static constexpr const char *kId = "dom_rc10";
  static constexpr uint32_t kPollMs = 2000;  // fixed in the source, not adjustable via cfg

  lin::MASTER_DEVICE type() const override { return lin::MASTER_DEVICE::DEVICE; }
  const char *name() const override { return kId; }

  // What does the device want on the bus next? Idempotent, short, never block (the scheduler asks about every millisecond).
  bool next(uint32_t now_ms, lin::Slot *out) override {
    std::lock_guard<std::mutex> lock(mu_);
    if (phase_ == Phase::WRITE) {  // 3. SYNC pulse in ONE sequence (built in on_done)
      *out = write_slot_;
      return true;
    }
    if (phase_ == Phase::PRE_READ || pending_.any()) {  // 2. command pending: a fresh status first
      phase_ = Phase::PRE_READ;
      *out = lin::Slot::single(status_request(), kPrioWrite, now_ms);
      return true;
    }
    if (!have_deadline_ || (int32_t) (now_ms - next_poll_ms_) >= 0) {  // 1. read status (subscribe 0x0C, 8 bytes)
      *out = lin::Slot::single(status_request(), kPrioStatus, now_ms);
      return true;
    }
    return false;
  }

  // After execution: evaluate results, advance the schedule. The scheduler has run the sequence.
  void on_done(const lin::Slot &, const lin::Result *r, size_t n, uint32_t now_ms) override {
    std::lock_guard<std::mutex> lock(mu_);
    next_poll_ms_ = now_ms + kPollMs;
    have_deadline_ = true;
    handle_status(r[0]);  // take over the status, count consecutive errors (offline after kOfflineAfter)
    if (phase_ == Phase::PRE_READ) {
      // target = fresh status + wish. Already reached: write nothing, "OK". Otherwise build write_slot_:
      //   {frame with SYNC, 0}, {same frame without SYNC, 40 ms}, {read status, 40 ms}; phase_ = WRITE
    } else if (phase_ == Phase::WRITE) {
      // r[2] = status read back. Target reached: "OK". Otherwise repeat the same sequence (at most kWriteTries),
      // then "ERROR … not applied". At the end phase_ = IDLE.
    }
  }

  // MqttDevice (main loop): command suffixes, accept a command (invalid or offline: reject at once, otherwise remember the wish),
  // deliver values (state as JSON, availability, acknowledgements).
  std::vector<std::string> command_suffixes() const override;
  void on_command(const std::string &suffix, const std::string &payload) override;
  void collect(bool full, std::vector<MqttOut> *out) override;

  // Rs485Device (RS485 task): meta values, read functions from 0x10, write (remembers the wish like on_command, result in the write state).
  bool rs485_online() const override;
  bool rs485_bus_fault() const override;
  uint8_t rs485_write_state() const override;
  uint8_t rs485_read(uint8_t fn, uint16_t *value) override;
  uint8_t rs485_write(uint8_t fn, uint8_t value) override;
};
```

`build_control()` (in `main/dometic_proto.*`) is the pure building function from step 4 (byte layout: [CIBUS_DOMETIC.en.md](CIBUS_DOMETIC.en.md)). The device does **not** call `execute()` itself: the scheduler runs the sequence, in order of priority (smaller number first, round robin on a tie). A sequence occupies the bus for its duration (the SYNC pulse about 40 ms plus two frames); `master list <id>` shows the longest bus time and the delay per device.

---

## 8. Host test without hardware

The logic is checked on the PC **before** the first use on the device (`host_test/run_tests.sh`, see [ENTWICKLUNG.en.md](ENTWICKLUNG.en.md)). `test_lin_master.cpp` contains a slave simulation
that answers certain PIDs with given bytes; `test_dometic.cpp` simulates the refrigerator itself (read status, take over a change only after the SYNC pulse) and drives `next()`/`on_done()` with chosen points in time. Things to check:

* The frame-building function returns the expected bytes for every combination (supply bits from the status, SYNC bit only in the SYNC frame).
* **No** write without a valid status; after several failures the device is offline and rejects commands.
* The SYNC pulse sends the frame with SYNC first, then the one without, in this order and without other traffic in between.
* The write frame builds on a **freshly** read status, not on that of the last routine read (a change on the device between two reads).
* Repeat when the device does not take over the change, and give up after the last repeat with an error acknowledgement; combine commands; no write when the target value is already reached.
* Error paths: timeout, wrong checksum, echo error.

**Mutation tests** are worthwhile as well: introduce errors on purpose (e.g. SYNC bit always set, status bits not taken over) and check that a test fails.

---

## 9. MQTT, Home Assistant and endurance test

* Describe the device's topics and Home Assistant entities in [MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md) and connect them through `MqttDevice` (step 6 in §7); `MasterMqtt` takes care of subscribing, passing on to the main loop and publishing. Commands (e.g. level, mode) only set a wanted value; the device writes according to §7.
* Test endurance: Wi-Fi/MQTT on and off, OTA, restart, broker gone. The device must show **no** error (refrigerator: W04), and the reads must not drop out (`master list <id>`: failed runs, lateness).
* `status` shows the free stack of the master task (`lin_master`); enlarge the stack if the remainder is tight.

---

## 10. Checklist "Real master device"

| ✅ | Step |
|----|------|
| ☐ | Protocol collected and recorded, protocol file with status per statement |
| ☐ | Hardware built, bus wired, option on the device enabled |
| ☐ | Role `master`, `reboot`, `role` shows "active: master" |
| ☐ | `lin status`: parameters as in phase 1 |
| ☐ | `lin hdr` without echo errors (optionally with oscilloscope: break, delimiter, sync) |
| ☐ | `lin rx` → plausible status frames, bits follow the changes on the device |
| ☐ | Control frames with SYNC: device takes over the change, status confirms |
| ☐ | `cfg save`, test after `reboot` |
| ☐ | `MasterDevice` implemented, host tests and mutation tests green, registered in `main` |
| ☐ | Status polling, SYNC write logic, MQTT/HA running |
| ☐ | Endurance (Wi-Fi/MQTT, OTA, restart): **no** W04 |

---

## 11. Common pitfalls

| Symptom | Likely cause | Remedy |
|---|---|---|
| `lin rx` → `TIMEOUT` or `CHECKSUM` | baud rate, checksum or break wrong | try `lin baud …`, `lin cs …`, `lin brk bits …` systematically |
| `ECHO_ERROR` on every frame | transceiver/return path missing or defective (not the break) | the output shows `echo rx=[…]` (with `lin hdr`: `lin trace on`); check the hardware |
| Status arrives, values do not match (e.g. level always 0) | PID parity or byte order | try `lin cs enhanced-np`, compare raw bytes with the source |
| Device sets **wrong** values after `lin tx` | bits specified by the device not taken from the status | read `lin rx` first, copy those bits into the control frame |
| After restart or OTA the master is gone | role or `cfg` not saved | `role set master`, `reboot`; `cfg save` after parameter changes |
| W04 "no CI master" in continuous operation | master task blocked or crashed, watchdog; or the device needs the cyclic heartbeat of the source | check the stack (`status`, task `lin_master`), check blocking calls; otherwise add a heartbeat (§7, item 4) |
| W04 only during the manual experiments | without a device nobody sends control frames | expected, disappears with the device (§7) |

---

## 12. References

* [CIBUS_DOMETIC.en.md](CIBUS_DOMETIC.en.md): protocol of the example device (frames, bits, error codes)
* [USB_DEBUGGER.en.md](USB_DEBUGGER.en.md): all `lin …`, `cfg …` and `log …` commands, observer/sniffer
* [LIN_MASTER.en.md](LIN_MASTER.en.md): master architecture, timing, break measurement, `ScheduledFrame`
* [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md): hardware, pins, role switch (IO27)
* [CONFIG.en.md](CONFIG.en.md): Kconfig defaults (`LIN_MASTER_BAUD`, `LIN_MASTER_BREAK_BITS_X10`, …)
* [MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md): topics, discovery, Home Assistant
* [ENTWICKLUNG.en.md](ENTWICKLUNG.en.md): build, flashing, host tests

> **Next milestone:** If the checklist in §10 is fully ✅, the adapter runs as a **real master device**: autonomous, controllable via MQTT, OTA-capable and without the USB debugger.
