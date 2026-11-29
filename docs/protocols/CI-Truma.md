# CI Truma

|  | Truma Combi | ID | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |  |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
|  | Control Frame | 37 | 00 | 00 | 01 | FF | FF | FF | FF | FF |  |
|  |  |  | Target Water 0.1 Grad C Bit |  | 01 - Fuel | Power Limit, Valid Values |  |  |  |  |  |
|  |  |  | -273 Grad C offset |  | 02 -230V | 8403 - 900W |  |  |  |  |  |
|  |  |  | 0000 - off |  | 03 - Booth | 8407 - 1800W |  |  |  |  |  |
|  |  |  | 0C3A - Eco 40 Grad C |  |  |  |  |  |  |  |  |
|  |  |  | 0D02 - Hot 60 Grad C |  |  |  |  |  |  |  |  |
|  | Info Frame | 38 | 00 | 00 | 01 | FF | FF | FF | FF | FF |  |
|  |  |  | Target Water 0.1 Grad C Bit |  | 00 - Fuel | Power Limit, Valid Values |  | Bit 0 - Frostctrl. |  |  |  |
|  |  |  | -273 Grad C offset |  | 02 -230V | 8403 - 900W |  | Bit 1 - 230V |  |  |  |
|  |  |  | 0000 - off |  | 03 - Booth | 8407 - 1800W |  | Bit 2 - Window |  |  |  |
|  |  |  | 0C3A - Eco 40 Grad C |  |  |  |  | Bit 3 - Manual |  |  |  |
|  |  |  | 0D02 - Hot 60 Grad C |  |  |  |  | Bit 6 - Error |  |  |  |
|  |  |  |  |  |  |  |  | Bit 7 - Combi Err. |  |  |  |
|  | Control Frame | 39 | 00 | 00 | 01 | FF | FF | FF | FF | FF |  |
|  |  |  | Bit 0-11 Target Air Temp. |  | Reserved | 01 - Fuel |  |  |  |  |  |
|  |  |  | -273 Grad C offset |  |  | 02 -230V |  |  |  |  |  |
|  |  |  | 000 - off |  |  | 03 - Booth |  |  |  |  |  |
|  |  |  | ADC - 5 Grad C |  |  |  |  |  |  |  |  |
|  |  |  | BD6 - 30 Grad C |  |  |  |  |  |  |  |  |
|  |  |  | Bit 12-15 Mode |  |  |  |  |  |  |  |  |
|  |  |  | 00 - Normal |  |  |  |  |  |  |  |  |
|  |  |  | 01 - Automatic |  |  |  |  |  |  |  |  |
|  | Info Frame | 3A | 00 | 00 | 01 | FF | FF | FF | FF | FF |  |
|  |  |  | Bit 0-11 Target Air Temp. |  |  |  | 01 - Fuel |  |  |  |  |
|  |  |  | -273 Grad C offset |  |  |  | 02 -230V |  |  |  |  |
|  |  |  | 000 - off |  |  |  | 03 - Booth |  |  |  |  |
|  |  |  | ADC - 5 Grad C |  |  |  |  |  |  |  |  |
|  |  |  | BD6 - 30 Grad C |  |  |  |  |  |  |  |  |
|  |  |  | Bit 12-15 Mode |  |  |  |  |  |  |  |  |
|  |  |  | 00 - Normal |  |  |  |  |  |  |  |  |
|  |  |  | 01 - Automatic |  |  |  |  |  |  |  |  |
|  | Truma Clima | ID | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |  |
|  | Control Frame | 08 | 00 | 00 | 01 | FF | FF | FF | FF | FF |  |
|  |  |  | Bit 0-11 Target Room Temp. |  | Fan Mode | Clima Mode |  |  | Light 1% Bit |  |  |
|  |  |  | -273 Grad C offset |  | 71 - Low | 00 - Off |  |  |  |  |  |
|  |  |  | 04BA-0BE0 16-31 Grad C Normal |  | 72 - mid | 04 - Fan |  |  |  |  |  |
|  |  |  | 0B5E-0BA4 18-25 Grad C Auto |  | 73 - high | 05 - Cool |  |  |  |  |  |
|  |  |  | Bit 12-15 Mode |  | 74 - night | 06 - Heat |  |  |  |  |  |
|  |  |  | 00 - Normal |  |  | 07 - Auto |  |  |  |  |  |
|  |  |  | 01 - Automatic |  |  |  |  |  |  |  |  |
|  | Info Frame | 17 | 00 | 00 | 01 | FF | FF | FF | FF | FF |  |
|  |  |  | Actual Room Temp 0.1 Grad C Bit |  | Bit 0-11 Target Room Temp. |  | Fan Mode | Bit 0-3 Mode | Light 1% Bit |  |  |
|  |  |  | -273 Grad C offset |  | -273 Grad C offset |  | 70 - Ignore | 00 - Off |  |  |  |
|  |  |  |  |  | 04BA-0BE0 16-31 Grad C Normal |  | 71 - Low | 04 - Fan |  |  |  |
|  |  |  |  |  | 0B5E-0BA4 18-25 Grad C Auto |  | 72 - mid | 05 - Cool |  |  |  |
|  |  |  |  |  | Bit 12-15 Mode |  | 73 - high | 06 - Heat |  |  |  |
|  |  |  |  |  | 00 - Normal |  | 74 - night | 07 - Auto |  |  |  |
|  |  |  |  |  | 01 - Automatic |  |  | Bit 4 - Manual |  |  |  |
|  |  |  |  |  |  |  |  | Bit 5 - Error |  |  |  |