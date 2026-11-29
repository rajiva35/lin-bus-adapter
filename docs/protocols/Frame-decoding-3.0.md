# Frame decoding 3.0

|  | Direction | ID | PID | Data | D0 | D1 | D2 | D3 |  | D4 | D5 |  | D6 | D7 | checksum Model |  |  |  |  |  |  |  |  |  |  |  |  |  |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
|  |  |  |  |  | 00 |  | 01 | Temp. Soll Luft |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 0 - Sel. Temp |  | 1 - Off/on |  |  | Umrechnung siehe Tabelle TempCode |  |  |  |  | enhanced Checksum |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | CP Plus > Combi 4/6E | 03 | 03 | 90 0B FF FF FF FF FF FF | 90 = 23 Grad |  | 0A - Heating Off |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | AA = off |  | 0B - Heating On | 0°C - Off |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 86 |  | 0B | 22°C |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | CP Plus > Combi 4/6E | 04 | C4 | AA 0A FF FF FF FF FF FF | 0 - Boiler |  | 1 - Energiemix | Temp. Soll Wasser |  |  |  |  |  |  | enhanced Checksum |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | AA - Off |  | 0A - Heating | 0°C - Off |  | Umrechnung siehe Tabelle TempCode |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 3A - Eco |  | 0C - Boiler | 40°C - Eco |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | D0 - Hot |  | 0C - Hot | 55°C - Hot |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 02 - Boost |  | 0D - Boost | 60°C - Boost |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | CP Plus > Combi 4/6E | 05 | 85 | 02 FF FF FF FF FF FF FF | 01 |  | FF | Gas |  | Combi ohne E |  |  |  |  | enhanced Checksum |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 02 |  | FF | EL 1/EL2 |  | nur Combi E-Version |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 03 |  | FF | Mix 1/Mix 2 |  | nur Combi E-Version |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | CP Plus > Combi 4/6E | 06 | 06 | 08 07 FF FF FF FF FF FF | 00 |  | 00 | Gas |  | Combi ohne E |  |  |  |  | enhanced Checksum |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 08 |  | 07 | Mix 2/EL 2 |  | nur Combi E-Version |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 84 |  | 03 | Mix1/EL1 |  | nur Combi E-Version |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | CP Plus > Combi 6E | 07 | 47 | E1 FE FF FF FF FF FF FF | E0 |  | FE |  |  |  |  |  |  |  | enhanced Checksum |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | E1 |  | FE |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | F1 |  | FE |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | F2 |  | FE |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | CP Plus > Combi 4 | 07 | 47 | 00 00 FF FF FF FF FF FF | 01 Vent off Stufe 1 |  |  |  |  |  |  |  |  |  | enhanced Checksum |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  | 01 00 FF FF FF FF FF FF | 11 Vent on Stufe 1 (ECO) |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  | 02 00 FF FF FF FF FF FF | 12 Vent on Stufe 2 (High) |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 1A Vent on Stufe 10 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | LN=1 (Left Nibble) On bei nur Vent über CP-Plus; 10 Stufen 1->A |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | LN=0 bei Vent on durch Boiler/Heizung; Wird beim einschalten der Heizung automatisch auf 0 gesetzt |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | RN Ventilatorstufe 1bis 10; 1 -> A |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | CP Plus <> Combi 4 ?? | 08 |  | 86 0B 71 00 00 00 00 FF | 86 |  | 0B | 71 |  | Frame nur verfügbar wenn Heizung ON |  |  |  |  | enhanced Checksum |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | ID 08 nur wenn Heizung läuft. |  |  | 86 0B 71 00 00 00 00 00 | B86 - Temp ?? |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | Combi 6E > CP Plus | 16 | D6 | 00 0F 72 0B 6C 0B 41 84 |  |  |  | Temp. ist Luft |  | Temp | Temp. ist Wasser |  | Temp |  | enhanced Checksum |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | Combi 4 > CP Plus | 16 | D6 | 00 05 72 0B 6C 0B FF 7F | 00 |  | 07 | E1 | 0 | B | 78 | 0 | C | FF | 7F |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  | 00 0D 72 0B 6C 0B F5 84 |  |  |  |  | 0 | B |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | ?? |  | 05 Boiler off |  |  |  | 6C | 0 | B |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  |  | 15 Boiler on |  |  |  |  |  |  | 41 | 84 |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  |  | 0D Boiler off Heizung on |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  |  | 1D Boiler on Heizung on |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  |  | Bit4 Boiler on/off |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  |  | Bit3 Heizung on/off |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | CP Plus > Combi 6E | 3C | 3C | 01 06 B8 01 03 01 00 00 |  |  |  |  |  |  |  |  |  |  | classic checksum |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  | 7F 06 B2 00 17 46 01 03 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  | 7F 06 B2 23 17 46 01 03 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | Combi 6E > CP Plus | 3D | 7D | 01 03 F8 02 02 FF FF FF |  |  |  |  |  |  |  |  |  |  | classic checksum |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  | 01 06 F2 17 46 01 03 02 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  | 01 06 F2 01 00 00 00 FF |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | Direction | ID | PID | Data | D0 | D1 | D2 | D3 |  | D4 | D5 |  | D6 | D7 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | CP-Plus (Combi 4) > iNetBox |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | Werte-update iNetBox | 3C | 3C | 03 10 29 BB 00 1F 00 1E | 03 | 10 | 29 | BB | 0 | 0 | 1F | 0 | 0 | 1E | classic checksum |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  | 03 21 00 00 22 FF FF FF | 03 | 21 | 00 | 00 | 2 | 2 | FF | F | F | FF |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  | 03 22 54 01 14 33 00 61 | 03 | 22 | 54 | 01 | 1 | 4 | 33 | 0 | 0 | 61 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  | 03 23 90 0B 01 00 00 00 | 03 | 23 | 90 | 0B | 0 | 1 | 00 | 0 | 0 | 00 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  |  | Solltemperatur Luft; OFF hier 00 00 |  |  | Vent |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  |  | nicht wie bei CP-Plus AA 0A |  |  | 1 eco |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  |  |  |  |  | A high |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  | 03 24 00 00 00 00 01 01 | 03 | 24 | 3A | 0C | 0 | 0 | 00 | 0 | 1 | 01 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  |  | Solltemperatur Wasser; off hier 00 00 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  |  | nicht wie bei CP-Plus AA 0A |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  | 03 25 D0 0C 76 0B 05 00 | 03 | 25 | D0 | 0C | 7 | 6 | 0B | 0 | 5 | 00 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  |  | Ist Temp Wasser | RN- Ist Temp W. | Ist Temp Luft |  | RN- Ist T. Luft |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  |  |  | Wassertemp in 1°C Schritten ; Berechnung nach Tabelle TempCode |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  | 03 26 00 00 00 00 00 00 | 03 | 26 | 00 | 00 | 0 | 0 | 00 | 0 | 0 | 00 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | iNetBox |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | Direction | ID | PID | Data | D0 | D1 | D2 | D3 |  | D4 | D5 |  | D6 | D7 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | CP-Plus (Combi 4) > iNetBox |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | Sync Werte-update |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | new Data | 3C | 3C | 03 05 B9 00 1F 00 00 FF | 03 | 05 | B9 |  |  |  |  |  | 00 |  | classic checksum |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | ready for new data | 3D | 7D | 03 02 F9 00 FF FF FF FF | 03 | 02 | F9 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  | new Data | 03 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 26 00 00 00 00 00 00 | 03 | 26 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | got data | 3D | 7D | 03 01 FB FF FF FF FF FF | 03 | 01 | FB |  |  |  |  |  | 01 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | end of Data | 3C | 3C | 03 05 B9 00 1F 00 01 FF | 03 | 05 | B9 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
|  | response to end of data | 3D | 7D | 03 02 F9 00 FF FF FF FF | 03 | 02 | F9 |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |