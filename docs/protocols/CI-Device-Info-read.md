# CI Device Info read

|  |  | ID | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
|  | Master Request | 3C | 02 | 06 | B2 | 00 | 17 | 46 | 01 | 13 |
|  | Read by Indentifer |  | NAD | PCI | SID | Identifer | Suplier ID | Sublier ID | Function ID | Function ID |
|  | Product info |  |  |  |  | 00 | LSB | MSB | LSB | MSB |
|  | Serial |  |  |  |  | 01 |  |  |  |  |
|  | Firmware |  |  |  |  | 20 |  |  |  |  |
|  | Current Error |  |  |  |  | 23 |  |  |  |  |
|  | Slave Answer | 3D | 02 | 06 | F2 | 17 | 46 | 1 | 13 | 1 |
|  |  |  | NAD | PCI | RSID | Suplier ID | Sublier ID | Function ID | Function ID | Variant ID |
|  | Product Info |  |  |  |  | LSB | MSB | LSB | MSB |  |