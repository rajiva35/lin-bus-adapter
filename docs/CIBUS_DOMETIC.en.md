# Dometic refrigerators on the CI bus (RC 10.4 and RM 10) – Background for Reverse Engineering

Part 1 describes the compressor refrigerator RC 10.4 (`dom_rc10`), [part 2](#part-2-absorption-refrigerator-rm-10-dom_rm10) the absorption refrigerator RM 10 (`dom_rm10`).

[🇩🇪 Deutsch](CIBUS_DOMETIC.md) | [🇬🇧 English](CIBUS_DOMETIC.en.md)

**Source: secondary sources (community projects), own measurements see "Measured frames".** Dometic does not publish the CI bus specification. Everything below comes from a community project and applies there to an **RCL 10.4EP**, not to the RC 10.4. According to the project the 10 series (RC/RCL/RCS/RCD 10) shares the interface; whether
this is identical for the RC 10.4 has to be checked on the device.

## Sources

* GitHub `Morett85/esphome-dometic-cibus` (MIT): ESPHome, ESP32 + LIN transceiver as **master**, tested on an RCL 10.4EP. The project names as its basis the
  documentation of the Pekaway VAN_PI bridge `DometicRC10` (file not read by myself there) and a community "CI-BUS LIN decoder" spreadsheet. It also states that the
  fridge interior temperature is **not** in the status frame.
* Pekaway documentation: the CI option must be **enabled in the refrigerator menu**.
* Dometic installation instructions: "CI-BUS" connection on the refrigerator (cable, 12 V supply separate). Pin assignment there only as a drawing.
* Elektor Labs "CI-BUS sniffer" (2023): specification for members only, physical layer differs per manufacturer (LIN or RS485). For the Dometic 10 series LIN is
  documented by the project above.

## Physical / timing (according to the source)

| Property | Value |
|---|---|
| Bus | LIN 2.x, ESP32 is **master**, refrigerator is slave |
| Baud rate / format | 19200, 8N1 |
| Checksum | Enhanced: sum of PID + data with carry, inverted. The given PIDs (0x4C, 0x8B) are the standard PIDs **with** parity |
| Break | the source sends 0x00 at 9600 baud (approx. 18 bit times low at 19200) |
| Slave silence | Without a master the refrigerator reports error **W04 "no CI master"** |

## Frames (all 8 data bytes)

**Status, ID 0x0C (PID 0x4C), from the refrigerator**

| Byte | Bits | Meaning |
|---|---|---|
| D0 | 0–1 | Supply: 0 = AC, 1 = DC24, 2 = DC12 |
| D0 | 3–4 | Mode: 0 = Performance, 2 = Silent, 3 = Turbo |
| D0 | 5 | always 1 in the captures |
| D0 | 6 | Compressor running |
| D1 | – | Cooling level 1–5 |
| D2 | 1 | Condenser fan running |
| D2 | 5 | Door open |
| D3 | 2 / 3 | Fan 1 / 2 present |
| D6 | 0–6 | Error code (0 = none); bit 7 is always set |
| D7 | 0–1 | Side |
| D7 | 2 | Lock (read only) |
| D7 | 3 | SYNC |
| D7 | 4 | c_mode (read only; set in all measurements, also with the device switched off) |
| D7 | 7 | Refrigerator switched on |

Examples (on, DC12, Performance, level 5): `22 05 00 01 00 00 80 80` (compressor off), `62 05 02 01 00 00 80 80` (compressor + fan on).

**Control, ID 0x0B (PID 0x8B), from the master**

| Byte | Value |
|---|---|
| D0 | `0x20` \| mode << 3 \| supply bits (taken from status D0 bits 0–1) |
| D1 | Level 1–5 |
| D2 | `0x80` |
| D3–D6 | `0x00` |
| D7 | On << 7 \| **SYNC** << 3 (bit 4 = c_mode, bit 2 = lock: unused) |

A change is adopted with a **SYNC pulse**: send the frame with the SYNC bit, wait approx. 40 ms, send the same frame without SYNC, then read 0x0C and confirm; repeat
on deviation. The frame takes all values from the status read last and changes only what is wanted, so that settings made on the device
are not overwritten. Between changes the source additionally sends the frame cyclically as a heartbeat; this adapter does not,
it only reads the status (on W04 a heartbeat would have to be added). Example level 4, Performance, on, DC12: `22 04 80 00 00 00 00 88` (SYNC), then `… 80`.

**Error codes (source):** 1 W01 defrost NTC1 · 2 W02 air NTC2 · 3 E03 display↔power module · 4 W04 no CI master · 10 W10 door open > 2 min · 11 W11 battery voltage ·
14 W14 evaporator fan · 17/18 defrost heater · 19 W19 battery empty · 26 W26 ambient sensor · 32 E32 condenser fan · 33 E33 compressor does not start · 34 E34
compressor overload · 35 E35 control overtemperature.

## Measured frames (read only)

Always the command `lin rx 0x0c 8` (19200 8N1, default checksum `enhanced`, echo check on, default break). Every frame took 9.0 to 9.1 ms.

| State of the refrigerator | D0 … D7 | Checksum |
|---|---|---|
| level 2 | `22 02 02 05 00 00 80 90` | `0x77` |
| level 1 | `22 01 02 05 00 00 80 90` | `0x78` |
| level 1, door open | `22 01 22 05 00 00 80 90` | `0x58` |
| switched off | `22 01 02 05 00 00 80 10` | `0xF8` |
| switched on again | `22 01 02 05 00 00 80 90` | `0x78` |

All five checksums match **enhanced with the parity PID 0x4C** (recalculated). It follows:

* 19200 8N1 and checksum `enhanced` with PID `0x4C`; D1 = cooling level (level 2 → `02`, level 1 → `01`); D7 bit 7 = switched on (on `0x90`, off `0x10`); D6 = `0x80` (error code 0, bit 7 set) as in the source;
  D0 = `0x22` in all samples (according to the table of the source: supply DC12, mode Performance, bit 5 set, compressor bit 6 not set).
* D2 bit 5 (`0x20`) is set with the door open. This is not in the source.
* Deviations from the source's example (RCL 10.4EP): D3 = `0x05` (bits 0 and 2, the source shows `0x01`), D7 bit 4 (`0x10`, c_mode) set in all frames, also with the device switched off.

Errors and diagnosis of the master (echo, checksum) are described in [LIN_MASTER.en.md](LIN_MASTER.en.md).

## Consequences for this adapter

1. The master UART is **19200 8N1** (Kconfig `LIN_MASTER_BAUD`/`LIN_MASTER_STOP_BITS`, at runtime `master.baud`/`master.stop`).
2. Default checksum `enhanced` with parity PID (`enhanced-np` remains selectable).
3. The break mechanism ("lower the baud rate") matches the source; at 19200 baud 13.5 bits calculate to approx. 703 µs low (break baud rate 12800). The source sends with
   approx. 18 bits (937 µs). The refrigerator answers the default break of 13.5 bits; `lin brk bits 18` is only needed if a device does not accept the shorter break.
4. The device `dom_rc10` in the registry ([MASTER_DEVICES.en.md](MASTER_DEVICES.en.md)) fixes 19200 8N1 and the frame IDs 0x0B/0x0C, reads the status (0x0C) every 2 s and writes changes with the SYNC pulse (0x0B). There is no cyclic heartbeat. State and commands via MQTT: [MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md). Over RS485 the same functions are available purely passively as `#:CM…#` (master 1, [RS485.en.md](RS485.en.md)).
5. Write only after successfully reading the status (supply bits are taken from there).

## Reading the status with the debugger (read only)

Prerequisite: role master (`role set master`, `reboot`), because `lin` exists only in master operation.

```
lin status
lin rx 0x0C 8        # read status; expectation: len=8 [8 bytes] -> OK
```

A console command prints its own result; `lin trace on` changes nothing about that. It only shows transactions from other sources, e.g. the status polling of an
active `dom_rc10` device. With `dom_rc10` active, `lin rx` keeps working; only `lin baud/brk/cs` with a value are locked
([MASTER_DEVICES.en.md](MASTER_DEVICES.en.md), section 4). For experiments with other line values, switch the device off first (`cfg set dev.dom_rc10 off`, `cfg save`, `reboot`).

Only once the status arrives plausibly (checksum accepted, values match the display) try control commands (`lin tx 0x0B …`). A frame 0x0B without correct status values
can change operating mode and level. For comparison try `lin cs enhanced-np` and other baud rates; if the refrigerator deviates, document the deviation here.


---

# Part 2: Absorption refrigerator RM 10 (`dom_rm10`)

The 10-series absorption refrigerator (RM 10 / RML 10) uses the same frame IDs `0x0B` and `0x0C` as the compressor refrigerator in part 1, but has **a different byte layout**. The adapter maps it
as its own master device `dom_rm10` ([MASTER_DEVICES.en.md](MASTER_DEVICES.en.md)); values over MQTT: [MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md), section 10, over RS485: [RS485.en.md](RS485.en.md) (command `CM`).

> **Status.** No Dometic absorption refrigerator is available in development. Everything here follows **secondary sources** (section 2.7), and the sources **partly contradict each other** (section 2.6). The device is **not verified on a bus**.
> Version 1 can **only read**: the control frame `0x0B` has not worked on the RM anywhere (section 2.5), so the adapter sends nothing but the status poll. Use at your own risk.

## 2.1 Bus and status frame `0x0C`

As in part 1: LIN, 19200 baud 8N1, the adapter is the **only master** (an original control panel on the same line would interfere with it). The refrigerator has to be **switched on** (electronics awake), otherwise
it does not answer. The status frame has 8 data bytes:

| Byte | Content |
|---|---|
| 0 | Bits 0–2 selected mode: `1` auto, `3` gas, `5` 12 V, `7` 230 V (`0` off according to the community, not observed; `2`, `4`, `6` not described). Bits 3–4 energy source in use (assumption, section 2.4, no. 4): `1` gas, `2` 12 V, `3` 230 V |
| 1 | level 1–5 as a plain number |
| 2 | always `02` so far, not interpreted |
| 3 | error code (observed: 0, 6, 50; section 2.3) |
| 4 | bit field. Bit 4 = door open. Observed: `06` closed, `0E` closed (bit 3 "power/reset" according to the source), `16` open, `1E` open |
| 5 | `21`–`22` so far, not interpreted (not the interior sensor according to the source; the community says "FAN State") |
| 6–7 | always `00` so far |

Example: `19 04 02 00 06 15 00 00` = auto, 230 V, level 4, no error, door closed. The five observed values of byte 0 (names according to the source): `09` auto gas, `0B` gas, `15` 12 V, `19` auto 230 V, `1F` 230 V.
When the source project scanned all IDs (`0x00`–`0x3F`) it found only `0x0C`. The frame contains neither voltages nor a temperature.

## 2.2 Differences to part 1 (RC 10) and to the Thetford N4000

| | Dometic RC 10 (part 1, measured) | Dometic RM 10 (RML 10.4T, observed) | Thetford N4000 (sources) |
|---|---|---|---|
| Source/mode | D0 bits 0–1 supply, bits 3–4 performance/silent/turbo | D0 bits 0–2 auto/gas/12 V/230 V, bits 3–4 source in use (assumption) | D0 bits 0–2 the same, bit 3 night |
| Level | D1 = 1…5 | D1 = 1…5 (one level) | D1 two nibbles (fridge, freezer) |
| Door | D2 bit 5 | D4 bit 4 | D2 bit 0 is the door heater |
| Error | D6 | D3 | D3 |
| Voltages | – | none | D4 mains, D5 on-board voltage |
| Control | SYNC pulse needed | unknown | no SYNC |

Because the layouts differ, a wrongly chosen device decodes nonsense (`dom_rc10` on an absorption refrigerator or the other way round). The raw frame (`diagnostics.frame` in the MQTT state) shows which layout is present. All four
refrigerator devices of the adapter (`dom_rc10`, `dom_rm10`, `thet_t2000`, `thet_n4000`) use `0x0B`/`0x0C` and exclude each other. The absorber is compatible with the Alde heater (`0x1A`/`0x1B`).

## 2.3 Sequence in the adapter and error codes

- **Reading:** every 1 s a slot "read `0x0C`" (assumption, no. 8). Three failures in a row = offline, the first valid frame = online again.
- **Checksum:** The start is `enhanced`. If the refrigerator answers with a wrong checksum and no answer has been valid yet, the adapter switches to classic after 500 ms and (if that does not fit either) back, once per
  variant. The first valid answer fixes the checksum. The line profile of the device stays `enhanced` (19200 8N1, break 13.5 bit), so it is compatible with the Alde heater on one line.
- **No wake header, no SYNC, no heartbeat:** The source project only polls the status and gets answers.
- **Error codes** (byte 3): `0` none, `6` "12 V cables disconnected", `50` "No gas". Other codes are not known and appear as `unknown`, the code itself stays visible as a number.
  While the refrigerator does not answer, the error text shows `No response from fridge`. The Thetford error table is **not** adopted.
- **Values (fixed in the source):** profile, frame IDs, poll interval and offline threshold are `constexpr` in `main/dometic_absorber.h`, byte layout and texts in `main/dometic_absorber_proto.cpp`. Only
  `dev.dom_rm10` changes at run time (`cfg set dev.dom_rm10 on`, `cfg save`, restart; role master).

## 2.4 Assumptions and open points

None of this has been verified on a device. The "Check" column says how to tell. Please report results with **model, connection and raw frame**.

| No. | Assumption | Check |
|---|---|---|
| 1 | **A break of 13.5 bit is enough** (as on the RC 10). | If the refrigerator does not answer, lengthen the break and measure. |
| 2 | **Checksum:** The library of the source project accepts both variants, which one the refrigerator uses is open. The adapter starts with enhanced and switches if needed. | If the refrigerator comes online (entity "Online"), one of the two fits. If it stays offline: report a capture. |
| 3 | **No wake header needed.** The source project polls without one and gets answers. | – |
| 4 | **Byte 0, bits 3–4 = energy source in use** (1 gas, 2 12 V, 3 230 V). All five observed values fit. Against the alternative "bit 3 = night like on the Thetford" speaks that the community's Dometic table knows no night variants. | Compare the frame in the modes auto (on gas and on mains), gas, 12 V and 230 V. |
| 5 | **The level is the plain number 1–5.** The community table lists `8, 4, C, 2, A`: presumably the same values written mirrored (LSB first). Plain numbers are observed, also on the RC 10. | Change the level on the display and compare byte 1. |
| 6 | **"Off" is mode `0`** (community). Not observed on the RML. | Switch the refrigerator off on the display and read byte 0. |
| 7 | **Error codes:** only 0, 6 and 50 are known (texts from the source project). | Report further codes with the raw frame. |
| 8 | **Polling every 1 s** is enough. The source project polls every 200 ms, the RC 10 every 2 s. | If the refrigerator shows an error like "no CI master" at 1 s, shorten the interval. |
| 9 | **Byte 2, byte 4 (except bit 4), byte 5** are not interpreted and only appear in the raw frame. | Change door, level, mode and watch the raw frame. |
| 10 | **Only the RML 10.4T has been observed.** Other RM/RML models may differ. | Report model and raw frame. |

## 2.5 Why read only

The source project tried the control frame `0x0B` with mirrored status and with a changed level, **without any effect**. The community write-up names a layout (byte 0 mode, byte 1 level, byte 2
door heater, bytes 3/4 clock time as BCD, the rest `FF`) that is **unconfirmed** and, for the level encoding (no. 5), conflicts with the observations. On a refrigerator with a gas burner the adapter does
not write on suspicion. Writing follows once a capture of the original control panel is available (section 2.8).

## 2.6 Contradictions between the sources

| Topic | Finding | Decision in the adapter |
|---|---|---|
| Level | community `8, 4, C, 2, A`; source project and RC 10: `1`–`5` | plain number |
| Byte 0, bit 3 | Thetford table "night", the Dometic table knows no night variants, the source project does not name it | bits 3–4 as the source in use (assumption no. 4), marked in the JSON and as a diagnostic entity |
| Error codes | observed 6 "12 V cables disconnected"; the Thetford table lists 6 "DC Volt out of range" | only the observed codes with text |
| Control frame | community: layout with clock time; source project: no effect | no writing |

## 2.7 Sources

- `YpsilonTM/esphome-caravan-fridge-cibus` (ESPHome, ESP32-C6 as LIN master on the **RML 10.4T**, read only, GPL-3.0; the bundled LIN library `swifty99/linbus` is GPLv3 as well): status frame, byte assignment, example frames.
- `CI-Dometic.md`: write-up from the community with no known author and no licence statement (tables for the refrigerator and further Dometic devices). Only **facts** are taken (byte meanings), no wording.

The adapter contains **no code** from these projects. The frames and values are protocol knowledge, implemented anew.

## 2.8 Testing with a refrigerator

1. **As master (read only):** **Disconnect** the original panel, switch the refrigerator on, `cfg set dev.dom_rm10 on`, `cfg save`, role master, restart. With `lin trace on` the log shows the transactions of the device,
   `diagnostics.frame` in the MQTT state shows the raw frame read last.
2. **For each row of the table in section 2.4** report the result with model, connection and raw frame.
3. **Preparing for writing:** Attach the adapter as a slave observer to the CI bus with the original control panel (`cfg set slave.observer on`, line 19200 8N1, [USB_DEBUGGER.en.md](USB_DEBUGGER.en.md)) and capture the
   control frame `0B` of the panel while changing mode, level and clock time.
