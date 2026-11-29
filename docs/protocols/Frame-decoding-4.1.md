# Frame decoding 4.1

*Truma Lin Decoder*

|  |  | ID | PID | Data |  |  |  |  |  |  |  |  |  |  |  |  |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
|  | CP Plus > Combi 6E | 20 - Command on/off/mode | 20 | AA AA AA FA 00 01 E0 0F | 0 - Selected Temp | 1 - Off/on | 2 - Boiler | 3 - Energiemix | 4 - Mode | 5 - Mode | 6 - ? | 7 - ? |  |  |  |  |
|  |  |  |  |  | AA - Off | XA - Heating Off | AA - Off | FA - Gas + Mix | 00 - Gas | X1 - Gas | E0 | 0F |  |  |  |  |
|  |  |  |  |  | DC - 5 | XB - Heating On | C3 - Eco | 00 - Elektro | 09 - Mix/Elektro 1 | X2 - Elektro |  |  |  |  |  |  |
|  |  |  |  |  | E6 - 6 | AX - Bolier Off | D0 - Hot + Boost |  | 12 - Mix/Elektro 2 | X3 - Mix |  |  |  |  |  |  |
|  |  |  |  |  | F0 - 7 | 2X - Boiler On |  |  |  | BX - Lüfter Eco |  |  |  |  |  |  |
|  |  |  |  |  | FA - 8 |  |  |  |  | DX - Lüfter High |  |  |  |  |  |  |
|  |  |  |  |  | 04 - 9 | Boost immer AA 2A D0 |  |  |  | 1X - vent 1 |  |  |  |  |  |  |
|  |  |  |  |  | 0E - 10 | Right Nibble is Part of selected temp |  |  |  | 2X - Vent 2 |  |  |  |  |  |  |
|  |  |  |  |  | 18 - 11 | Left nibble is upper nibble of three-nibble selected boiler temp (off/40°C/60°C) |  |  |  | 3X - Vent 3 |  |  |  |  |  |  |
|  |  |  |  |  | 22 - 12 | Decoding of selected temp and boiler temp according to TempCode sheet |  |  |  | 4X - Vent 4 |  |  |  |  |  |  |
|  |  |  |  |  | 2C - 13 |  |  |  |  | 5X - Vent 5 |  |  |  |  |  |  |
|  |  |  |  |  | 36 - 14 |  |  |  |  | 6X - Vent 6 |  |  |  |  |  |  |
|  |  |  |  |  | 40 - 15 |  |  |  |  | 7X - Vent 7 |  |  |  |  |  |  |
|  |  |  |  |  | 4A - 16 |  |  |  |  | 8X - Vent 8 |  |  |  |  |  |  |
|  |  |  |  |  | 54 - 17 |  |  |  |  | 9X - Vent 9 |  |  |  |  |  |  |
|  |  |  |  |  | 5E - 18 |  |  |  |  | AX - Vent 10 |  |  |  |  |  |  |
|  |  |  |  |  | 68 - 19 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 72 - 20 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 7C - 21 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 86 - 22 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 90 - 23 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 9A - 24 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | A4 - 25 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | AE - 26 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | B8 - 27 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | C2 - 28 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | CC - 29 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | D6 - 30 |  |  |  |  |  |  |  |  |  |  |  |
|  | Combi 6E > CP Plus | 21 - Status | 61 | 6A 3B B5 3C 12 01 F0 0F | 0 - Room temp. Sensor | 1 - ? | 2 - Water temp. | 3 -? | 4 -? | 5 - | 6 - ? | 7 - ? |  |  |  |  |
|  |  |  |  |  | XX - Temp | Right Nibble is Part of room temp | XX - Temp | 3C | 12 - ? | 01 - off | F0 | 0F |  |  |  |  |
|  |  |  |  |  |  | Left Nibble is Part of water temp |  | 28 - ? | 0 - ? | 22 - On + Airvent |  |  |  |  |  |  |
|  |  |  |  |  | 16,2 = 4C |  | 30 = BD |  |  | 02 - On |  |  |  |  |  |  |
|  |  |  |  |  | 16,9 = 53 |  | =(RN(D1)<<4) & D2 |  |  | 32 - Fatal error |  |  |  |  |  |  |
|  |  |  |  |  | 17,6 = 5A |  |  |  |  | 31- Error (?) |  |  |  |  |  |  |
|  |  |  |  |  | 18,3 = 61 |  |  |  |  | 21 - Airvent (?) |  |  |  |  |  |  |
|  |  |  |  |  | 18,7 = 65 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 19,5 = 6D |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 20,1 = 74 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 20,8 = 7A |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 21,7 = 83 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 23,2 = 92 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 25,5 = A9 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 27,4 = BC |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 30 = D6 |  |  |  |  |  |  |  |  |  |  |  |
|  | Combi 6E > CP Plus | 22 - Status | E2 | 8E 20 10 04 FF FF FF FF | Voltage in 100mV | Settings made by CP+ | 2-? |  | 4-? | 5-? | 6-? | 7-? |  |  |  |  |
|  |  |  |  |  | 8E | F0 - Heating on | 10- Boiler eco heiß (35°C) | 4 | FF | FF | FF | FF |  |  |  |  |
|  |  |  |  |  | 8A-On | 20 - Standy AC on | 11 - Boiler eco aufheizen | 04 - normal |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 8C-Standby | 00 - Standby AC off | 18 -? | 05 - error |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 8D- | D0 - Error | 31 - Boiler hot/boost aufheizen | FF - (Fatal) Error (?) |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 80 | 70 - Fatal error | 30 - Boiler hot/boost heiß (50°C) | FE - normal (?) |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 81 | 50 - Boiler on |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 82 | 40 - Boiler off |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 84 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 86 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 87 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 88 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 89 |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 7F |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | PID = Protected ID |
|  |  |  |  |  |  |  | Truma Supplier ID 0x4617 |  |  |  |  |  |  |  |  | NAD = Node Adress |
|  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | PCI = Protocol Control Information |
|  | Truma Combi 6E Diagnostics |  |  |  |  |  | RSID = SID + 40 |  |  |  |  |  |  |  |  | SID = Service Indentifier |
|  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | RSID = Response Service Identifier |
|  | Diagnostic Request | ID | PID |  | NAD | PCI | SID | D1 | D2 | D3 | D4 | D5 |  |  |  |  |
|  | CP Plus > Combi 6E | 3C - 1.Frame | 3C | 01 06 B8 40 03 01 00 FF | 01 | 06 | B8 |  |  | 0 - off; 1-on | 0-?;1-?; 2-? | 1-?;92-?;FF-? |  |  |  | SID B2 = Read by Identifier |
| read by identifer |  | 3C - 2.Frame |  | 7F 06 B2 00 17 46 40 03 | 7F | 06 | B2 | 00 = Product ID | Supplier ID LSB | Supplier ID MSB | Function ID LSB | Function ID MSB |  |  |  | SID B8 = Reserved |
| read by identifer |  | 3C - 3.Frame |  | 7F 06 B2 23 17 46 40 03 | 7F | 06 | B2 | 23 = Current Error | Supplier ID LSB | Supplier ID MSB | Function ID LSB | Function ID MSB |  |  |  |  |
|  | Diagnostic Respons | ID | PID |  | NAD | PCI | RSID | D1 | D2 | D3 | D4 | D5 |  |  |  |  |
|  | Combi 6E > CP Plus | 3D - 1.Frame | 7D | 01 06 F8 00 01 00 FF 05 | 01 | 06 | F8 | 00 - 01 ? | 01 - normal(?); 02 - error (?); 04 - after reset! | 0 | FF | 03-04-05 |  |  |  |  |
|  |  | 3D - 2.Frame |  | 01 06 F2 17 46 40 03 2B | 01 | 06 | F2 | Supplier ID LSB | Supplier ID MSB | Function ID LSB | Function ID MSB | Variant ID |  |  |  |  |
|  |  | 3D - 3.Frame |  | 01 06 F2 02 00 00 00 00 | 01 | 06 | F2 | Format x01/x02 | Class | Error Code | Code |  |  |  |  |  |
|  | Truma Aventa Comfort Diagnostic |  |  |  |  |  | RSID = SID + 40 |  |  |  |  |  |  |  |  |  |
|  | Diagnostic Request | ID | PID |  | NAD | PCI | SID | D1 | D2 | D3 | D4 | D5 |  |  |  |  |
|  | CP Plus > Aventa | 3C - 1.Frame | 3C | 7F 06 B2 00 17 46 00 FC | 7F | 06 | B2 | 00 = Product ID | Supplier ID LSB | Supplier ID MSB | Function ID LSB | Function ID MSB |  |  |  |  |
|  |  | 3C - 2.Frame | 3C | 7F 06 B2 23 17 46 00 0C | 7F | 06 | B2 | 23 = Current Error | Supplier ID LSB | Supplier ID MSB | Function ID LSB | Function ID MSB |  |  |  |  |
|  | Diagnostic Respons | ID | PID |  | NAD | PCI | RSID | D1 | D2 | D3 | D4 | D5 |  |  |  |  |
|  | Aventa > CP Plus | 3D - 1.Frame | 7D | 02 06 F2 17 46 00 0C 00 | 02 | 06 | F2 |  |  | Function ID LSB | Function ID MSB | Variant ID |  |  |  |  |
|  |  | 3D - 2.Frame | 7D | 02 06 F2 01 00 00 00 FF | 02 | 06 | F2 |  |  |  |  |  |  |  |  |  |
|  |  | ID | PID | Data | current Temp, the TempCode Tab |  | Set Temp, the TempCode Tab |  |  |  |  |  |  |  |  |  |
|  | CP Plus > Aventa | 17 - Command on/off/mode | 97 | A2 0B 86 0B 71 00 00 FF | 0 - Room Temp | 1 - Allways 0A/0B | 2 - Sel. Temp | 3 - Allways 0A/0B | 4 - Vent Level | 5 - Mode | 6 - Light | 7 - Allways FF |  |  |  |  |
|  |  |  |  |  |  | 0B | 4A - 16 | 0B | 71 - low | 00 - off | 00 - off |  |  |  |  |  |
|  |  |  |  |  |  | 0B | 54 - 17 | 0B | 72 - Mid | 04 - Vent | 14 - 1 |  |  |  |  |  |
|  |  |  |  |  |  | 0B | 5E - 18 | 0B | 73 - high | 05 - cool | 28 - 2 |  |  |  |  |  |
|  |  |  |  |  |  | 0B | 68 - 19 | 0B |  | 06 - heat | 3C - 3 |  |  |  |  |  |
|  |  |  |  |  |  | 0B | 72 - 20 | 0B |  | c0 off | 50 - 4 |  |  |  |  |  |
|  |  |  |  |  |  | 0B | 7C - 21 | 0B |  | c5 vent | 64 - 5 |  |  |  |  |  |
|  |  |  |  |  |  | 0B | 86 - 22 | 0B |  | c6 cool |  |  |  |  |  |  |
|  |  |  |  |  |  | 0B | 90 - 23 | 0B |  | c7 heat |  |  |  |  |  |  |
|  |  |  |  |  |  | 0B | 9A - 24 | 0B |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  | 0B | A4 - 25 | 0B |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  | 0B | AE - 26 | 0B |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  | 0B | B8 - 27 | 0B |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  | 0B | C2 - 28 | 0B |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  | 0B | CC - 29 | 0B |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  | 0B | D6 - 30 | 0B |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  | 0B | E0 - 31 | 0B |  |  |  |  |  |  |  |  |