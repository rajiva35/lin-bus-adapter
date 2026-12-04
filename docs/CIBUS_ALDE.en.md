# Alde heater on the CI bus (Compact 3020 and 3030 Plus)

[🇩🇪 Deutsch](CIBUS_ALDE.md) | [🇬🇧 English](CIBUS_ALDE.en.md)

This document describes what the adapter speaks to an Alde heater on the CI bus, where the knowledge comes from and **what of it has not been verified on a real device**. The devices
`alde_3020` and `alde_3030p` are master devices ([MASTER_DEVICES.en.md](MASTER_DEVICES.en.md)); values and commands over MQTT: [MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md), section 10,
over RS485: [RS485.en.md](RS485.en.md) (command `CM`).

> **Status.** `alde_3030p` follows a working reference project (a Python script on a 3030 Plus). `alde_3020` uses the same frames, but its particulars are **assumptions from secondary
> sources** and are not confirmed on a device anywhere (section 6). There is no measurement on a real device yet. Both devices are **untested on the bus** in this version; the host
> tests check the logic against a simulation, not against a heater. Use at your own risk, this controls a gas heater.

## 1. Two buses

| | CI bus (external) | Internal bus |
|---|---|---|
| Line | 19200 baud 8N1, enhanced checksum | 9600 baud, enhanced checksum (3020 HE 8N2, 3030 Plus 8N1) |
| Frames | `0x1A` control, `0x1B` status, `0x3C` log-on | differ per model (section 7) |
| Role of the heater | LIN slave, the adapter is master | control panel and heater controller talk to each other |
| In the adapter | **implemented** (master devices `alde_3020`, `alde_3030p`) | **read only implemented** (observer, sections 7 and 9) |

Both devices use the same frame IDs (`0x1A`, `0x1B`) and therefore exclude each other (one heater). They are compatible with the Dometic fridge (`0x0B`, `0x0C`) if the same line
(19200 8N1, enhanced, break 13.5 bit) is physically shared.

## 2. Frames

All frames have 8 data bytes and the **enhanced** checksum (the PID is part of the sum), the log-on frame included.

### Control frame `0x1A` (master → heater)

The frame carries the **whole desired state**, not just a change. The adapter therefore reads the status fresh before every write and sends everything unchanged back.

| Byte | Bits | Content |
|---|---|---|
| 0–2 | | always `0x00` (the source `CI-Alde.md` shows `X1 00 01`, the 3030 practice sends `00 00 00`, see section 6) |
| 3 | 0–5 | setpoint zone 1 |
| 3 | 6 | gas on (request) |
| 3 | 7 | gas valve: **not writable**, the value read is echoed back |
| 4 | 0–5 | setpoint zone 2 (3020 only; otherwise sent back as read) |
| 4 | 6–7 | electric power 0..3 kW |
| 5 | 0 | panel on |
| 5 | 3–4 | hot water: 0 off, 1 normal, 2 boost, 3 auto (3020 only) |
| 5 | 6 | AC auto (writable on the 3020 only) |
| 5 | 1, 2, 5, 7 | panel busy, error, AC present, pump: **not writable**, sent back as read |
| 6–7 | | `0xFF` |

### Status frame `0x1B` (heater → master, PID `0x5B`)

| Byte | Content |
|---|---|
| 0, 1, 2 | actual temperature zone 1, zone 2, outdoor |
| 3, 4, 5 | as in the control frame (setpoints, gas, valve, power, panel, water, AC, pump) |

### Log-on frame `0x3C` (master → heater, no response)

`10 06 B2 00 DE 41 <function ID lo> <hi>`: NAD `0x10`, `0xB2` (Read By Identifier), supplier `0x41DE` (Alde), function ID **0x0003 = 3030 Plus**, **0x0001 = 3020**.
The 3030 Plus accepts control frames only after this frame. The adapter sends it **while the device is offline**, before every status read (50 ms pause after it). As soon as a valid status
arrives it is dropped; if the device fails, it precedes the reads again.

### Temperatures

