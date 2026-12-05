# Thetford refrigerator on the CI bus (T2000 and N4000)

[🇩🇪 Deutsch](CIBUS_THETFORD.md) | [🇬🇧 English](CIBUS_THETFORD.en.md)

This document describes what the adapter speaks to a Thetford refrigerator over the CI bus, where the knowledge comes from, and **what has not been verified on a real device**. The devices `thet_t2000`
(compressor series T2000) and `thet_n4000` (absorption series N4000) are master devices ([MASTER_DEVICES.en.md](MASTER_DEVICES.en.md)); values and commands over MQTT:
[MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md), section 10, over RS485: [RS485.en.md](RS485.en.md) (command `CM`).

> **Status.** No Thetford refrigerator is available in development. Everything here follows **secondary sources** (two community projects and a write-up without an author, section 8), and the sources
> **contradict each other in several places** (section 7). The devices are **not verified on a bus**; the host tests check the logic against a simulation, not against a refrigerator.
> Section 6 is the checklist for testers. Use at your own risk.

## 1. Bus and frames

The refrigerator is a LIN slave on the CI bus (19200 baud 8N1). The adapter is the **only master** there: an original control panel on the same line would interfere with it. There are two frames,
both with 8 data bytes:

### Status frame `0x0C` (refrigerator → master)

| Byte | Content |
|---|---|
| 0 | Bits 0–2 operating mode: `0` off (N4000 also `2`), `1` auto, `3` gas, `5` 12 V, `7` 230 V (`4` and `6` occur, meaning unclear). Bit 3: night |
| 1 | Low nibble fridge level, high nibble freezer level, each raw value 0–4 = level 1–5 |
| 2 | Bit 0 door heater, bit 6 D+ signal (N4000, section 6, no. 7) |
| 3 | Error code (section 4) |
| 4 | Mains voltage in V (N4000, e.g. `E4` = 228 V) |
| 5 | On-board voltage in 0.1 V (e.g. `81` = 12.9 V) |
| 6–7 | always `00` in the sources, not interpreted |

### Control frame `0x0B` (master → refrigerator, no response)

| Byte | Content |
|---|---|
| 0 | as in the status: bits 0–2 operating mode, bit 3 night. For "off" the adapter writes `0` on the T2000 and `2` on the N4000 (section 6, no. 4) |
| 1 | as in the status: high nibble freezer, low nibble fridge, each level − 1 |
| 2 | door heater `00` off, `01` on |
| 3–7 | `FF` ("do not change", section 6, no. 5) |

Example (T2000, fridge level 5, everything else unchanged): `01 04 00 FF FF FF FF FF`. There is **no SYNC pulse** and no registration (unlike the Dometic and the Alde heater).

## 2. Differences between the models

| | T2000 (compressor) | N4000 (absorption) |
|---|---|---|
| Select operating mode | no: only off and auto (on) | auto, gas, 12 V, 230 V (each with night) |
| Night | yes | yes |
| Levels | fridge and freezer | fridge and freezer |
| On-board voltage (byte 5) | yes | yes |
| Mains voltage (byte 4) | raw frame only (`diagnostics.frame`) | yes |
| D+ (byte 2, bit 6) | not decoded | yes |
| Door heater (byte 2, bit 0) | not decoded, the control frame sends `00` | yes, writable |
| Value for "off" in the control frame | `0x00` | `0x02` |
| RS485 address (`CM`) | 4 | 5 |

Frames, texts and error codes are otherwise the same. Both devices use the frame IDs `0x00`, `0x0B` and `0x0C` and therefore exclude each other. The same applies to the Dometic refrigerator
(`dom_rc10`), which uses the same IDs. They are compatible with the Alde heater as long as the line is the same (section 5).

## 3. Sequence in the adapter

- **Waking:** While the device is offline (also before the first read), every status read is preceded by a header without data (ID `0x00`), followed by a 200 ms pause. Both sources send it before the first read.
- **Reading:** every 5 s a slot "read `0x0C`" (the interval of both sources). Three failures in a row = offline, the first valid frame = online again.
- **Checksum:** The start is `enhanced`. If the refrigerator answers with a wrong checksum and no answer has been valid yet, the adapter switches to classic after 500 ms and (if that does not fit either)
  back, once per variant. The first valid answer fixes the checksum for reading and writing. The line profile of the device stays `enhanced`.
