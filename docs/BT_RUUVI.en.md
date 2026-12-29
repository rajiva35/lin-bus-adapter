# BT device `ruuvi`: Ruuvi sensors

[🇩🇪 Deutsch](BT_RUUVI.md) | [🇬🇧 English](BT_RUUVI.en.md)

The BT device `ruuvi` reads the advertisements of up to **8 Ruuvi sensors** (RuuviTag) **passively**: it builds no connection, occupies no connection slot and sends nothing. It runs in every role
and next to all other devices ([BT_DEVICES.en.md](BT_DEVICES.en.md)). The measured values are available in MQTT and over RS485.

| | |
|---|---|
| Identifier | `ruuvi` |
| Kind | passive (no connection slot) |
| Switch | `dev.ruuvi` |
| MACs | `ruuvi.mac`: one to eight MAC addresses, separated by commas |
| MQTT | `<base>/bt/ruuvi/<slot>/…` |
| RS485 | **`Ca`**, address **1** (data only) |
| Data formats | 5 (RAWv2, current sensors) and 3 (RAWv1, older firmware); other formats are ignored |

## 1. Switching on

```
bt scan                                     find the MAC of the sensor (often without a name; according to Ruuvi's naming the last two MAC bytes match the name "Ruuvi XXXX" in the Ruuvi app)
cfg set ruuvi.mac D4:1F:AA:A9:D1:FE         one sensor
cfg set ruuvi.mac D4:1F:AA:A9:D1:FE,C1:22:33:44:55:66      several sensors
cfg set dev.ruuvi on
cfg save
reboot
```

`bt list ruuvi` shows for each sensor whether an advertisement has been received and how long ago. Passive listening needs no connection and does not disturb other access to the sensor (for example the Ruuvi app).

**Slots:** The **order** in `ruuvi.mac` determines the slot 1..8 under which a sensor appears in MQTT, Home Assistant and RS485 (the first is slot 1). Therefore **append** new sensors at the end; if you change the
order you swap the slots (and with them the histories in Home Assistant). Removing a sensor from the middle moves the following ones forward.

## 2. Values

For each sensor (slot `<n>`) the device publishes under **`<base>/bt/ruuvi/<n>/…`** (retained, valid values only; numbers with a dot):

| Topic | Value | Unit |
|---|---|---|
| `temperature` | temperature, two decimals | °C |
| `humidity` | relative humidity, two decimals | % |
| `pressure` | air pressure, one decimal | hPa |
| `battery_voltage` | battery voltage, three decimals | V |
| `movement_counter` | movement counter (wraps around), format 5 only | – |
| `acceleration_x`, `acceleration_y`, `acceleration_z` | acceleration | mG |
| `tx_power` | transmit power of the sensor, format 5 only | dBm |
| `measurement_sequence` | measurement sequence number, format 5 only | – |
| `rssi` | signal strength at the adapter | dBm |
| `bus_fault` | `ON`/`OFF`: this sensor is faulty (section 4) | – |

* **Throttling:** The sensors transmit about every second. Per sensor **at most every `ruuvi.interval` seconds** (default 10 s, adjustable 1..3600, takes effect after reboot: `cfg set ruuvi.interval 30`) new values go to MQTT, and only if a new advertisement has arrived since. After (re)connecting to the broker the
  last values are sent again immediately, one sensor after the other.
* **Unavailable values** (the sensor reports them as "invalid", for example on a measurement error) are not published. Format 3 has no transmit power, no movement counter and no sequence number.
* `bus_fault` per sensor is only sent on change (and after every connect).

### Home Assistant

For each occupied slot **its own device "Ruuvi XXXX"** appears (XXXX = the last two bytes of the MAC, as Ruuvi names its devices itself), linked to the adapter and with the Bluetooth address as a connection. It has
ten entities: **Temperature**, **Humidity**, **Pressure**, **Battery** (diagnostic), **Signal strength** (diagnostic), **Movement counter** (diagnostic), **Acceleration X/Y/Z** (in mG, with an arrow icon per axis) and the
binary sensor **Bus fault** (problem, diagnostic). The device shows the version of the Ruuvi driver in the adapter as firmware. Transmit power and sequence number exist only in MQTT and RS485. Home Assistant does
not show sensors with a unit in the logbook ("Activity"); for Ruuvi only **Bus fault** appears there when it changes. A sensor that delivers no values for 120 s becomes "unavailable" in Home Assistant. Unoccupied slots are removed (empty retained message).