| Field | Encoding |
|---|---|
| Actual value (byte 0–2) | `0x00..0xFA` = value · 0.5 − 42 °C (−42 to +83 °C); `0xFB` below, `0xFC` above, `0xFD` no sensor, `0xFE` not used, `0xFF` invalid |
| Setpoint (6 bit) | `0x00..0x32` = 5.0 to 30.0 °C in 0.5 steps; `0x3B` below 5, `0x3C` above 30, `0x3D` sensor, `0x3E` unused, `0x3F` invalid; `0x33..0x3A` are undefined and count as invalid |

Invalid values appear in MQTT as `null`. Without a valid setpoint in the status read, the adapter writes 5.0 °C for zone 1 on a change (frost protection, the smallest assumption).

## 3. Differences between the models

| | 3030 Plus (`alde_3030p`) | 3020 (`alde_3020`) |
|---|---|---|
| Zone 2 | not used (actual value `0xFE`) | setpoint and actual value |
| AC auto (byte 5 bit 6) | echoed | writable |
| Water mode 3 (auto) | does not exist, a value read as auto counts as normal | writable |
| Function ID of the log-on frame | `0x0003` (reference project) | `0x0001` (**assumption**, from the mapping table in `PROTOCOL.md`) |
| Backing on a device | reference project exists | **none** |

## 4. Sequence in the adapter

- **Reading:** a "read `0x1B`" slot every 1 s. Three failures in a row = offline, the first valid frame = online again.
- **Writing:** commands (MQTT, RS485) are queued and merged, then a fresh status read, then the control frame. After 300 ms (without holding the bus) it reads back;
  if the status differs from the target, the same frame is repeated (at most three times). A value that is already set writes nothing.
- **No heartbeat:** the adapter sends only on command. The 3030 script works this way; the ESPHome components send every 500 ms from a desired state with start values and would
  overwrite the heater's state at boot.
- **Offline:** commands are rejected immediately, nothing is held in reserve.
- **Line:** 19200 baud 8N1, break 13.5 bit (the adapter default).

## 5. Device values (fixed in the source)

Profile, frame IDs, function ID, poll interval and tries are `constexpr` in `main/alde_ci.h` and `main/alde_proto.cpp`. Only `dev.<id>` changes at run time.

## 6. Assumptions and open points

None of this is verified on a device. The "Check" column says how to tell.

| No. | Assumption | Check |
|---|---|---|
| 1 | **A break of 13.5 bit is enough.** The 3030 script sends a break of about 8 ms, the ESPHome component about 2 ms; the adapter default is about 0.7 ms. | If the heater does not answer, lengthen the break and measure. |
| 2 | **The 3020 needs the log-on frame with function ID `0x0001`**, or it ignores it harmlessly. | Control frame is accepted or not. |
| 3 | **The checksum of the log-on frame is enhanced** (as in the 3030 script), not classic as in LIN diagnostics. | No effect on the device: try classic. |
| 4 | **Byte 3 bit 7 (gas valve)** is echoed from the status read, on the 3020 too. The ESPHome 3020 component instead sets it together with "gas on". | Switch gas and watch the bit in the status. |
| 5 | **Byte 0–2 of the control frame are `00 00 00`.** `CI-Alde.md` says `X1 00 01`; probably a placeholder. | Is the frame accepted? |
| 6 | **Meaning of byte 3 bit 7 / "Gas pro"** in `CI-Alde.md` is read as the gas valve. | as 4. |
| 7 | **Reading back after 300 ms** is enough for the heater to report the new state. | If it reports later, `not applied` stays: increase the wait. |
| 8 | **The break reaches the UART as byte `0x00`** (observer in the slave role, 8N2 on the 3020 HE). | No frames are recognised: `slave.observer on` shows what arrives (lines with `INVALID` or `partial`). |

## 7. Internal bus (9600 baud): findings and decoder

From the project `alde-3020he-lin` (3020 HE, values verified against the service menu and the control panel) and the 3030 reference project. The **decoders** exist as pure functions (`main/alde_bus.*`, tested on the
host against real frames from the sources). In the slave role they are connected to the observer and publish ([MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md), section 11); in the master role through a pin (section 9).

**Line:** 9600 baud, enhanced checksum (diagnostic frames `0x3C`/`0x3D` classic). The 3020 HE sends 8N2, the 3030 Plus 8N1. The control panel is the LIN master, the heater and the air conditioning unit only answer. The
schedule is fixed: eleven slots in always the same order, one cycle takes 388 ms (measured over 1752 frames without deviation). Every slot has a publisher, there is no free one.

