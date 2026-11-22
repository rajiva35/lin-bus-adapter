# Howto: From USB Debugger to Real Master Device (Dometic CI-Bus)

[🇩🇪 Deutsch](MASTER_HOWTO.md) | [🇬🇧 English](MASTER_HOWTO.en.md)

> **Goal:** Verify the CI-Bus protocol of the Dometic refrigerator (RC/RCL/RCS/RCD 10) using the USB debugger, then adapt the firmware so the adapter runs as an **autonomous Master Device** (Heartbeat, status read, write after SYNC rule).

> **Warning:** The protocol comes from community sources (as of 11.11.2026, project `Morett85/esphome-dometic-cibus`, tested on RCL 10.4EP). **Not published by Dometic.** Check at the device (enable CI option in menu, pin assignment per installation manual). **Build own risk.**

---

## 0. Prerequisites

| What | Source |
|------|--------|
| Adapter hardware (ESP32 + TJA1021) | [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md) |
| Firmware flashed, USB console reachable (115200 Baud) | [ENTWICKLUNG.md](ENTWICKLUNG.md) → "Flashing during development" |
| Refrigerator on CI-Bus connected, 12 V supplied, **CI option enabled in menu** | Pekaway docs, Dometic installation instructions |
| Oscilloscope / logic analyzer (optional, for Break measurement) | [LIN_MASTER.md](LIN_MASTER.md) → "Break measurement" |

---

## 1. Switch role to Master (one-time)

```bash
role set master
reboot
```

> Check: `role` → `active=master`  
> NVS key: `lba_role` (persists across updates/OTA)

---

## 2. Check / set Master default values (RAM, not yet saved)

| Setting | Command | Target value (Community) | Note |
|---------|---------|-------------------------|------|
| Baudrate | `lin baud 19200 1` | 19200, 8N1 | `master.baud` / `master.stop` |
| Checksum | `lin cs enhanced` | Enhanced (PID **with** parity) | `master.checksum` |
| Break length | `lin brk bits 13.5` | 13.5 bits (starting value) | `master.brk_bits`; source uses ~18 bits → try `lin brk bits 18` if needed |
| Delimiter | `lin brk delim 0` | 0 µs extra | `master.delim` |
| Echo check | `lin echo on` | on | `master.echo` |
| Timeout factor | *(default 1.4)* | 1.4 | `master.resp` (only via `cfg`) |

Control:
```bash
lin status
```
shows all calculated times (Break, Delimiter, Header, Max frame, Response timeout).

---

## 3. Physically verify bus (header only, **no** data frames)

> Optional, only if an oscilloscope is available: measure Break and timing at the TX pin.

```bash
lin hdr 0x3D 0 50      # Send header (Break+Sync+PID 0x7D) every 50 ms
lin stop               # stop
lin status             # check break, echo, timing values (are carried over)
```

If Break too short or unstable: `lin brk bits 18` (→ ~937 µs) test, then **permanently** in `menuconfig` (`LIN_MASTER_BREAK_BITS_X10 = 180`) or via `cfg set master.brk_bits 18` + `cfg save`.

**Expected oscilloscope values (optional):**
- Break-Low ≥ 13.5 bit times (at 19200 Bd → ≥ 703 µs; source ~937 µs)
- Delimiter > 104 µs
- Sync bit width 104 µs
- Total header ≤ 5.25 ms

> **Note on Break length:** The default value of 13.5 bits is a rough estimate / starting value. Small deviations between theoretical and measured Break length are normal (the source estimates ~18 bits, the code defaults to 13.5 bits). As long as the measured values are within an acceptable range (≥ 13.5 bits Low, Delimiter > 104 µs), no adjustment is necessary.

---

## 4. Bus and Slave with `lin rx` (Master Request)

> **Important:** `lin rx 0x0C 8` is **not** passive "listening" – it initiates a **Master Subscribe request** (SUBSCRIBE). The Master explicitly asks the Slave for its status data – exactly what happens continuously in a LIN bus with one Master and Slave(s).
We verify the Slave is present and responsive, and we validate the protocol (checksum, byte content, timing) before attempting any write operations.

