# Logging-Inet-Box

|  | Time Stamp(sec) | Frame ID | PID | Frame Data | Baud | Direction | Comment |  | Just comments to the Log block |  |  |  |  |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
|  | 81,575057 | 20 | 20 | AA AA AA FA 00 01 E0 0F | 9653 | CP > Combi 6 | Mode Standby, see decoding sheet |  | This Block ist Standy |  |  |  |  |
|  | 81,625773 | 21 | 61 | 56 5B C0 3C 12 01 F0 0F | 9634 | Combi 6 > CP | Status Combi 6 see decoding sheet |  | CP Plus, Inet Box and Combi |  |  |  |  |
|  | 81,676489 | 22 | E2 | 8B 20 10 04 FF FF FF FF | 9653 | Combi 6 > CP | Status Combi 6 see decoding sheet |  | Frames repeat every 10 sec |  |  |  |  |
|  | 81,726796 | 3C | 3C | 01 06 B8 40 03 00 00 FF | 9653 | CP > Combi 6 | First Value |  |  |  |  |  |  |
|  | 81,777512 | 3D | 7D | 01 06 F8 00 01 00 FF 05 | 9634 | Combi 6 > CP | Answer Combi 6 no 1 |  |  |  |  |  |  |
|  |  | 18 | D8 | FE FF FF FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 7F 06 B2 00 17 46 00 1F | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 03 06 F2 17 46 00 1F 00 | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 20 | 20 | AA AA AA FA 00 01 E0 0F | 9653 | CP > Combi 6 |  |  |  |  |  |  |  |
|  |  | 21 | 61 | 56 5B C0 3C 12 01 F0 0F | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 22 | E2 | 8B 20 10 04 FF FF FF FF | 9653 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 7F 06 B2 00 17 46 40 03 | 9653 | CP > Combi 6 | second Value |  |  |  |  |  |  |
|  |  | 3D | 7D | 01 06 F2 17 46 40 03 2B | 9634 | Combi 6 > CP | Answer Combi 6 no 2 |  |  |  |  |  |  |
|  |  | 18 | D8 | FE FF FF FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 7F 06 B2 00 17 46 00 1F | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 03 06 F2 17 46 00 1F 00 | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 20 | 20 | AA AA AA FA 00 01 E0 0F | 9653 | CP > Combi 6 |  |  |  |  |  |  |  |
|  |  | 21 | 61 | 56 5B C0 3C 12 01 F0 0F | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 22 | E2 | 8B 20 10 04 FF FF FF FF | 9653 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 7F 06 B2 00 17 46 40 03 | 9653 | CP > Combi 6 | third value |  |  |  |  |  |  |
|  |  | 3D | 7D | 01 06 F2 02 00 00 00 00 | 9634 | Combi 6 > CP | Answer Combi 6 no 3 |  |  |  |  |  |  |
|  |  | 18 | D8 | FE FF FF FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 7F 06 B2 00 17 46 00 1F | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 03 06 F2 17 46 00 1F 00 | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | Frame ID |  | Frame Data | Baud | Direction | Comment |  | Just comments to the Log block |  |  |  |  |
|  |  | 20 | 20 | AA AA AA FA 00 01 E0 0F | 9653 | CP > Combi 6 | Mode Heating EL2 24 C |  | This Block is starting heating with inet |  |  |  |  |
|  |  | 21 | 61 | 56 5B C0 3C 12 01 F0 0F | 9634 | Combi 6 > CP | Status C6E see decoding |  | Frames 3C and answer 3D |  |  |  |  |
|  |  | 22 | E2 | 8B 20 10 04 FF FF FF FF | 9653 | Combi 6 > CP | 1. Block 8E>8C |  | Different 3 Times, then repeat |  |  |  |  |
|  |  | 3C | 3C | 7F 06 B2 00 17 46 40 03 | 9653 | CP > Combi 6 | First Value 5. Block 00>01 |  |  |  |  |  |  |
|  |  | 3D | 7D | 01 06 F2 17 46 40 03 2B | 9634 | Combi 6 > CP | Answer Combi 6 no 1 |  |  |  |  |  |  |
|  |  | 18 | D8 | FE FF FF FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  | First Frame 11 Bytes | 3C | 3C | 03 10 0B BA 00 1f 00 1E | 9634 | CP > Inet |  |  | Multi package request BA.00.1F.00.1E.00.00.22.FF.FF.FF |  |  |  |  |
|  | Continius Frame | 3C | 3C | 03 21 00 00 22 FF FF FF | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  | First Frame 41 Bytes | 3D | 7D | 03 10 29 FA 00 1F 00 1E | 9634 | Inet > CP |  |  | Multi package response FA.00.1F.00.1E.00.00.22.FF.FF.FF.54.01.0C.32.0A.AD.86.0B.01.00.08.07.00.00.08.07.02.02.00.00.00.00.00.00.00.00.00.00.00.00 |  |  |  |  |
|  | Continius Frame | 3D | 7D | 03 21 00 00 22 FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  | Continius Frame | 3D | 7D | 03 22 54 01 0C 32 0A AD | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  | Continius Frame | 3D | 7D | 03 23 86 0B 01 00 08 07 | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  | Continius Frame | 3D | 7D | 03 24 00 00 08 07 02 02 | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  | Continius Frame | 3D | 7D | 03 25 00 00 00 00 00 00 | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  | Continius Frame | 3D | 7D | 03 26 00 00 00 00 00 00 | 9634 | Inet > CP | 0 |  |  |  |  |  |  |
|  |  | 21 | 61 | 56 5B C0 3C 12 01 F0 0F | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 22 | E2 | 8B 20 10 04 FF FF FF FF | 9653 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 7F 06 B2 23 17 46 40 03 | 9653 | CP > Combi 6 | Third Value |  |  |  |  |  |  |
|  |  | 3D | 7D | 01 06 F2 02 00 00 00 00 | 9634 | Combi 6 > CP | Answer Combi 6 no 3 |  |  |  |  |  |  |
|  |  | 18 | D8 | FE FF FF FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | FF FF FF FF FF FF FF FF | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 00 55 03 66 5B A7 0E 49 | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 21 | 61 | 56 5B C0 3C 12 01 F0 0F | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 22 | E2 | 8B 20 10 04 FF FF FF FF | 9653 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 01 06 B8 40 03 00 00 FF | 9653 | CP > Combi 6 | Third Value |  |  |  |  |  |  |
|  |  | 3D | 7D | 01 06 F8 00 01 00 FF 05 | 9634 | Combi 6 > CP | Answer Combi 6 no 1 |  |  |  |  |  |  |
|  |  | 18 | D8 | FE FF FF FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 05 B9 00 1F 00 00 FF | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 03 02 F9 00 FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 20 | 20 | 86 AB AA 00 12 B2 E0 0F | 9634 | CP > Combi 6 | Heating start command from cp plus |  |  |  |  |  |  |
|  |  | 21 | 61 | 56 5B C0 3C 12 01 F0 0F | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 22 | E2 | 8B 60 10 04 FF FF FF FF | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 7F 06 B2 00 17 46 40 03 | 9634 | CP > Combi 6 |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 01 06 F2 17 46 40 03 2B | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 18 | D8 | FE FF FF FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 10 29 BB 00 1F 00 1E | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 21 00 00 22 FF FF FF | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 22 54 01 02 0D 0A 91 | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 23 00 00 00 00 00 00 | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 24 00 00 00 00 00 00 | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 25 00 00 00 00 00 00 | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 26 00 00 00 00 00 00 | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 03 01 FB FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 20 | 20 | 86 AB AA 00 12 B2 E0 0F | 9634 | CP > Combi 6 |  |  |  |  |  |  |  |
|  |  | 21 | 61 | 56 5B C0 3C 12 01 F0 0F | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 22 | E2 | 8B 60 10 04 FF FF FF FF | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 7F 06 B2 23 17 46 40 03 | 9634 | CP > Combi 6 |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 01 06 F2 02 00 00 00 00 | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 18 | D8 | FE FF FF FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | FF FF FF FF FF FF FF FF | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 00 55 03 66 5B A7 0E 49 | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 21 | 61 | 56 5B C0 3C 12 01 F0 0F | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 22 | E2 | 8B 60 10 04 FF FF FF FF | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 01 06 B8 40 03 01 00 FF | 9634 | CP > Combi 6 |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 01 06 F8 00 01 00 FF 05 | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 18 | D8 | FE FF FF FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 05 B9 00 1F 00 00 FF | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 03 02 F9 00 FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 20 | 20 | 86 AB AA 00 12 B2 E0 0F | 9634 | CP > Combi 6 |  |  |  |  |  |  |  |
|  |  | 21 | 61 | 56 5B C0 3C 12 01 F0 0F | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 22 | E2 | 8B 60 10 04 FF FF FF FF | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 7F 06 B2 00 17 46 40 03 | 9634 | CP > Combi 6 |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 01 06 F2 17 46 40 03 2B | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 18 | D8 | FE FF FF FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 10 29 BB 00 1F 00 1E | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 21 00 00 22 FF FF FF | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 22 54 01 14 33 00 37 | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 23 86 0B 01 00 08 07 | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 24 00 00 08 07 02 02 | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 25 08 0C 56 0B 02 00 | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 26 00 00 00 00 00 00 | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 03 01 FB FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 20 | 20 | 86 AB AA 00 12 B2 E0 0F | 9634 | CP > Combi 6 |  |  |  |  |  |  |  |
|  |  | 21 | 61 | 56 5B C0 3C 12 01 F0 0F | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 22 | E2 | 8B 60 10 04 FF FF FF FF | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 7F 06 B2 00 17 46 40 03 | 9634 | CP > Combi 6 |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 01 06 F2 02 00 00 00 00 | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 18 | D8 | FE FF FF FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | FF FF FF FF FF FF FF FF | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 00 55 03 66 5B A7 0E 49 | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 21 | 61 | 56 5B C0 3C 12 01 F0 0F | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 22 | E2 | 8B 60 10 04 FF FF FF FF | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 01 06 B8 40 03 01 00 FF | 9634 | CP > Combi 6 |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 01 06 F8 00 01 02 FF 05 | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 18 | D8 | FE FF FF FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 05 B9 00 1F 00 00 FF | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 03 02 F9 00 FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 20 | 20 | 86 AB AA 00 12 B2 E0 0F | 9634 | CP > Combi 6 |  |  |  |  |  |  |  |
|  |  | 21 | 61 | 56 5B C0 3C 12 22 F0 0F | 9634 | Combi 6 > CP | Heating running |  |  |  |  |  |  |
|  |  | 22 | E2 | 8A F0 10 04 FF FF FF FF | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 7F 06 B2 00 17 46 40 03 | 9634 | CP > Combi 6 |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 01 06 F2 17 46 40 03 2B | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 18 | D8 | FE FF FF FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 10 29 BB 00 1F 00 1E | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 21 00 00 22 FF FF FF | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 22 54 01 14 33 00 37 | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 23 86 0B 01 00 08 07 | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 24 00 00 08 07 02 02 | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 25 08 0C 56 0B 06 00 | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 03 26 00 00 00 00 00 00 | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 03 01 FB FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 20 | 20 | 86 AB AA 00 12 B2 E0 0F | 9634 | CP > Combi 6 |  |  |  |  |  |  |  |
|  |  | 21 | 61 | 56 5B C0 3C 12 22 F0 0F | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 22 | E2 | 8A F0 10 04 FF FF FF FF | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 7F 06 B2 23 17 46 40 03 | 9634 | CP > Combi 6 |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 01 06 F2 02 00 00 00 00 | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 18 | D8 | FE FF FF FF FF FF FF FF | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | FF FF FF FF FF FF FF FF | 9634 | CP > Inet |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 00 55 03 66 5B A7 0E 49 | 9634 | Inet > CP |  |  |  |  |  |  |  |
|  |  | 21 | 61 | 56 5B C0 3C 12 22 F0 0F | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 22 | E2 | 89 F0 10 04 FF FF FF FF | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |
|  |  | 3C | 3C | 01 06 B8 40 03 01 00 FF | 9634 | CP > Combi 6 |  |  |  |  |  |  |  |
|  |  | 3D | 7D | 01 06 F8 00 01 02 FF 05 | 9634 | Combi 6 > CP |  |  |  |  |  |  |  |