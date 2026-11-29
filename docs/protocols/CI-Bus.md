# CI-Bus

*CI-Bus Lin Decoder*

|  | CI-Bus to Truma | ID | PID | Data | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 | Checksum |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
|  |  | 37 | 37 | 00 00 02 84 03 00 00 00 | 0- Boiler | 1 - Boiler | 2 - Mix | 3 - ? | 4 - Mode | 5 -? | 6 - ? | 7 - ? | enhanced |
|  |  |  |  |  | 00 - off | 00 - off | 01 Gas | 84 | 03 - 6 Amp 230V / gas only | 00 | 00 | 00 |  |
|  |  |  |  |  | 3A - Water 40 C | 0C - 40 C | 03 mix |  | 07 - 10 Amp 230 V |  |  |  |  |
|  |  |  |  |  | 02 - Water 60C | 0D - 60 C | 02 Electric 230V |  |  |  |  |  |  |
|  | Answer from Truma | ID | PID | Data | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 | Checksum |
|  |  | 38 | 78 | 00 00 02 84 03 32 FF FF | 0 - Selected Temp | 1 - Off/on | 2 - Energy | 3 - ? | 4 - ? | 5 -Status | 6 - ? | 7 - ? | enhanced |
|  |  |  |  |  | 00 - off | 00 - off | 01 Gas | 84 | 03 - 6 Amp 230V / gas only | 32 - off | FF | FF |  |
|  |  |  |  |  | 3A - Water 40 C | 0C - 40 C | 03 mix |  | 07 - 10 Amp 230 V | 37 - Staus running |  |  |  |
|  |  |  |  |  | 02 - Water 60 C | 0D - 60 C | 02 Electric 230V |  |  | 35 ? |  |  |  |
|  |  |  |  |  |  |  |  |  |  | B7 Fehler |  |  |  |
|  | CI-Bus to Truma | ID | PID | Data | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 | Checksum |
|  |  | 39 | 39 | 00 00 00 02 00 00 00 00 | 0 - Selected Temp | 1 - Off/on | 2 - ? | 3 - Energy | 4 - ? | 5 -? | 6 - ? | 7 - ? | enhanced |
|  |  |  |  |  | 00 - off | 00 = off | FF | 01 = Gas | 00 | 00 | 00 | 00 |  |
|  |  |  |  |  | DC - 5 | 0B = heating |  | 02 = Elecric 6/10 Amp |  |  |  |  |  |
|  |  |  |  |  | E6 - 6 |  |  | 03 = Mix 6/10 Amp |  |  |  |  |  |
|  |  |  |  |  | F0 - 7 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | FA - 8 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 04 - 9 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 0E - 10 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 18 - 11 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 22 - 12 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 2C - 13 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 36 - 14 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 40 - 15 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 4A - 16 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 54 - 17 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 5E - 18 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 68 - 19 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 72 - 20 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 7C - 21 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 86 - 22 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 90 - 23 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 9A - 24 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | A4 - 25 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | AE - 26 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | B8 - 27 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | C2 - 28 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | CC - 29 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | D6 - 30 |  |  |  |  |  |  |  |  |
|  | Answer from Truma | ID | PID | Data | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 | Checksum |
|  |  | 3A | BA | 00 00 FF FF 01 FF FF FF | 0 - Selected Temp | 1 - Off/on | 2 -? | 3 - ? | 4 - Energiemix | 5 - ? | 6 - ? | 7 - ? | enhanced |
|  |  |  |  |  | 00 - off | 00 = off | FF | FF | 01 = Gas | FF | FF | FF |  |
|  |  |  |  |  | DC - 5 | 0B = heating |  |  | 02 = Elecric 6/10 Amp |  |  |  |  |
|  |  |  |  |  | E6 - 6 |  |  |  | 03 = Mix 6/10 Amp |  |  |  |  |
|  |  |  |  |  | F0 - 7 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | FA - 8 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 04 - 9 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 0E - 10 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 18 - 11 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 22 - 12 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 2C - 13 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 36 - 14 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 40 - 15 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 4A - 16 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 54 - 17 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 5E - 18 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 68 - 19 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 72 - 20 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 7C - 21 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 86 - 22 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 90 - 23 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 9A - 24 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | A4 - 25 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | AE - 26 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | B8 - 27 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | C2 - 28 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | CC - 29 |  |  |  |  |  |  |  |  |
|  |  |  |  |  | D6 - 30 |  |  |  |  |  |  |  |  |
|  |  | Alde 3020 HE CI-Bus |  |  |  |  |  |  |  |  |  |  |  |
|  |  | ID | PID | Data | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 | Checksum |
|  |  | 1B | 1B | 7D FC FC 24 3C 81 00 00 | 7D Counter | FC Allways | FC Allways | 24 Sel Temp | 3C- Energiemix | 81 - Mode | 00 Allways | 00 Allways | enhanced |
|  |  |  |  |  | 7E |  |  | 00/40 5 °C | 3C - Gas | 00 - off |  |  |  |
|  |  |  |  |  | 7F |  |  | 02/42 6 °C | 7C - 1KW EL | 09 - Water 50 °C |  |  |  |
|  |  |  |  |  | 80 |  |  | 04/44 7 °C | BC - 2KW EL | 11 - Water 65 °C |  |  |  |
|  |  |  |  |  | Counter Unknow |  |  | 06/46 8 °C | FC - 3KW EL | 01 - Heating only |  |  |  |
|  |  |  |  |  |  |  |  | 08/48 9 °C |  | 81 - Heating only run |  |  |  |
|  |  |  |  |  |  |  |  | 0A/4A 10 °C |  | Run + 80 Hex |  |  |  |
|  |  |  |  |  |  |  |  | 0C/4C 11 °C |  |  |  |  |  |
|  |  |  |  |  |  |  |  | 0E/4E 12 °C |  |  |  |  |  |
|  |  |  |  |  |  |  |  | 10/50 13 °C |  |  |  |  |  |
|  |  |  |  | alle optionen | 94 |  |  | 12/52 14 °C |  |  |  |  |  |
|  |  |  |  |  | 93 |  |  | 14/54 15 °C |  |  |  |  |  |
|  |  |  |  |  |  |  |  | 16/56 16 °C |  |  |  |  |  |
|  |  |  |  |  |  |  |  | 18/58 17 °C |  |  |  |  |  |
|  |  |  |  |  |  |  |  | 1A/5A 18 °C |  |  |  |  |  |
|  |  |  |  |  |  |  |  | 1C/5C 19 °C |  |  |  |  |  |
|  |  |  |  |  |  |  |  | 1E/5E 20 °C |  |  |  |  |  |
|  |  |  |  |  |  |  |  | 20/60 21 °C |  |  |  |  |  |
|  |  |  |  |  |  |  |  | 22/62 22 °C |  |  |  |  |  |
|  |  |  |  |  |  |  |  | 24/64 23 °C |  |  |  |  |  |
|  |  |  |  |  |  |  |  | 26/66 24 °C |  |  |  |  |  |
|  |  |  |  |  |  |  |  | 28/68 25 °C |  |  |  |  |  |
|  |  |  |  |  |  |  |  | 2A/6A 26 °C |  |  |  |  |  |
|  |  |  |  |  |  |  |  | 2C/6C 27 °C |  |  |  |  |  |
|  |  |  |  |  |  |  |  | 2E/6E 28 °C | GAS or EL = Temp |  |  |  |  |
|  |  |  |  |  |  |  |  | 30/70 30 °C | Mix = Temp + 40 Hex |  |  |  |  |
|  |  | Truma Aventa Comfort via CP Plus CI-Bus |  |  |  |  |  |  |  |  |  |  |  |
|  |  | ID | PID | Data | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 | Checksum |
|  |  | 17 | 97 | A2 0B 86 0B 71 00 00 FF | 0 - Room Temp | 1 - Allways 0A/0B | 2 - Sel. Temp | 3 - Allways 0A/0B | 4 - Vent Level | 5 - Mode | 6 - Light | 7 - Allways FF |  |
|  |  |  |  |  |  | 0B | 4A - 16 °C | 0B | 71 - low | C0 - Off | 00 - off |  |  |
|  |  |  |  |  |  | 0B | 54 - 17 °C | 0B | 72 - Mid | C5 - Vent | 14 - 1 |  |  |
|  |  |  |  |  |  | 0B | 5E - 18 °C | 0B | 73 - high | C6 - Cool | 28 - 2 |  |  |
|  |  |  |  |  |  | 0B | 68 - 19 °C | 0B | 74 - Night | C7 - Heat | 3C - 3 |  |  |
|  |  |  |  |  |  | 0B | 72 - 20 °C | 0B |  |  | 50 - 4 |  |  |
|  |  |  |  |  |  | 0B | 7C - 21 °C | 0B |  |  | 64 - 5 |  |  |
|  |  |  |  |  |  | 0B | 86 - 22 °C | 0B |  |  |  |  |  |
|  |  |  |  |  |  | 0B | 90 - 23 °C | 0B |  |  |  |  |  |
|  |  |  |  |  |  | 0B | 9A - 24 °C | 0B |  |  |  |  |  |
|  |  |  |  |  |  | 0B | A4 - 25 °C | 0B |  |  |  |  |  |
|  |  |  |  |  |  | 0B | AE - 26 °C | 0B |  |  |  |  |  |
|  |  |  |  |  |  | 0B | B8 - 27 °C | 0B |  |  |  |  |  |
|  |  |  |  |  |  | 0B | C2 - 28 °C | 0B |  |  |  |  |  |
|  |  |  |  |  |  | 0B | CC - 29 °C | 0B |  |  |  |  |  |
|  |  |  |  |  |  | 0B | D6 - 30 °C | 0B |  |  |  |  |  |
|  |  |  |  |  |  | 0B | E0 - 31 °C | 0B |  |  |  |  |  |
|  |  |  |  |  | current Temp, the TempCode Tab |  | Set Temp, the TempCode Tab |  |  |  |  |  |  |
|  |  | Dometc Freshjet |  |  |  |  |  |  |  |  |  |  |  |
|  |  | ID | PID | Data | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 | Checksum |
|  |  | 08 |  | 87 90 00 00 00 00 00 01 | 87 Mode | 90 - Temp/Mode | 00 | 00 | 00 | 00 | 00 | 01 - Checksum? |  |
|  |  |  |  |  | 07 - off | 0x - 16 °C |  |  |  |  |  | 01 |  |
|  |  |  |  |  | 87 - on | 1x - 17 °C |  |  |  |  |  | 04 |  |
|  |  |  |  |  |  | 2x - 18 °C |  |  |  |  |  | 05 |  |
|  |  |  |  |  |  | 3x - 19 °C |  |  |  |  |  |  |  |
|  |  |  |  |  |  | 4x - 20 °C |  |  |  |  |  |  |  |
|  |  |  |  |  |  | 5x - 21 °C |  |  |  |  |  |  |  |
|  |  |  |  |  |  | 6x - 22 °C |  |  |  |  |  |  |  |
|  |  |  |  |  |  | 7x - 23 °C |  |  |  |  |  |  |  |
|  |  |  |  |  |  | 8x - 24 °C | x1 - Cool Fan 1 | x3 - Recirc 1 |  |  |  |  |  |
|  |  |  |  |  |  | 9x - 25 °C | x5 - Cool Fan 2 | x7 - Recirc 2 |  |  |  |  |  |
|  |  |  |  |  |  | Ax - 26 °C | x9 - Cool Fan 3 | xB - Recirc 3 |  |  |  |  |  |
|  |  |  |  |  |  | Bx - 27 °C | xD - Cool Max | x8 - Dry |  |  |  |  |  |
|  |  |  |  |  |  | Cx - 28 °C | x6 - Heat Fan 1 | x0 - Auto |  |  |  |  |  |
|  |  |  |  |  |  | Dx - 29 °C | x? - Heat Fan 2 |  |  |  |  |  |  |
|  |  |  |  |  |  | Ex - 30 °C | xA - Heat Fan 3 |  |  |  |  |  |  |
|  |  |  |  |  |  | Fx - 31 °C | xE - Heat max |  |  |  |  |  |  |
|  |  | ID | PID | Data | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 | Checksum |
|  |  | 17 | 97 | 87 90 00 00 00 00 88 80 | 87 Mode | 90 - Temp/Mode | 00 | 00 | 00 | 00 | 88 - Checksum ? | 80 |  |
|  |  |  |  |  | 07 - off | 0x - 16 °C |  |  |  |  | 7C |  |  |
|  |  |  |  |  | 87 - on | 1x - 17 °C |  |  |  |  | 7D |  |  |
|  |  |  |  |  |  | 2x - 18 °C |  |  |  |  | 80 |  |  |
|  |  |  |  |  |  | 3x - 19 °C |  |  |  |  | 81 |  |  |
|  |  |  |  |  |  | 4x - 20 °C |  |  |  |  | 85 |  |  |
|  |  |  |  |  |  | 5x - 21 °C |  |  |  |  | 88 |  |  |
|  |  |  |  |  |  | 6x - 22 °C |  |  |  |  | 89 |  |  |
|  |  |  |  |  |  | 7x - 23 °C |  |  |  |  | 8D |  |  |
|  |  |  |  |  |  | 8x - 24 °C | x1 - Cool Fan 1 | x3 - Recirc 1 |  |  |  |  |  |
|  |  |  |  |  |  | 9x - 25 °C | x5 - Cool Fan 2 | x7 - Recirc 2 |  |  |  |  |  |
|  |  |  |  |  |  | Ax - 26 °C | x9 - Cool Fan 3 | xB - Recirc 3 |  |  |  |  |  |
|  |  |  |  |  |  | Bx - 27 °C | xD - Cool Max | x8 - Dry |  |  |  |  |  |
|  |  |  |  |  |  | Cx - 28 °C | x6 - Heat Fan 1 | x0 - Auto |  |  |  |  |  |
|  |  |  |  |  |  | Dx - 29 °C | x? - Heat Fan 2 |  |  |  |  |  |  |
|  |  |  |  |  |  | Ex - 30 °C | xA - Heat Fan 3 |  |  |  |  |  |  |
|  |  |  |  |  |  | Fx - 31 °C | xE - Heat max |  |  |  |  |  |  |
|  |  | Dometic Fridge |  |  |  |  |  |  |  |  |  |  |  |
|  |  | ID | PID | Data | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 | Checksum |
|  |  | 0C | 4C | 09 04 00 00 16 15 00 00 | 09 - Mode | 90 - Temp | 00 | 00 - Warning/Error | 06 - State | 15 | 00 | 00 |  |
|  |  |  |  |  | 08 - Off | 00 - Off |  | 0x04 - 230V missing |  |  |  |  |  |
|  |  |  |  |  | 09 - Auto | 01 - 1 |  | 0x06 - 12V missing |  |  |  |  |  |
|  |  |  |  |  | 0B - Gas | 02 - 2 |  | 0x0A - close door |  |  |  |  |  |
|  |  |  |  |  | 15 - 12V | 03 - 3 |  |  |  |  |  |  |  |
|  |  |  |  |  | 1F - 230V | 04 - 4 |  |  |  |  |  |  |  |
|  |  |  |  |  |  | 05 - 5 |  |  |  |  |  |  |  |
|  |  |  |  |  | Bit 0 - On/Off |  |  |  | Bit 0&1 - Heater strength |  |  |  |  |
|  |  |  |  |  | Bit 1&2 - Config - 00 - Auto, 01 - Manual Gas, 10 - Manual 12V, 11 - Manual 230V |  |  |  | Bit 2 - Heater aktiv |  |  |  |  |
|  |  |  |  |  | Bit 3&4 - Current - 01 - Gas, 10 - 12V, 11 - 230V |  |  |  | Bit 3 - Control panel touched / activ |  |  |  |  |
|  |  |  |  |  | Bit 5-7 ??? |  |  |  | Bit 4 - Door open |  |  |  |  |
|  |  |  |  |  |  |  |  |  | Bit 5-7 ??? |  |  |  |  |