> **Sequence:**
> 1. `lin status` – check Master configuration (baud rate, break, checksum, etc.)
> 2. `lin trace on` – **log all subsequent transactions (important: before the first `lin rx`!)**
> 3. `lin rx 0x0C 8` – request status from Slave (Subscribe PID 0x4C, 8 bytes)

> **Expected output** (example: on, DC12, Performance, level 5, compressor off):
> ```
> LIN SUB id=0x0C pid=0x4C enhanced len=8 [22 05 00 01 00 00 80 80] -> OK 3.2 ms
> ```

> **Error cases (abort before step 5):**
> - `TIMEOUT` or `CHECKSUM` → baud rate/checksum/break wrong (adjust step 3)
> - `ECHO_ERROR` → bus hardware collision
> - No frame after several seconds → Slave not present or CI option not enabled

> If the frame arrives and bytes look plausible (see plausibility table below), proceed to step 5 (first control frame).

**Plausibility check:**
| Byte | Expectation (example) | Meaning |
|------|----------------------|---------|
| D0   | `0x22` = `0010 0010` | Bits 0-1=2 (DC12), Bits 3-4=0 (Performance), Bit 6=0 (compressor off), Bit 5=1 |
| D1   | `0x05` | Level 5 |
| D2   | `0x00` | Condenser fan off |
| D6   | `0x00` | No error |
| D7   | `0x80` | Bit 7=1 (on), Bits 0-1=0 (side) |

If checksum **not** OK:
- Try `lin cs enhanced-np` (PID **without** parity)
- Test other baud rates: `lin baud 9600 2` (Truma default), `lin baud 19200 2`
- Document deviation in [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md)

---

## 5. First control frame **with SYNC** (TXRX method recommended)

> Rule from source: **SYNC pulse** = Send frame with SYNC bit (D7 Bit 3=1), wait ~40 ms, **send same frame without SYNC**, then read 0x0C and confirm; repeat on deviation.

> **Important:** A single `lin tx` → wait → `lin tx` → `lin rx` cannot be cleanly reproduced via the USB debugger due to typing delay and the `wait` parameter. The `txrx` commands embed the wait time in the bus transaction.

**Recommended workflow (`txrx` embeds wait time):**

```bash
# Step 1: Frame WITH SYNC → ~40 ms wait → read status
lin txrx 0x0B 22 04 80 00 00 00 00 88 rx 0x0C 8 wait 40

# Step 2: Frame WITHOUT SYNC → read status
lin txrx 0x0B 22 04 80 00 00 00 00 80 rx 0x0C 8 wait 0
```

If status after the second frame **shows level 4** → **Protocol verified**.

> **Note:** A single `lin txrx` sends only **one** frame. For the complete SYNC pulse (with SYNC → wait ~40 ms → without SYNC) you need **two `lin txrx`** back-to-back. The `wait 40` in the first command bridges the typing delay automatically.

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

> From now on, this configuration applies after every `reboot` / OTA.

---

## 7. Next step: Real Master Device in firmware

The USB debugger was only **verification**. For production operation the adapter needs an **autonomous Master Task** (`MasterDevice::poll()`) that:

1. **Sends Heartbeat**: Frame 0x0B **cyclically (~1 s)** with values **from status read** (so manual changes on the device are not overwritten).
2. **Reads status**: Frame 0x0C **cyclically**, parse values, publish to MQTT on change.
3. **Write logic** (MQTT → Bus): Only after **successful read** of 0x0C (supply bits D0 bits 0-1 taken over), then **SYNC pulse** as in step 5, confirmation by re-reading 0x0C.
4. **Error handling**: W04 "no CI master" → refrigerator reports error if master fails → Heartbeat must be **reliable**.

**Code locations (project state):**
- `components/lin_master/include/lin_master.h` → `MasterDevice` (virtual: `type()`, `name()`, `poll()`)
- `components/lin_master/src/lin_master.cpp` → `LinMaster::execute()`, `ScheduledFrame`
- `main/` → Master task start, `MasterDevice` instances **before** `start_task()`
- `components/mqtt/…` → MQTT commands (`climate/mode/set`, `climate/target_temperature/set` → translate to 0x0B)