- **Writing:** Commands (MQTT, RS485) are queued and merged, then a fresh status read follows, then the control frame with the **whole** desired state (all unchanged values come from the status that was
  read). After 1 s (without holding the bus) it reads back; if the status differs from the target, the same frame is repeated (at most three times). A value that is already set writes nothing.
- **Off and night:** "Off" clears night. Switching night on while the refrigerator is off is rejected (`fridge is off`), unless it is switched on in the same step or an operating mode is selected.
  Selecting an operating mode switches on. If "off" and an operating mode meet, the later request wins.
- **No heartbeat:** The adapter only sends on command. The sources only poll the status every 5 s.
- **Offline:** Commands are rejected immediately, nothing is held in reserve.
- **Line:** 19200 baud 8N1, break 13.5 bit (the adapter default, section 6, no. 1).

## 4. Error codes

Byte 3 of the status. Source: the community write-up (section 8). Codes 0–13 apply to all models according to the table, 14–27 are listed there under "Comp." (presumably the compressor models). The adapter
has one table for both devices; codes not listed appear as `unknown`, the code itself stays visible as a number.

| Code | Text | Code | Text |
|---|---|---|---|
| 0 | none | 14 | Cabinet fan defective |
| 1 | Gas on when not expected | 15 | Condenser fan defective |
| 2 | Incorrect feedback BCM | 17 | Freezer fan defective |
| 3 | Gas lockout | 19 | 2-way valve defective |
| 4 | DC heater failure | 20 | Cabinet thermistor defective |
| 5 | DC on when not expected | 21 | Freezer thermistor defective |
| 6 | DC voltage out of range | 22 | Ambient thermistor defective |
| 7 | No D+ signal | 23 | CI error |
| 8 | AC heater failure | 25 | Voltage out of range |
| 9 | AC on when not expected | 26 | Defrost heater defective |
| 10 | AC voltage out of range | 27 | Compressor thermal overload |
| 11 | Auto mode, no power available | | |
| 12 | No communication | | |
| 13 | No thermistor | | |

The abbreviation "BCM" is taken from the source and not expanded. While the refrigerator does not answer, the error text shows `No response from fridge` instead.

## 5. Device values (fixed in the source)

Profile, frame IDs, poll interval, pauses and tries are `constexpr` in `main/thetford_fridge.h`, byte layout and texts in `main/thetford_proto.cpp`. Only `dev.<id>` changes at run time
(`cfg set dev.thet_t2000 on`, `cfg save`, restart; role master).

The line profile (19200 8N1, enhanced, break 13.5 bit) is the same as for the other CI devices. That is why the Thetford is compatible with the Alde heater on one line. The checksum of the
requests is decided by the device itself (section 3) and does not change the profile. If the refrigerator needs a longer break (no. 1 below), that is a different profile and the compatibility with the
Alde heater no longer applies.

## 6. Assumptions and open points

None of this has been verified on a device. The "Check" column says how to tell. Please report results with **model, connection and a capture**.

