<div align="center">

# Protokoll-Dokumentation – LIN-Bus (CI-Bus) Decoder

![Version](https://img.shields.io/badge/version-2024-blue)
![Format](https://img.shields.io/badge/format-Markdown-green)
![Source](https://img.shields.io/badge/source-Excel%20%28Truma%20and%20CI%20LIN%20Decoder%29-orange)

[🇩🇪 Deutsch](README.md) | [🇬🇧 English](README.en.md)

*Diese Dateien wurden automatisch aus der Excel-Datei `Truma and CI LIN Decoder.xlsx` exportiert.  
Quelle: [Google Sheets](https://docs.google.com/spreadsheets/d/16nw7vJGL2m406Nb3y3_9kxW-dGib02PLaZ2sJC5xSz4/edit?usp=sharing)*

</div>

---

## Inhaltsverzeichnis

### 1. Geräte-IDs und Geräte-Info

| Datei | Beschreibung |
|-------|--------------|
| [`CI-Device-ID.md`](CI-Device-ID.md) | **Geräte-IDs aller Hersteller** – Votronic, Büttner, Thetford, Dometic, Alde, Truma mit Initial NAD, Supplier ID, Function ID, Variant ID |
| [`CI-Device-Info-read.md`](CI-Device-Info-read.md) | **LIN-Diagnose Read-by-Identifier** – Master Request (0x3C) und Slave Answer (0x3D) für Product Info, Serial, Firmware, Current Error |

### 2. Hersteller-spezifische Frame-Definitionen (Slave/Device-Seite)

| Datei | Hersteller | Geräte | Frames |
|-------|------------|--------|--------|
| [`CI-Thetford.md`](CI-Thetford.md) | Thetford | N4000, T2000, TCU | Control/Info Frames (ID, Byte 0–7) |
| [`CI-Dometic.md`](CI-Dometic.md) | Dometic | Absorber, Roof Vent, Freshjet, Freshjet Inverter, Solar Charger | 77 Datensätze |
| [`CI-Votronic.md`](CI-Votronic.md) | Votronic | Inverter, Solar, Booster | Control Frame (0x1C), Info Frame (0x1D, 0x20, 0x19) |
| [`CI-Buettner.md`](CI-Buettner.md) | Büttner | Inverter | Control Frame (0x1C), Info Frame |
| [`CI-Alde.md`](CI-Alde.md) | Alde | Water Heater | Control Frame (0x1A), Info Frame |
| [`CI-Truma.md`](CI-Truma.md) | Truma | Combi (6, 4, 6E, 4E, 2, 2E, Diesel), Clima | IDs 0x37–0x3A, 0x08, 0x17 |

### 3. Truma LIN-Protokoll Decoding (Master-Seite: CP Plus ↔ Combi)

| Datei | Protokoll-Version | Beschreibung |
|-------|-------------------|--------------|
| [`Frame-decoding-3.0.md`](Frame-decoding-3.0.md) | **v3.0** | CP Plus → Combi 4/6E Frames (IDs 0x03–0x07, 0x20–0x22, 0x3C/3D) mit D0–D7 Decoding, TempCode-Referenz, enhanced Checksum |
| [`Frame-decoding-4.1.md`](Frame-decoding-4.1.md) | **v4.1** | Truma Lin Decoder – CP Plus > Combi 6E (ID 0x20, PID 0x20) Command on/off/mode, D0–D7 Bit-Decoding |

### 4. Fehlercodes & Temperatur-Codes

| Datei | Beschreibung |
|-------|--------------|
| [`Error-code-decoding.md`](Error-code-decoding.md) | **Truma Fehlercodes** – E 407, 507, 512, 513, 515, 516, 517 (Reset nötig/optional), W 17, 21, 255, 401, 621 H – mit Frame-Beispielen für Normal/Error-Zustände |
| [`TempCode.md`](TempCode.md) | **Temperatur-Umrechnung** – 1135 Einträge: Kelvin (DEC/10) → Celsius (DEC/10 - 273.15), ID-16 (Combi-4), ID-21 (Combi-6E), RN (Right Nibble) aus D3/D2 bzw. D5/D4 |

### 5. iNet-Box & Logging

| Datei | Beschreibung |
|-------|--------------|
| [`Inetbox-Decoding.md`](Inetbox-Decoding.md) | **Truma iNet-Box Decoding** – Frame-Beispiele, Checksum-Berechnung (enhanced), diverse IDs/PIDs |
| [`Logging.md`](Logging.md) | **LIN-Bus Logging** – CP Plus ↔ Combi 6E (9600 Bd), Time Stamps, Frame IDs 0x20–0x22, 0x3C/3D, Kommentare zu Standby/Heating |
| [`Logging-Inet-Box.md`](Logging-Inet-Box.md) | **iNet-Box Logging** – mit PID, Baud, Direction, ausführliche Kommentar-Blöcke |

### 6. Alde-spezifisch

| Datei | Beschreibung |
|-------|--------------|
| [`Alde-Logging.md`](Alde-Logging.md) | **Alde LIN Logging** – Time Stamp, ID, PID, Frame Data, Baud, Direction (z. B. ID 0x03, PID 0x03) |
| [`Alde-decoding.md`](Alde-decoding.md) | **Alde Frame Decoding** – Direction, ID, PID, Data, D0–D7, Checksum Model |

### 7. CI-Bus (LIN Master 19200 Bd)

| Datei | Beschreibung |
|-------|--------------|
| [`CI-Bus.md`](CI-Bus.md) | **CI-Bus Lin Decoder** – CI Bus als LIN Master (19200 Bd), Truma Combi 4/6/4E/6E, CI-Bus → Truma (ID 0x37, PID 0x37), Byte 0–7 Decoding (Boiler, Mix, Mode, Power Limit), enhanced Checksum |
| [`CI-Bus-Logging.md`](CI-Bus-Logging.md) | **CI-Bus Logging** – 19200 Bd, diverse Frames mit Kommentaren |

### 8. Sonstige

| Datei | Beschreibung |
|-------|--------------|
| [`Nordeltronica.md`](Nordeltronica.md) | **Nordeltronica** – 153 Datensätze, 26 Spalten, diverse Frame-Definitionen |

---

## Nutzung

Alle Dateien sind **GitHub-kompatibles Markdown** mit Tabellen (Pipes `|`), die direkt auf GitHub, in VS Code, Obsidian, GitBook etc. gerendert werden.

### Beispiel: Temperatur aus TempCode.md

```markdown
| D3(D5) | D2(D4) | DEZ | DEZ/10 | -273,0°C | temp =(DEC/10) - 273 | ID | ... |
| 0A     | 9A     | 2714| 271,4°K| -1,6°C   |                       | 16 | ... |
```

### Beispiel: Frame aus Frame-decoding-3.0.md

```markdown
| Direction | ID | PID | Data | D0 | D1 | D2 | D3 |
| CP Plus > Combi 4/6E | 03 | 03 | 90 0B FF FF FF FF FF FF | 90 = 23 Grad | | 0A - Heating Off | |
```

---

## Verweise

- **Hauptprojekt:** [lin-bus-adapter](https://github.com/rajiva35/lin-bus-adapter)
- **Quell-Excel:** `docs/protocols/Truma and CI LIN Decoder.xlsx`
- **Google Sheets Quelle:** [Link](https://docs.google.com/spreadsheets/d/16nw7vJGL2m406Nb3y3_9kxW-dGib02PLaZ2sJC5xSz4/edit?usp=sharing)

---

## Lizenz

GPL-3.0 – wie das Hauptprojekt. Siehe [LICENSE](../../LICENSE).

*Exportiert am 2024-11-29 mit Python/openpyxl*