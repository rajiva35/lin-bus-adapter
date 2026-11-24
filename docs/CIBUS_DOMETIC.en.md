# Dometic RC 10.4 on the CI Bus – Background for Reverse Engineering

[🇩🇪 Deutsch](CIBUS_DOMETIC.md) | [🇬🇧 English](CIBUS_DOMETIC.en.md)

**Status: secondary sources; the status frame 0x0C is confirmed on the device, the control frame 0x0B is not.** Dometic does not publish the CI bus specification. Everything below comes from a community project (research as of
11 Nov 2026) and applies there to an **RCL 10.4EP**, not to the RC 10.4. According to the project the 10 series (RC/RCL/RCS/RCD 10) shares the interface; whether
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
| D3 | 2 / 3 | Fan 1 / 2 present |
| D6 | 0–6 | Error code (0 = none) |
| D7 | 0–1 | Side |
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
on deviation. Between changes the master sends the frame continuously (heartbeat, approx. 1 s) with the values read from the status so that changes made on the device
are not overwritten. Example level 4, Performance, on, DC12: `22 04 80 00 00 00 00 88` (SYNC), then `… 80`.

**Error codes (source):** 1 W01 defrost NTC1 · 2 W02 air NTC2 · 3 E03 display↔power module · 4 W04 no CI master · 10 W10 door open > 2 min · 11 W11 battery voltage ·
14 W14 evaporator fan · 17/18 defrost heater · 19 W19 battery empty · 26 W26 ambient sensor · 32 E32 condenser fan · 33 E33 compressor does not start · 34 E34
compressor overload · 35 E35 control overtemperature.

## Measurements on the device (23 Nov 2026, read only)

Always the command `lin rx 0x0c 8` (19200 8N1, default checksum `enhanced`, echo check on, default break). Every frame took 9.0 to 9.1 ms.

| State of the refrigerator | D0 … D7 | Checksum |
|---|---|---|
| level 2 | `22 02 02 05 00 00 80 90` | `0x77` |
| level 1 | `22 01 02 05 00 00 80 90` | `0x78` |
| level 1, door open | `22 01 22 05 00 00 80 90` | `0x58` |
| switched off | `22 01 02 05 00 00 80 10` | `0xF8` |
| switched on again | `22 01 02 05 00 00 80 90` | `0x78` |

All five checksums match **enhanced with the parity PID 0x4C** (recalculated). Result:

* **Confirmed:** 19200 8N1; checksum `enhanced` with PID `0x4C`; D1 = cooling level (level 2 → `02`, level 1 → `01`); D7 bit 7 = switched on (on `0x90`, off `0x10`); D6 = `0x80` (error code 0, bit 7 set) as in the source;
  D0 = `0x22` in all samples (according to the table of the source: supply DC12, mode Performance, bit 5 set, compressor bit 6 not set).
* **New, not in the source:** D2 bit 5 (`0x20`) was set with the door open. This is **one** observation; the meaning "door open" is not confirmed yet (open and close several times and check whether the bit follows).
* **Deviations from the source's example** (RCL 10.4EP): D3 = `0x05` (bits 0 and 2, the source shows `0x01`), D7 bit 4 (`0x10`) set in all frames, also with the device switched off. Meaning unknown.
* **Not tested:** control frame 0x0B, SYNC sequence, heartbeat (W04), compressor and fan bits (state during the measurements not documented).

With the echo check switched off the first result was `[55 4C 22 01 02 05 00 00]` with `CHECKSUM`: that was a bug of the adapter (the echo stayed in the buffer, the last two bytes were missing), fixed, see [LIN_MASTER.en.md](LIN_MASTER.en.md).
Now and then `ECHO_ERROR` occurred without any bytes read back, cause open (diagnosis see there).

## Consequences for this adapter

1. The master UART must be **19200 8N1** (previously fixed 9600 8N2): now via Kconfig `LIN_MASTER_BAUD`/`LIN_MASTER_STOP_BITS`.
2. Default checksum `enhanced` with parity PID (changed; `enhanced-np` remains selectable).
3. The break mechanism ("lower the baud rate") matches the source; at 19200 baud 13.5 bits calculate to approx. 703 µs low (break baud rate 12800). The source sends with
   approx. 18 bits (937 µs); if the refrigerator does not accept the shorter break, try `lin brk bits 18`. **Confirmed on the device (23 Nov 2026):** the refrigerator answers the default break of 13.5 bits, `lin brk bits 18` is not needed.
4. The heartbeat (frame 0x0B cyclic, read status 0x0C) is still missing. The device `dom_rc10` is a **skeleton** in the registry ([MASTER_DEVICES.en.md](MASTER_DEVICES.en.md)): it fixes 19200 8N1 and the frame IDs 0x0B/0x0C but sends nothing yet; the logic comes through `MasterDevice::next()`/`on_done()` (procedure: [MASTER_HOWTO.en.md](MASTER_HOWTO.en.md)).
5. Write only after successfully reading the status (supply bits are taken from there).

## First test with the debugger (read only, done on 23 Nov 2026)

```
lin status
lin rx 0x0C 8        # read status; expectation: 8 bytes, ok
lin trace on
```

Only once the status arrives plausibly (checksum accepted, values match the display) try control commands (`lin tx 0x0B …`). A frame 0x0B without correct status values
can change operating mode and level. For comparison try `lin cs enhanced-np` and other baud rates; if the refrigerator deviates, document the deviation here.
