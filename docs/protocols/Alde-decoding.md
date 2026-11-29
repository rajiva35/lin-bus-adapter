# Alde-decoding

|  | Direction | ID | PID | Data | D0 | D1 | D2 | D3 | D4 | D5 | D6 | D7 |  |  | checksum Model |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
|  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | enhanced Checksum |
|  | 3020 HE > Alde | 03 | 03 | 72 0B 00 FF FF FF FF FF | 72 | 0B | 00 | FF | FF | FF | FF | FF |  |  |  |
|  | Heating |  |  |  | TempCode desired RoomTemp |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | Here 20 Grad C |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | Umrechnung siehe Tabelle TempCode |  |  |  |  |  |  |  |  |  |  |
|  | 3020 HE > Alde | 04 | C4 | AA 0A FF FF FF FF FF FF | AA | 0A | FF | FF | FF | FF | FF | FF |  |  | enhanced Checksum |
|  | Boiler |  |  |  | AA | 0A | 0°C - Off |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 9E | 0C | 50°C - Eco |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 34 | 0D | 65°C - Hot |  |  |  |  |  |  |  |  |
|  |  |  |  |  | Umrechnung siehe Tabelle TempCode |  |  |  |  |  |  |  |  |  |  |
|  | 3020 HE > Alde | 05 | 85 | 02 08 90 FF FF FF FF FF | 02 | 08 | 90 | FF | FF | FF | FF | FF |  |  | enhanced Checksum |
|  | Mode |  |  |  | 01 | Gas |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 02 | EL 1-3 KW |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 04 | EL + GAS |  |  |  |  |  |  |  |  |  |
|  | 3020 HE > Alde | 06 | 06 | D0 07 2F F5 FF FF FF FF | D0 | 07 | 2F | F5 | FF | FF | FF | FF |  |  | enhanced Checksum |
|  | Electric Setting |  |  |  | B8 | 0B | 3KW |  |  |  |  |  |  |  |  |
|  |  |  |  |  | D0 | 07 | 2KW |  |  |  |  |  |  |  |  |
|  |  |  |  |  | E8 | 03 | 1KW |  |  |  |  |  |  |  |  |
|  |  |  |  |  | 00 | 00 | 0KW |  |  |  |  |  |  |  |  |
|  | 3020 HE > Alde | 07 | 47 | D6 0B FF FF 22 00 20 44 | D6 | 0B | FF | FF | 22 | 00 | 20 | 44 |  |  | enhanced Checksum |
|  | Current Temp |  |  |  | TempCode Ist current Temp |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | Here 30 Grad C |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | Umrechnung siehe Tabelle TempCode |  |  |  |  |  |  |  |  |  |  |
|  |  | 13 | D3 | AE 0B 00 FF FF FF FF FF | AE | 0B |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | AE |  |  |  |  |  |  |  |  |  |  |
|  |  |  |  |  | A4 |  |  |  |  |  |  |  |  |  |  |
|  |  | 15 | 55 | 00 00 2F F5 FC 08 FF F |  |  |  |  |  |  |  |  |  |  |  |
|  | Alde > 3020 HE | 16 | D6 | FF 05 FF FF 72 0B 31 85 | FF | 05 | FF | FF | 72 | 0B | 31 | 85 |  |  |  |
|  |  |  |  |  |  |  |  |  | Temp Setting |  | 45 | Heating |  |  |  |
|  |  |  |  |  |  |  |  |  | Here 20 Grad C |  | 31 | Boiler |  |  |  |
|  |  | 1B | 5B | 72 0B FF 7F FF 7F 00 00 |  |  |  |  |  |  |  |  |  |  |  |
|  | 3020 HE > Alde | 3C | 3C | 7F 06 B2 00 DE 41 01 01 |  |  |  |  |  |  |  |  |  |  |  |