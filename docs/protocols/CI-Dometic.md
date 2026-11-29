# CI Dometic

|  | Dometic Fridge | ID | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
|  | Control Frame | 0B | X1 | 00 | 01 | FF | FF | FF | FF | FF |
|  |  |  | x0 - off | x8 - cool 1 | x0 - door heat. off | Clock Hour BCD | Clock min BCD |  |  |  |
|  |  |  | x1 - auto | x4- Cool 2 | x1 - door heat. on |  |  |  |  |  |
|  |  |  | x3 - gas | xC - Cool 3 |  |  |  |  |  |  |
|  |  |  | x5 - 12v | x2 - cool 4 |  |  |  |  |  |  |
|  |  |  | x7 - 230V | xA - cool 5 |  |  |  |  |  |  |
|  | Info Frame | 0C | X1 | 00 | 01 | FF | FF | FF |  |  |
|  |  |  | x0 - off | x8 - cool 1 | x0 - door heat. off | Error Code | Temp/Door State | FAN State |  |  |
|  |  |  | x1 - auto | x4- Cool 2 | x1 - door heat. on | in Progress | In Progress |  |  |  |
|  |  |  | x3 - gas | xC - Cool 3 |  |  |  |  |  |  |
|  |  |  | x5 - 12v | x2 - cool 4 |  |  |  |  |  |  |
|  |  |  | x7 - 230V | xA - cool 5 |  |  |  |  |  |  |
|  | Dometic Inverter | ID | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|  | Control Frame | 1C | 01 | FF | 01 | FF | FF | FF | FF | FF |
|  |  |  | 01 - OVP set | Value 0-65635 | 00 - off |  |  |  |  |  |
|  |  |  | 02 - OVP rec |  | 01 - on |  |  |  |  |  |
|  |  |  | 03 - UVP set |  |  |  |  |  |  |  |
|  |  |  | 04 - UVP rec |  |  |  |  |  |  |  |
|  |  |  | 05 - UV Alarm |  |  |  |  |  |  |  |
|  |  |  | 06 - OP Volt |  |  |  |  |  |  |  |
|  |  |  | 07 - RS232 Bd |  |  |  |  |  |  |  |
|  |  |  | 08 - OP FRQ |  |  |  |  |  |  |  |
|  |  |  | 10 - SHT retry |  |  |  |  |  |  |  |
|  | Info Frame | 1D | 00 | 00 | 01 | FF | FF | FF |  |  |
|  |  |  | Input Volt * 0.01 | Output Ampere | Workload % | Bit 0 - UVP | Bit 0 - on/off |  |  |  |
|  |  |  | Value 0-65635 | 0-255 | 0-255 | Bit 1 - OVP | Bit 1 - Grid OK |  |  |  |
|  |  |  |  |  |  | Bit 2 - OLP | Bit 2 - LIN Error |  |  |  |
|  |  |  |  |  |  | Bit 3 - FLP | Bit 3 - Set Error |  |  |  |
|  |  |  |  |  |  | Bit 4 - OTP | Bit 4 - OTP |  |  |  |
|  |  |  |  |  |  | Bit 5 - Bat low |  |  |  |  |
|  |  |  |  |  |  | Bit 6 - Bat high | Bit 6 - Bypass |  |  |  |
|  |  |  |  |  |  | Bit 7 - Outp. high | Bit 7 - Grid Sync |  |  |  |
|  | Dometic Clima | ID | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|  | Control Frame | 08 | 01 | FF | 01 | FF | FF | FF | FF | FF |
|  |  |  | Bit 0-2 Mode | Bit 0 - ext. light | Timer on 10 min | Timer off 10 min | Bit 0-3 Timer | Bit 0-2 | Bit 0 - Heater on | Bit 1 - mains fail |
|  |  |  | 0 - Auto | Bit 1-3 Fan spd. | per Bit | per Bit | res Timer on | internal light | Bit 1 - Comp. on | Bit 2 - Temp Erorr |
|  |  |  | 1 - Cool | 0 - low |  |  | 10 min per Bit | 0 - off | Bit 2-7 int Temp |  |
|  |  |  | 2 - dehumdition | 1- med |  |  | Bit 4-7 Timer | 1 - 50% |  |  |
|  |  |  | 3 - heat | 2 - high |  |  | res Timer off | 2 - 100 % |  |  |
|  |  |  | 4 - Vent | 3 - turbo |  |  | 10 min per Bit | Bit 3 Heat. avail |  |  |
|  |  |  | Bit 3 - sleep | 4 - auto |  |  |  | Bit 4 Light avail |  |  |
|  |  |  | Bit 4 - timer off | Bit 4-7 Temp. |  |  |  |  |  |  |
|  |  |  | Bit 5 - timer on | Bit + 16 Grad |  |  |  |  |  |  |
|  |  |  | Bit 7 Power | 0x - 16 Grad |  |  |  |  |  |  |
|  |  |  |  | Fx - 31 °C |  |  |  |  |  |  |
|  | Info Frame | 17 | 00 | 00 | 01 | FF | FF | FF |  |  |
|  |  |  | Bit 0-2 Mode | Bit 0 - ext. light | Timer on 10 min | Timer off 10 min | Bit 0-3 Timer | Bit 0-2 |  |  |
|  |  |  | 0 - Auto | Bit 1-3 Fan spd. | per Bit | per Bit | res Timer on | internal light |  |  |
|  |  |  | 1 - Cool | 0 - low |  |  | 10 min per Bit | 0 - off |  |  |
|  |  |  | 2 - dehumdition | 1- med |  |  | Bit 4-7 Timer | 1 - 50% |  |  |
|  |  |  | 3 - heat | 2 - high |  |  | res Timer off | 2 - 100 % |  |  |
|  |  |  | 4 - Vent | 3 - turbo |  |  | 10 min per Bit |  |  |  |
|  |  |  | Bit 3 - sleep | 4 - auto |  |  |  |  |  |  |
|  |  |  | Bit 4 - timer off | Bit 4-7 Temp. |  |  |  |  |  |  |
|  |  |  | Bit 5 - timer on | Bit + 16 Grad |  |  |  |  |  |  |
|  |  |  | Bit 7 Power | 0x - 16 Grad |  |  |  |  |  |  |
|  | Dometic Solar | ID | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|  | Info Frame | 20 | 01 | FF | 01 | FF | FF | FF | FF | FF |
|  |  |  | LSB | MSB | LSB | MSB | BIT 0-1 |  |  |  |
|  |  |  | Solar Panel Voltage * 0.01 V Bit |  | Solar Panel Current * 0.1 A Bit |  | 00 - MPTT/Bulk |  |  |  |
|  |  |  | Range 0- 8191 Bit |  | Range 0- 8191 Bit |  | 01 - Absorb |  |  |  |
|  |  |  |  |  |  |  | 10 - Floar |  |  |  |
|  |  |  |  |  |  |  | 11 - Desulfation |  |  |  |
|  |  |  |  |  |  |  | Bit 2 On/off |  |  |  |
|  |  |  |  |  |  |  | Bit 3 red. Power |  |  |  |
|  |  |  |  |  |  |  | Bit 4 Fuse Error |  |  |  |
|  |  |  |  |  |  |  | Bit 6 - MPTT ? |  |  |  |
|  | Dometic Charger | ID | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|  | Control Frame | 1 - 15 / 2 - 18 | 01 | FF | 01 | FF | FF | FF | FF | FF |
|  |  |  | Charg.Volt * 0.5 | LSB | MSB | Bit 1 Silent Mode |  |  |  |  |
|  |  |  | 0-255 | Solar Panel Voltage * 0.001 V Bit |  |  |  |  |  |  |
|  |  |  | 12-16V | Range 0- 50000 Bit |  |  |  |  |  |  |
|  | Info Frame | 1 - 16 / 2 - 19 | 00 | 00 | FF | FF | FF | FF |  |  |
|  |  |  | Output Ampere | Bit 0 - Silent Mod. |  |  |  |  |  |  |
|  |  |  | 0-50.8A | Bit 1 - Red. Pow. |  |  |  |  |  |  |
|  |  |  | 255 - Error | Bit 2 - Error |  |  |  |  |  |  |
|  |  |  | 0-255 * 0.2A | Bit 3 - Chg act. |  |  |  |  |  |  |