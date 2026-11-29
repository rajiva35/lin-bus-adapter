# CI Thetford

|  | Thetfort | ID | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
|  | Control Frame | 0B | X1 | 00 | 01 | FF | FF | FF | FF | FF |
|  |  |  | x0 - off | x0 - cool 1 | x0 - door heat. off |  |  |  |  |  |
|  |  |  | x1 - auto | x1- Cool 2 | x1 - door heat. on |  |  |  |  |  |
|  |  |  | x3 - gas | x2 - Cool 3 |  |  |  |  |  |  |
|  |  |  | x5 - 12v | x3 - cool 4 |  |  |  |  |  |  |
|  |  |  | x7 - 230V | x4 - cool 5 |  |  |  |  |  |  |
|  |  |  | x9 - auto night | 0x - freeze 1 |  |  |  |  |  |  |
|  |  |  | xB - gas night | 1x - freeze 2 |  |  |  |  |  |  |
|  |  |  | xD - 12V night | 2x - freeze 3 |  |  |  |  |  |  |
|  |  |  | xF - 230v night | 3x - freeze 4 |  |  |  |  |  |  |
|  |  |  |  | 4x - freeze 5 |  |  |  |  |  |  |
|  | Info Frame | 0C | X1 | 00 | 01 | FF | FF | FF |  |  |
|  |  |  | x0 - off | x0 - cool 1 | x0 - door heat. off | Error Code | AC Volt | DC Volt * 0.1 |  |  |
|  |  |  | x1 - auto | x1- Cool 2 | x1 - door heat. on | see below |  |  |  |  |
|  |  |  | x3 - gas | x2 - Cool 3 |  |  |  |  |  |  |
|  |  |  | x5 - 12v | x3 - cool 4 |  |  |  |  |  |  |
|  |  |  | x7 - 230V | x4 - cool 5 |  |  |  |  |  |  |
|  |  |  | x9 - auto night | 0x - freeze 1 |  |  |  |  |  |  |
|  |  |  | xB - gas night | 1x - freeze 2 |  |  |  |  |  |  |
|  |  |  | xD - 12V night | 2x - freeze 3 |  |  |  |  |  |  |
|  |  |  | xF - 230v night | 3x - freeze 4 |  |  |  |  |  |  |
|  |  |  |  | 4x - freeze 5 |  |  |  |  |  |  |
|  | Errorcode All | 00 | No Error |  | Errorcode Comp. | 14 | Fan Cabinet defect |  |  |  |
|  |  | 01 | Gas On when not exp. |  |  | 15 | Fan condensor defect |  |  |  |
|  |  | 02 | Inc. Feedback BCM |  |  | 17 | Fan Freezer defect |  |  |  |
|  |  | 03 | Gas Lockout |  |  | 19 | 2-way-valve defect |  |  |  |
|  |  | 04 | DC Heater fail |  |  | 20 | Thermistor cabinet defect |  |  |  |
|  |  | 05 | DC On when not exp. |  |  | 21 | Thermistor freezer defect |  |  |  |
|  |  | 06 | DC Volt out of range |  |  | 22 | Thermistor ambient defect |  |  |  |
|  |  | 07 | No D+ Signal |  |  | 23 | CI Error |  |  |  |
|  |  | 08 | AC Heater Fail |  |  | 25 | Voltage out of range |  |  |  |
|  |  | 09 | AC on when not exp. |  |  | 26 | Defrost Heater defect |  |  |  |
|  |  | 10 | AC Volt out range |  |  | 27 | Thermal overload comp. |  |  |  |
|  |  | 11 | Auto Mode, no power avail |  |  |  |  |  |  |  |
|  |  | 12 | No Comm |  |  |  |  |  |  |  |
|  |  | 13 | No Thermistor |  |  |  |  |  |  |  |