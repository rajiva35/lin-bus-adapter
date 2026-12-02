# Alde heater on the CI bus (Compact 3020 and 3030 Plus)

This document describes what the adapter speaks to an Alde heater on the CI bus, where the knowledge comes from and **what of it has not been verified on a real device**. The devices
`alde_3020` and `alde_3030p` are master devices ([MASTER_DEVICES.en.md](MASTER_DEVICES.en.md)); values and commands over MQTT: [MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md), section 10,
over RS485: [RS485.en.md](RS485.en.md) (command `CM`).

> **Status.** `alde_3030p` follows a working reference project (a Python script on a 3030 Plus). `alde_3020` uses the same frames, but its particulars are **assumptions from secondary
> sources** and are not confirmed on a device anywhere (section 6). There is no measurement on a real device yet. Both devices are **untested on the bus** in this version; the host
> tests check the logic against a simulation, not against a heater. Use at your own risk, this controls a gas heater.

## 1. Two buses

| | CI bus (external) | Internal bus |
|---|---|---|
| Line | 19200 baud 8N1, enhanced checksum | 9600 baud 8N1, enhanced checksum |
| Frames | `0x1A` control, `0x1B` status, `0x3C` log-on | differ per model (section 7) |
| Role of the heater | LIN slave, the adapter is master | control panel and heater controller talk to each other |
| In the adapter | **implemented** (master devices `alde_3020`, `alde_3030p`) | **not implemented** (findings only, section 7) |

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
| 7 | **The 3020 has a CI bus connector at all** with 19200 baud. The README of the ESPHome 3020 component says 9600 baud, its code 19200 baud; the component is a clone of the 3030 logic. | Connector and baud rate on the device. |
| 8 | **Reading back after 300 ms** is enough for the heater to report the new state. | If it reports later, `not applied` stays: increase the wait. |

## 7. Internal bus (9600 baud): findings, not implemented

From community captures (3020 HE) and the 3030 reference project. For the adapter a **receive-only observer** is planned (see below); there is no code for it so far.

- The frames differ per model: the 3020 HE shows `03, 04, 05, 06, 07, 13, 15, 16, 1B, 3C`, the 3030 Plus has only `0x15` decoded. **Same ID, different content** (e.g. `0x15`).
- Temperatures of the 3020 HE are 16 bit little-endian in **tenths of a kelvin** (`0x0B72` = 20.0 °C, `0x0AAA` = 0 °C, `0x0D34` = 65 °C). The 3030 Plus reports glycol and hot water in 0.1 °C.
- Powers are 16 bit in watts (`0x07D0` = 2000 W).
- Hypotheses: ID `0x15` bytes 4–5 = 2300 → 230.0 V; `0x7FFF` = invalid.
- Contradictions in the capture: frame `0x16` byte 6 (`31`, `45` or `59`), comment column shifted. Frames without checksum. Device and bus of the captures are unknown.

**Plan (not implemented yet):** a decoder for the internal bus only receives valid frames (the observer's parser checks parity and checksum) and does not know where the bytes come from. It uses the same
ids as the CI master devices (`alde_3020`, `alde_3030p`, the same switch `dev.<id>`), the role of the adapter decides:

| Role | Switch | Input | Topics |
|---|---|---|---|
| Master | `dev.<id>` with `alde.tap_pin` ≥ 0 | GPIO tap on the internal bus (free pin, input-only pins such as IO34/IO35 are intended; **not** IO27, that is the role pin) | CI master under `<base>/master/<id>/…`, observer under `<base>/slave/<id>/…` |
| Master | `dev.<id>` without pin (`alde.tap_pin` = −1) | none | only `<base>/master/<id>/…` |
| Slave | `dev.<id>` | real UART (9600 8N1, enhanced), read only, a second box with a LIN transceiver on the internal bus | `<base>/slave/<id>/…` |

Both observer variants share the same entities and topics (`<base>/slave/<id>/…`); as with `inetbox` they only appear after the first valid frame. Running both on one bus
is not intended. The models have separate decoders because frames and units differ (see above).

## 8. Sources

- `alde_3030_plus` (PROTOCOL.md, alde_mqtt.py): CI bus and red bus of the 3030 Plus, working.
- `esphome-alde-3020`: ESPHome components; the 3020 component is unverified.
- `CI-Alde.md`, `Alde-decoding.md`, `Alde-Logging.md`: captures and notes from the community.
