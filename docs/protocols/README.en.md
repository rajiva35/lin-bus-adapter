<div align="center">

# Protocol Documentation – LIN Bus (CI Bus) Decoder

![Version](https://img.shields.io/badge/version-2024-blue)
![Format](https://img.shields.io/badge/format-Markdown-green)
![Source](https://img.shields.io/badge/source-Excel%20%28Truma%20and%20CI%20LIN%20Decoder%29-orange)

[🇩🇪 Deutsch](README.md) | [🇬🇧 English](README.en.md)

*These files were automatically exported from the Excel file `Truma and CI LIN Decoder.xlsx`.  
Source: [Google Sheets](https://docs.google.com/spreadsheets/d/16nw7vJGL2m406Nb3y3_9kxW-dGib02PLaZ2sJC5xSz4/edit?usp=sharing)*

</div>

---

## Table of Contents

### 1. Device IDs and Device Info

| File | Description |
|------|-------------|
| [`CI-Device-ID.md`](CI-Device-ID.md) | **Device IDs for all manufacturers** – Votronic, Büttner, Thetford, Dometic, Alde, Truma with Initial NAD, Supplier ID, Function ID, Variant ID |
| [`CI-Device-Info-read.md`](CI-Device-Info-read.md) | **LIN Diagnostic Read-by-Identifier** – Master Request (0x3C) and Slave Answer (0x3D) for Product Info, Serial, Firmware, Current Error |

### 2. Manufacturer-Specific Frame Definitions (Slave/Device Side)

| File | Manufacturer | Devices | Frames |
|------|--------------|---------|--------|
| [`CI-Thetford.md`](CI-Thetford.md) | Thetford | N4000, T2000, TCU | Control/Info Frames (ID, Byte 0–7) |
| [`CI-Dometic.md`](CI-Dometic.md) | Dometic | Absorber, Roof Vent, Freshjet, Freshjet Inverter, Solar Charger | 77 data rows |
| [`CI-Votronic.md`](CI-Votronic.md) | Votronic | Inverter, Solar, Booster | Control Frame (0x1C), Info Frame (0x1D, 0x20, 0x19) |
| [`CI-Buettner.md`](CI-Buettner.md) | Büttner | Inverter | Control Frame (0x1C), Info Frame |
| [`CI-Alde.md`](CI-Alde.md) | Alde | Water Heater | Control Frame (0x1A), Info Frame |
| [`CI-Truma.md`](CI-Truma.md) | Truma | Combi (6, 4, 6E, 4E, 2, 2E, Diesel), Clima | IDs 0x37–0x3A, 0x08, 0x17 |

### 3. Truma LIN Protocol Decoding (Master Side: CP Plus ↔ Combi)

| File | Protocol Version | Description |
|------|------------------|-------------|
| [`Frame-decoding-3.0.md`](Frame-decoding-3.0.md) | **v3.0** | CP Plus → Combi 4/6E Frames (IDs 0x03–0x07, 0x20–0x22, 0x3C/3D) with D0–D7 decoding, TempCode reference, enhanced checksum |
| [`Frame-decoding-4.1.md`](Frame-decoding-4.1.md) | **v4.1** | Truma LIN Decoder – CP Plus > Combi 6E (ID 0x20, PID 0x20) Command on/off/mode, D0–D7 bit decoding |

### 4. Error Codes & Temperature Codes

| File | Description |
|------|-------------|
| [`Error-code-decoding.md`](Error-code-decoding.md) | **Truma error codes** – E 407, 507, 512, 513, 515, 516, 517 (reset needed/optional), W 17, 21, 255, 401, 621 H – with frame examples for Normal/Error states |
| [`TempCode.md`](TempCode.md) | **Temperature conversion** – 1135 entries: Kelvin (DEC/10) → Celsius (DEC/10 - 273.15), ID-16 (Combi-4), ID-21 (Combi-6E), RN (Right Nibble) from D3/D2 and D5/D4 |

### 5. iNet-Box & Logging

| File | Description |
|------|-------------|
| [`Inetbox-Decoding.md`](Inetbox-Decoding.md) | **Truma iNet-Box decoding** – frame examples, checksum calculation (enhanced), various IDs/PIDs |
| [`Logging.md`](Logging.md) | **LIN bus logging** – CP Plus ↔ Combi 6E (9600 Bd), timestamps, frame IDs 0x20–0x22, 0x3C/3D, standby/heating comments |
| [`Logging-Inet-Box.md`](Logging-Inet-Box.md) | **iNet-Box logging** – with PID, baud, direction, detailed comment blocks |

### 6. Alde-Specific

| File | Description |
|------|-------------|
| [`Alde-Logging.md`](Alde-Logging.md) | **Alde LIN logging** – timestamp, ID, PID, frame data, baud, direction (e. g. ID 0x03, PID 0x03) |
| [`Alde-decoding.md`](Alde-decoding.md) | **Alde frame decoding** – direction, ID, PID, data, D0–D7, checksum model |

### 7. CI Bus (LIN Master at 19200 Bd)

| File | Description |
|------|-------------|
| [`CI-Bus.md`](CI-Bus.md) | **CI Bus LIN decoder** – CI bus as LIN master (19200 Bd), Truma Combi 4/6/4E/6E, CI Bus → Truma (ID 0x37, PID 0x37), byte 0–7 decoding (boiler, mix, mode, power limit), enhanced checksum |
| [`CI-Bus-Logging.md`](CI-Bus-Logging.md) | **CI Bus logging** – 19200 Bd, various frames with comments |

### 8. Others

| File | Description |
|------|-------------|
| [`Nordeltronica.md`](Nordeltronica.md) | **Nordeltronica** – 153 data rows, 26 columns, various frame definitions |

---

## Usage

All files are **GitHub-compatible Markdown** with tables (pipes `|`), rendered directly on GitHub, in VS Code, Obsidian, GitBook, etc.

### Example: Temperature from TempCode.md

```markdown
| D3(D5) | D2(D4) | DEZ | DEZ/10 | -273,0°C | temp =(DEC/10) - 273 | ID | ... |
| 0A     | 9A     | 2714| 271,4°K| -1,6°C   |                       | 16 | ... |
```

### Example: Frame from Frame-decoding-3.0.md

```markdown
| Direction | ID | PID | Data | D0 | D1 | D2 | D3 |
| CP Plus > Combi 4/6E | 03 | 03 | 90 0B FF FF FF FF FF FF | 90 = 23 Grad | | 0A - Heating Off | |
```

---

## References

- **Main project:** [lin-bus-adapter](https://github.com/rajiva35/lin-bus-adapter)
- **Source Excel:** `docs/protocols/Truma and CI LIN Decoder.xlsx`
- **Google Sheets source:** [Link](https://docs.google.com/spreadsheets/d/16nw7vJGL2m406Nb3y3_9kxW-dGib02PLaZ2sJC5xSz4/edit?usp=sharing)

---

## License

GPL-3.0 – as the main project. See [LICENSE](../../LICENSE).

*Exported on 2024-11-29 using Python/openpyxl*