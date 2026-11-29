# CI Votronic

|  | Votronic Inverter | ID | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
|  | Control Frame | 1C | 01 | FF | 01 | FF | FF | FF | FF | FF |
|  |  |  |  |  |  | Bit 0 - on/off |  |  |  |  |
|  |  |  |  |  |  | Bit 1 - Manual |  |  |  |  |
|  | Info Frame | 1D | FF | FF | FF | FF | FF | FF | FF | FF |
|  |  |  |  |  |  | Workload % | Bit 2 - OVP | Bit 0 - on/off |  |  |
|  |  |  |  |  |  | 0-255 | Bit 7 - Outp. high | Bit 2 - Bussy |  |  |
|  |  |  |  |  |  |  |  | Bit 4 - Mode |  |  |
|  |  |  |  |  |  |  |  | Bit 5 - STB Auto |  |  |
|  |  |  |  |  |  |  |  | Bit 6 - Bypass |  |  |
|  | Votronic Solar | ID | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|  | Info Frame | 20 | 01 | FF | 01 | FF | FF | FF | FF | FF |
|  |  |  | LSB | MSB | LSB | MSB | BIT 0-1 |  |  |  |
|  |  |  | Solar Panel Voltage * 0.01 V Bit |  | Solar Panel Current * 0.1 A Bit |  | 00 - I |  |  |  |
|  |  |  | Range 0- 8191 Bit |  | Range 0- 4095 Bit |  | 01 - U1 |  |  |  |
|  |  |  |  |  |  |  | 10 - U2 |  |  |  |
|  |  |  |  |  |  |  | 11 - U3 |  |  |  |
|  |  |  |  |  |  |  | Bit 2 On/off |  |  |  |
|  |  |  |  |  |  |  | Bit 3 red. Power |  |  |  |
|  |  |  |  |  |  |  | Bit 4 Fuse Error |  |  |  |
|  |  |  |  |  |  |  | Bit 5 - AES |  |  |  |
|  |  |  |  |  |  |  | Bit 6 - MPTT ? |  |  |  |
|  | Votronic Booster | ID | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|  | Control Frame | 18 | 01 | FF | 01 | FF | FF | FF | FF | FF |
|  |  |  | Bit 2 - on/off |  |  |  |  |  |  |  |
|  | Info Frame | 19 | FF | FF | FF | FF | FF | FF | FF | FF |
|  |  |  | LSB | MSB | Bit 0 - PWR o lim | BIT 0-1 |  |  |  |  |
|  |  |  | Charging Current * 0.1 A Bit |  | Bit 1 - Red PWR | 00 - I |  |  |  |  |
|  |  |  | Range 0- 4095 Bit |  | Bit 2 - Error | 01 - U1 |  |  |  |  |
|  |  |  |  |  | Bit 3 - Bat1 active | 10 - U2 |  |  |  |  |
|  |  |  |  |  | Bit 4 - Rev. Charge | 11 - U3 |  |  |  |  |
|  |  |  |  |  | Bit 5 - Bypass |  |  |  |  |  |
|  |  |  |  |  | Bit 6 - Dev. act. |  |  |  |  |  |