## 3. RS485 (`Ca`, address 1)

The device has no settings, hence `Ca` ([RS485.en.md](RS485.en.md), section "CA and Ca"): writing is rejected with `0x01`. The function is **`0x10 + slot · 16 + field`** with slot 0..7 (sensor 1..8) and
the field from the table. The answer has the frame `00 01 <function> <length> <data> 0D`; all numbers are MSB first. A missing value ("not available") is the largest (unsigned) or smallest
(signed) value: `0x8000` for 16 bit signed, `0xFFFF` for 16 bit unsigned, `0xFF` for 8 bit unsigned, `0x80` for 8 bit signed.

| Field | Length | Content | Unit |
|---|---|---|---|
| `0` | 21 | **all values** (layout below) | |
| `1` | 2 | temperature, int16 | 0.01 °C |
| `2` | 2 | humidity, uint16 | 0.01 % |
| `3` | 2 | air pressure, uint16 | 0.1 hPa |
| `4` | 2 | battery voltage, uint16 | mV |
| `5` | 1 | movement counter, uint8 | |
| `6` | 1 | signal strength, int8 | dBm |
| `7` | 2 | age: seconds since the last advertisement, uint16 (at most 65534) | s |
| `8` | 6 | acceleration X, Y, Z, each int16 | mG |
| `9` | 1 | transmit power, int8 | dBm |
| `10` | 2 | sequence number, uint16 | |

**Field 0** delivers everything at once (21 bytes): temperature (2), humidity (2), pressure (2), battery (2), acceleration X, Y, Z (6), movement counter (1), sequence number (2), transmit power (1), signal strength (1), age (2).

Errors: `0x0F`: no advertisement has been received from this sensor yet, `0x0E`: the slot is not occupied or the field unknown. Address 0 ([RS485.en.md](RS485.en.md)): function 0 = bit 1 set while the device runs, function 1 = bit 1
set on a BT bus fault. The **meta functions** of the device: `0x01` online = at least one sensor has delivered data and is still responding, `0x02` bus fault = at least one sensor is faulty.

Examples (sensor 1 with temperature 24.30 °C, 53.49 %, 1000.4 hPa):

| Request | Meaning | Answer |
|---|---|---|
| `#:Ca69888#` | sensor 1, temperature (`0x11`) | `00 01 11 02 09 7E 0D` |
| `#:Ca69632#` | sensor 1, all values (`0x10`) | `00 01 10 15 09 7E 14 E5 27 14 …  0D` |
| `#:Ca71424#` | sensor 1, age (`0x17`) | `00 01 17 02 00 06 0D` (6 s) |
| `#:Ca73984#` | sensor 2, temperature (`0x21`) | `0F 01 21 00 1B` (nothing received yet) |

## 4. Bus fault

A sensor counts as **faulty** if **no valid advertisement** came from it for **30 s**, counted from the start while none has come yet. A valid packet clears the fault. Packets that cannot be decoded
(other formats, scan responses without measured values) do not count as a sign of life. There is `<base>/bt/ruuvi/<n>/bus_fault` per sensor. The BT bus fault of the device (`<base>/bt/ruuvi/bus_fault`, `<base>/bt/bus_fault` overall, RS485 `CL1`) is the OR of all sensors: **an empty battery or a sensor out of range keeps the fault and thereby the LED permanently on.** If you do not want that, enter only
sensors that are always reachable.

## 5. Limits

* Far-away sensors or many sensors nearby can lose individual advertisements; that is harmless as long as at least one arrives every 30 s.
* The scan shares the radio with Wi-Fi; it is therefore not open all the time ([BT_DEVICES.en.md](BT_DEVICES.en.md), section 3).
* Source of the data formats: Ruuvi Innovations, docs.ruuvi.com ("Data format 5 (RAWv2)", "Data format 3 (RAWv1)").