The decoder only receives valid frames with eight data bytes (parity and checksum are checked beforehand) and does not know where the bytes come from. The **model has to be given**, it cannot be recognised from the bus:
**same ID, different content** (`0x15` is the applied electric power on the 3020 HE and the temperature frame on the 3030 Plus; with the wrong decoder a glycol value of 0 °C would result). Every value has a plausibility
limit, a value outside it is discarded and the frame then stays a line in the observer log only. Several values of one frame are checked individually. An unknown state never becomes "off".

**Encoding:** temperatures are 16 bit little-endian in decikelvin, °C = (value − 2730) / 10 (3020 HE; `0xFFFF` and `0x7FFF` mean "not available"). Current and voltage are 16 bit little-endian with bit 15 set as a type
marker, value = (value & 0x7FFF) / 100; without bit 15 the value is discarded. The 3030 Plus delivers temperatures in 0.1 °C.

| Model | ID | Bytes | Value | Range (discarded outside) | Confidence |
|---|---|---|---|---|---|
| 3030 Plus | `0x15` | 0–1 | Glycol | 0.0 to 120.0 °C | verified |
| 3030 Plus | `0x15` | 2–3 | Hot water | 0.0 to 90.0 °C | verified |
| 3020 HE | `0x03` | 0–1 | Heat command (setpoint only without active air conditioning, see below) | above 4.0 to below 40.0 °C | measured |
| 3020 HE | `0x04` | 0–1 | Hot water target (0 °C = off, 50 °C, 65 °C) | 0.0 to below 100.0 °C | verified |
| 3020 HE | `0x05` | 0 | Gas: `04` on, `02` off (`00` and `01` occur, meaning unknown: nothing) | only these two values | verified |
| 3020 HE | `0x06` | 0–1 | permitted electric power in watts (1000 / 2000 / 3000, drops on its own during load shedding) | 0 to 5000 W | verified |
| 3020 HE | `0x07` | 0–1 | Room temperature | above −20.0 to below 60.0 °C | verified |
| 3020 HE | `0x07` | 5 | Hot water boost (`04` on, `00` off) | only these two values | measured |
| 3020 HE | `0x13` | 0–1 | PCB temperature | above −30.0 to below 150.0 °C | verified |
| 3020 HE | `0x15` | 0–1 | applied electric power in watts (so far 0, 1000, 2000) | 0 to 5000 W | verified |
| 3020 HE | `0x16` | 4–5 | Water temperature | above −30.0 to below 130.0 °C | verified |
| 3020 HE | `0x16` | 6–7 | Battery voltage | above 0.00 to below 40.00 V | verified |
| 3020 HE | `0x1B` | 0–1 | Glycol | above −30.0 to below 130.0 °C | verified |
| 3020 HE | `0x1B` | 2–3 | Mains current of the whole caravan | 0.00 to below 100.00 A | verified |
| 3020 HE | `0x1B` | 6 | Burner fan, byte × 32 rpm (0 = burner off, a valid value) | 0 to 8160 rpm | verified |

**verified:** compared against the service menu of the control panel or a documented operation on the panel (one device). **measured:** determined from bus data only, without a cross-check outside the bus.

**Heat command (`0x03`):** The field is not a setpoint but the heat command computed by the control panel. With the air conditioning inactive it carries the setpoint. With it active and the target above the room
temperature it carries the target, with the target below it carries the room temperature minus 3.0 °C. The source backed this with 205 measurement pairs without deviation; the switching threshold and a possible
hysteresis are unresolved. The state of the air conditioning can be read from the response behaviour of `0x08` (not from the compressor flag).

Not decoded, only a line in the observer log:

- 3030 Plus: all IDs except `0x15`; bytes 4–7 of `0x15` are unknown.
- 3020 HE: `0x08` (mirror of `0x17` bytes 2–3, air conditioning), `0x17` (air conditioning: target only while the unit is awake, light level, compressor flag), `0x3C`/`0x3D` (transport protocol, diagnostics with a
  97-byte block, only partly decoded). `0x15` bytes 4–5 (`FC 08` in the capture) and `0x16` bytes 0–3 are undocumented.
