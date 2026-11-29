# CI Alde

|  | Alde | ID | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
|  | Control Frame | 1A | X1 | 00 | 01 | FF | FF | FF | FF | FF |
|  |  |  |  |  |  | Bit 0-5 Zone 1 | Bit 0-5 Zone 2 | Bit 0 - Panel on |  |  |
|  |  |  |  |  |  | 00-32 > 5-30 C | 00-32 > 5-30 C | Bit 3-4 Water |  |  |
|  |  |  |  |  |  | 3B - below 5 C | 3B - below 5 C | 00 - off |  |  |
|  |  |  |  |  |  | 3C - above 32 C | 3C - above 32 C | 01 - Normal |  |  |
|  |  |  |  |  |  | 3D - Temp sens. | 3D - Temp sens. | 10 - Boost |  |  |
|  |  |  |  |  |  | 3E - unused | 3E - unused | 11 - Auto |  |  |
|  |  |  |  |  |  | 3F Invalid | 3F Invalid | Bit 6 - AC Auto |  |  |
|  |  |  |  |  |  | Bit 6 Gas on | Bit 6-7 -epower |  |  |  |
|  |  |  |  |  |  | Bit 7 Gas pro | 0 - off |  |  |  |
|  |  |  |  |  |  |  | 1-3 - 1-3 KW |  |  |  |
|  | Info Frame | 1B | X1 | 00 | 01 | FF | FF | FF | FF | FF |
|  |  |  | Temp Zone 1 | Temp Zone 2 | Temp Outddor | Bit 0-5 Zone 1 | Bit 0-5 Zone 2 | Bit 0 - Panel on |  |  |
|  |  |  | 00-FA > -42-83 | 00-FA > -42-83 | 00-FA > -42-83 | 00-32 > 5-30 C | 00-32 > 5-30 C | Bit 1 - Pan.Bus. |  |  |
|  |  |  | FB - below -42 | FB - below -42 | FB - below -42 | 3B - below 5 C | 3B - below 5 C | Bit 2 - Error |  |  |
|  |  |  | FC - over 83 | FC - over 83 | FC - over 83 | 3C - above 32 C | 3C - above 32 C | Bit 3-4 Water |  |  |
|  |  |  | FD - no tmp sen | FD - no tmp sen | FD - no tmp sen | 3D - Temp sens. | 3D - Temp sens. | 00 - off |  |  |
|  |  |  | FE - not used | FE - not used | FE - not used | 3E - unused | 3E - unused | 01 - Normal |  |  |
|  |  |  | FF - Invalid | FF - Invalid | FF - Invalid | 3F Invalid | 3F Invalid | 10 - Boost |  |  |
|  |  |  |  |  |  | Bit 6 Gas on | Bit 6-7 -epower | 11 - Auto |  |  |
|  |  |  |  |  |  | Bit 7 Gas pro | 0 - off | Bit 5 - AC in |  |  |
|  |  |  |  |  |  |  | 1-3 - 1-3 KW | Bit 6 - AC Auto |  |  |
|  |  |  |  |  |  |  |  | Bit 7 - pump run |  |  |