| No. | Assumption | Check |
|---|---|---|
| 1 | **A break of 13.5 bit is enough.** The ESPHome component sends its break as `0x00` at 9600 baud (about 18 bit at 19200 baud). | If the refrigerator does not answer, lengthen the break and measure. |
| 2 | **Checksum:** The Python script sends the control frame with the LIN 2 checksum (enhanced); the ESPHome component detects the checksum of the answers by itself. The adapter starts with enhanced and switches if needed (section 3). | If the refrigerator comes online (entity "Online"), one of the two variants fits; which one does not matter for operation. If it stays offline: report a capture. |
| 3 | **The wake header (ID `0x00`) is needed** or does no harm. Both sources send it. | Does the refrigerator answer without it? Then it can go. |
| 4 | **Value for "off":** T2000 `0x00`, N4000 `0x02`. The sources contradict each other (section 7). | Switch off: the refrigerator turns off and the value read in byte 0 matches. Otherwise try the other value. |
| 5 | **Filler bytes `FF` in the control frame** (community table). The ESPHome component sends `00`, the Python script echoes the bytes it read. | Capture the control frame with an observer on the **original control panel** (section 9) and compare bytes 2–7. |
| 6 | **Levels are 0-based** (raw 0 = level 1). The ESPHome component is unsure here. | Compare the level on the display with the status. |
| 7 | **Byte 2:** bit 0 = door heater (community), bit 6 = D+ (Python script). Both sources together give this; neither one knows both bits on its own. | Switch the door heater on the panel and watch byte 2; D+ on and off. |
| 8 | **Error code 23 "CI error"** in the T2000 example frame (`01 02 00 17 …`) is there because no CI master served the refrigerator. | With the adapter running as master the code should disappear. |
| 9 | **T2000 byte 4** is the mains voltage like on the N4000 (0 = no mains). The sources do not interpret it on the T2000. | With 230 V on the refrigerator read the raw frame (`diagnostics.frame`). |
| 10 | **The N4000 has its own freezer setting** in the high nibble of byte 1. The Python script treats byte 1 on the N4000 as one level; the community table lists both nibbles. | Change the freezer on the display and watch byte 1. If the high nibble always stays 0, remove the freezer entity. |
| 11 | **Whether bytes 4 and 5 depend on the operating mode** (mains at 230 V, on-board voltage at 12 V) or both are always valid. | Compare the raw frame in the modes auto, 12 V, 230 V and gas. |
| 12 | **Reading back after 1 s** is enough for the refrigerator to report the new state. | If it reports later, `not applied` stays: increase the wait. |
| 13 | **Without a heartbeat** the refrigerator reports nothing wrong (e.g. `No communication` or `CI error` if the cycle is too slow). | Watch the error code in operation, especially 12 and 23. If it appears, add a cyclic frame. |
| 14 | **Night is not written while "off"**; the sources only know night with the device running. | – |
| 15 | **Codes 4 and 6 in byte 0** (a "fault" according to the Python script) stay unchanged on writing and count as "not on". | Report occurrences. |

## 7. Contradictions between the sources

| Topic | Finding | Decision in the adapter |
|---|---|---|
| "Off" in byte 0 | community `0x00`; Python script N4000 `0x02`, T2090 `0x00` (also read as `0x08`) | write per model as in section 1; reading treats `0x00` and `0x02` as off, `0x08` counts as off without night |
| Bit 3 in byte 0 | Python script "auto", community and ESPHome "night" | night (the community table lists `9` auto night, `B` gas night, etc.) |
| Byte 2 | see section 6, no. 7 | both bits, marked as derived |
| Filler bytes | see no. 5 | `FF` |
| Error codes | the Python script has 11 codes, partly guessed (code 9 "control fault"); the community table is complete | community table |
| T2000 example frame | byte 3 = `0x17` = 23 "CI error" | see no. 8 |

## 8. Sources

- `horchi/linux-homectld` (directory `thetford`) and the fork `skrebber/thetford` (Python script, GPL-2.0; N4000 and T2000, MQTT; the newer version can write): frames, operating modes, voltages.
- `bbruehmann/esphome-thetford-ci` (ESPHome component for the T2000, GPL-2.0, not tested on a device according to its author, writing disabled there by default): frames, waking, checksum detection.
- `CI-Thetford.md`: write-up from the community with no known author and no licence statement. Only **facts** are taken (byte meanings, error codes), no wording.

The adapter contains **no code** from these projects. The frames and values are protocol knowledge, implemented anew.

## 9. Testing with a refrigerator

1. **Capture on the original (best way to settle no. 5):** Attach the adapter as a slave observer to the CI bus with the original control panel (`cfg set slave.observer on`, line 19200 8N1,
   [USB_DEBUGGER.en.md](USB_DEBUGGER.en.md)). The log shows every frame, including the control frame `0B` of the panel.
2. **As master:** **Disconnect** the original panel, `cfg set dev.thet_t2000 on` (or `dev.thet_n4000`), `cfg save`, role master, restart. With `lin trace on` the log shows the transactions of the device,
   `diagnostics.frame` in the MQTT state shows the raw frame read last.
3. For each row of the table in section 6 report the result with model, connection and the raw frame.