**Minimal skeleton (pseudocode):**
```cpp
class DometicFridge : public MasterDevice {
  LinMaster* master;
  uint8_t last_status[8] = {};
  bool status_valid = false;

  void poll() override {
    // 1. Read status (Subscribe 0x0C)
    auto r = master->execute(0x0C, LinMaster::SUBSCRIBE, 8, LIN_CS_ENHANCED);
    if (r.result == OK) {
      memcpy(last_status, r.data, 8);
      status_valid = true;
      // MQTT publish if changed
    }

    // 2. Heartbeat send (Publish 0x0B with last values)
    if (status_valid) {
      uint8_t hb[8] = build_control_frame(last_status, /*sync=*/false);
      master->execute(0x0B, LinMaster::PUBLISH, 8, LIN_CS_ENHANCED, hb);
    }

    // 3. Pending MQTT write → SYNC pulse + confirmation
    if (pending_write && status_valid) {
      uint8_t frame_sync[8]  = build_control_frame(last_status, /*sync=*/true,  new_values);
      uint8_t frame_nosync[8] = build_control_frame(last_status, /*sync=*/false, new_values);
      master->execute(0x0B, LinMaster::PUBLISH, 8, LIN_CS_ENHANCED, frame_sync);
      vTaskDelay(pdMS_TO_TICKS(40));
      master->execute(0x0B, LinMaster::PUBLISH, 8, LIN_CS_ENHANCED, frame_nosync);
      // Confirmation: read 0x0C & check
      pending_write = false;
    }
  }
};
```

---

## 8. Checklist for "Real Master Device"

| ✅ | Step |
|----|------|
| ☐ | Hardware built, CI-Bus wired, refrigerator CI-option enabled |
| ☐ | Role `master`, `reboot` |
| ☐ | `lin status` → 19200 8N1, enhanced, Break 13.5 Bit |
| ☐ | `lin hdr 0x3D 0 50` (optional: + oscilloscope → Break/Delimiter/Sync OK) |
| ☐ | `lin trace on` + `lin rx 0x0C 8` → plausible status frames |
| ☐ | `lin txrx 0x0B … 88 rx 0x0C 8 wait 40` + `lin txrx 0x0B … 80 rx 0x0C 8 wait 0` → level changed, status confirmed |
| ☐ | `cfg save` |
| ☐ | `DometicFridge` as `MasterDevice` implemented, registered in `main` |
| ☐ | Heartbeat (~1 s), status read, SYNC write logic, MQTT bridge running |
| ☐ | Continuous operation test (Wi-Fi on/off, OTA, reboot) → refrigerator shows **no W04** |

---

## 9. References (all internal)

- [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md) – Protocol details, frames, error codes
- [USB_DEBUGGER.md](USB_DEBUGGER.md) – All `lin …` / `cfg …` / `log …` commands
- [LIN_MASTER.md](LIN_MASTER.md) – Master architecture, timing, Break measurement, ScheduledFrame
- [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md) – Hardware, pins, role switch (IO27)
- [CONFIG.md](CONFIG.md) – Kconfig defaults (`LIN_MASTER_BAUD`, `LIN_MASTER_BREAK_BITS_X10`, …)
- [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md) – Topics, Discovery, HA integration
- [ENTWICKLUNG.md](ENTWICKLUNG.md) – Build, Flash, Host tests

---

## 10. Common pitfalls

| Symptom | Likely cause | Remedy |
|---------|-------------|--------|
| `lin rx 0x0C` → `TIMEOUT` / `CHECKSUM` | Wrong baudrate / checksum / Break | Systematically try `lin baud …`, `lin cs …`, `lin brk bits …` |
| Status arrives but values **don't match** (e.g. level always 0) | Wrong PID parity / byte order | Test `lin cs enhanced-np`; compare raw bytes with source |
| `lin tx 0x0B` → refrigerator sets **wrong** level | Supply bits (D0 bits 0-1) not taken from status | Always read `lin rx 0x0C` first, copy D0 bits 0-1 into D0 of control frame |
| After reboot/OTA Master is gone | `role` not saved / `cfg` not saved | `role set master` → `reboot` verify; `cfg save` after parameter changes |
| W04 "no CI master" on display | Heartbeat missing / Master task crashed / watchdog | Check stack (`status` → `lin_master` task), harden heartbeat logic |

---

> **Next milestone:** If checklist in §8 is fully ✅, the adapter runs as a **real Master Device** – autonomous, MQTT-controllable, OTA-updatable, no USB debugger needed.