- Control is not solved: not one command has ever changed anything, the application layer is Alde's own and unknown. The adapter only reads here.

**Modes:** the decoder is connected to the observer in each mode. Both modes are implemented; the pin input of the master role is described in section 9. The devices use the same ids as the CI master devices (`alde_3020`, `alde_3030p`, the same switch `dev.<id>`), the role of the adapter decides:

| Role | Switch | Input | Topics |
|---|---|---|---|
| Master | `dev.<id>` with `alde.tap_pin` ≥ 0 | GPIO tap on the internal bus (free pin, input-only pins such as IO34/IO35 are intended; **not** IO27, that is the role pin) | CI master under `<base>/master/<id>/…`, observer under `<base>/slave/<id>/…` |
| Master | `dev.<id>` without pin (`alde.tap_pin` = −1) | none | only `<base>/master/<id>/…` |
| Slave | `dev.<id>` | real UART (9600 baud, enhanced, 8N2 on the 3020 HE and 8N1 on the 3030 Plus), read only, a second box with a LIN transceiver on the internal bus | `<base>/slave/<id>/…` |

Both observer variants share the same entities and topics (`<base>/slave/<id>/…`); as with `inetbox` they only appear after the first valid frame. Running both on one bus
is not intended. All decoded values are intended as entities; the confidence level "measured" is named in the table above.

## 8. Sources

- `alde_3030_plus` (PROTOCOL.md, alde_mqtt.py): CI bus and red bus of the 3030 Plus, working.
- `esphome-alde-3020`: ESPHome components; the 3020 component is unverified.
- `CI-Alde.md`, `Alde-decoding.md`, `Alde-Logging.md`: captures and notes from the community.
- `alde-3020he-lin` (Mellowgroup; code MIT, documentation CC BY 4.0): passive decoding of the internal bus of the 3020 HE, with service-menu comparison, plausibility limits and captures. Basis of the 3020 decoding in section 7.

## 9. Observer input on a pin (master role)

When the adapter runs as master on the CI bus and `dev.alde_3020` or `dev.alde_3030p` is switched on, it can additionally listen to the **internal bus** of the heater through a GPIO pin. Without a pin (`alde.tap_pin` = −1, default) only the CI master device runs.
With a pin the values of the observer appear under `<base>/slave/<id>/…` ([MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md), section 11), in the same Home Assistant device as the entities of the CI master. `slave list` then shows the device as "active as observer at GPIO…".
Running both on the same bus is not intended (the pin reads the **internal** bus, the CI master writes on the **CI bus**). **The pin input is untested on the device.**

**Setting:** `cfg set alde.tap_pin 34`, then reboot. **GPIO 23, 33, 34 and 35** are suitable; GPIO 34 and 35 are input-only pins without an internal pull. **Not** the role pin (GPIO 27, an output in the master role), not the LIN, UART and RS485 pins, not CS and not the fault LED.
At start the adapter checks the pin and reports in the log why the input stays off (pin does not exist, used by the firmware, no Alde master device active).

**Levels:** The internal bus is at vehicle supply level (around 12 V), a GPIO tolerates 3.3 V. The pin needs a **voltage divider and a clamp**, never the bus line directly:

- Divider 22 kΩ (to the bus) and 10 kΩ (to ground), the pin sits at the midpoint. This gives: high on the bus from about 7.9 V, low on the bus up to about 2.6 V (GPIO thresholds at about 0.25 × and 0.75 × 3.3 V, calculated, not measured).
- A clamp at the pin against overvoltage (3.3 V zener diode to ground or Schottky diode to 3V3).
- **Common ground** with the bus.
- Before the first connection check with an oscilloscope at the pin that the level lies between about 0 V and 3.3 V and the edges are clean.

The adapter sends nothing on this pin. Even a wrongly wired pin only affects the bus through the load of the divider.

**Technique:** An interrupt on both edges puts time and level into a ring (1024 edges), a task turns them into bytes (break = low for at least 10 bit times, as byte `0x00`) which the observer evaluates like the bytes of a UART.
The bytes are reconstructed from the edge times; glitches and framing errors are discarded and counted. The line is fixed per model: 9600 baud, 3020 HE with 8N2, 3030 Plus with 8N1, enhanced.
