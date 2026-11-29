# CI Büttner

|  | Büttner Inverter | ID | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
|  | Control Frame | 1C | 01 | FF | 01 | FF | FF | FF | FF | FF |
|  |  |  |  |  |  | Bit 0 - on/off |  |  |  |  |
|  |  |  |  |  |  | Bit 1 - Man./Auto |  |  |  |  |
|  | Info Frame | 1D | FF | FF | FF | FF | FF | FF | FF | FF |
|  |  |  |  |  |  | Workload % | Bit 2 - OVP | Bit 0 - on/off |  |  |
|  |  |  |  |  |  | 0-255 | Bit 5 - Bat low | Bit 2 - Bussy |  |  |
|  |  |  |  |  |  |  | Bit 7 - Outp. high | Bit 4 - Auto. |  |  |
|  |  |  |  |  |  |  |  | Bit 5 - STB Auto |  |  |
|  |  |  |  |  |  |  |  | Bit 6 - Bypass |  |  |
|  | Büttner Solar | ID | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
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