# BT devices (Bluetooth Low Energy)

[🇩🇪 Deutsch](BT_DEVICES.md) | [🇬🇧 English](BT_DEVICES.en.md)

BT devices are the **third device category** next to the [master devices](MASTER_DEVICES.en.md) and the [slave devices](SLAVE_DEVICES.en.md). They are **not on the LIN bus** but talk to
devices over Bluetooth Low Energy (BLE): either with a connection (for example a cooling appliance with a Bluetooth interface) or passively, by only listening to the advertisements of
sensors. They run **in every role** (master or slave), also next to the one slave device, and **several BT devices may run at the same time**.

| | Master device | Slave device | BT device |
|---|---|---|---|
| Connection | LIN bus, adapter is master | LIN bus, adapter is slave or observer | Bluetooth Low Energy |
| Role | master only | slave only | **both** |
| At the same time | several (if they fit together) | at most one | **several** (limits see section 3) |
| Switch | `dev.<id>` | `dev.<id>` | `dev.<id>` and `<id>.mac` |
| MQTT | `<base>/master/<id>/…` | `<base>/slave/<id>/…` | `<base>/bt/<id>/…` |
| RS485 | `CM` | `CS` | `CA` (with commands) and `Ca` (data only) |
| Bus fault | `<base>/master/<id>/lin/bus_fault` | `<base>/slave/<id>/lin/bus_fault` | `<base>/bt/<id>/bus_fault` |

`bt list` shows which BT devices the firmware knows. Each device has its own chapter with its values, functions and settings:

| Device | Identifier | Kind | RS485 | Chapter |
|---|---|---|---|---|
| Ruuvi sensors (up to 8) | `ruuvi` | passive | `Ca` 1 | [BT_RUUVI.en.md](BT_RUUVI.en.md) |
| Tire pressure sensors (up to 8) | `tpms` | passive | `Ca` 2 | [BT_TPMS.en.md](BT_TPMS.en.md) |
| Victron devices (up to 8) | `victron` | passive | `Ca` 3 | [BT_VICTRON.en.md](BT_VICTRON.en.md) |
| Rotarex DIMES / SRG WAVE (up to 8) | `dimes` | passive | `Ca` 4 | [BT_GAS.en.md](BT_GAS.en.md) |
| Mopeka Pro (up to 8) | `mopeka` | passive | `Ca` 5 | [BT_GAS.en.md](BT_GAS.en.md) |
| Mopeka Standard (up to 8) | `mopeka_std` | passive | `Ca` 6 | [BT_GAS.en.md](BT_GAS.en.md) |
| Senso4s bottle scales (up to 8) | `senso4s` | passive | `Ca` 7 | [BT_GAS.en.md](BT_GAS.en.md) |
| Govee thermometers (up to 8) | `govee` | no connection, active scan | `Ca` 8 | [BT_GOVEE.en.md](BT_GOVEE.en.md) |
| Truma LevelControl (up to 8) | `truma_lc` | short connection per measurement, one slot together | `Ca` 9 | [BT_GAS.en.md](BT_GAS.en.md) |
| Truma Cooler C44 | `cooler_c44` | connected | `CA` 1 | [BT_COOLER.en.md](BT_COOLER.en.md) |
| Truma Cooler C69, C96 | `cooler_c69` | connected | `CA` 2 | [BT_COOLER.en.md](BT_COOLER.en.md) |
| Dometic FreshJet FJX4, FJX7, FJZ7 | `freshjet` | connected | `CA` 3 | [BT_FRESHJET.en.md](BT_FRESHJET.en.md) |

## 1. Switching a BT device on

A BT device needs the **MAC address** of the device it is to talk to (`AA:BB:CC:DD:EE:FF`). The order matters: without a valid MAC, `cfg set dev.<id> on` is refused.

1. **Find the MAC:** `bt scan` searches 8 s for BLE devices nearby (`bt scan 20` longer, 1..30 s) and shows MAC, signal strength, name and whether the device is connectable. Addresses that are already assigned to a device (`<id>.mac`) carry the note `configured: ruuvi 1` (device and slot, with `(dev.ruuvi off)` added when the device is switched off): devices without a note are new.
   A device that is currently connected elsewhere (for example to a phone app) **does not advertise** and therefore does not show up: disconnect the app first. The strongest signal is on top.
2. **Set the MAC:** `cfg set <id>.mac AA:BB:CC:DD:EE:FF`
3. **Switch on:** `cfg set dev.<id> on`, then `cfg save` and `reboot`.
4. **Check:** `bt list <id>` shows the state and, per MAC, whether the device has advertised, whether the connection is up and when the next attempt comes.

The Bluetooth stack starts **only** when a BT device is active or `bt scan` is used, and then runs until the next reboot. If you use no BT devices you pay nothing at run time.

## 2. Kinds

| Kind | What it does | Connection slot |
|---|---|---|
| **connecting** | builds a GATT connection to the device, polls it and sends commands | yes, one per MAC |
| **passive** | only listens to the advertisements of the device, nothing is sent | no |

The **BT host** behind all devices takes care of scanning, connecting and reconnecting; the devices only receive finished events.

* The scan runs **passively and continuously**. Advertisements of devices that belong to no active BT device are discarded.
* Connections are built **one after another** (only one attempt at a time), and **only if the device advertised shortly before** (at most 20 s). A missing device therefore does not slow down the scan
  of the others, and a device that is already connected to someone else and does not advertise is not bombarded.
* After a failure or lost connection the host waits 2 s, then 4, 8, 16, 32 and at most 60 s. A connection that lasted at least 10 s resets the wait.
* If a connection attempt gets no answer after 20 s it is aborted.

## 3. When do BT devices get in each other's way?

Almost never. There are only three limits:

1. **A MAC belongs to exactly one device.** `cfg set <id>.mac …` refuses a MAC that another BT device already has.
2. **Connection slots.** Each MAC of a connecting device occupies one simultaneous connection. How many there are is set by `LBA_BT_MAX_CONN` (default 3, at most what the stack holds,
   `CONFIG_BT_NIMBLE_MAX_CONNECTIONS` in `sdkconfig.defaults`). `cfg set dev.<id> on` is refused if the slots do not suffice; at start a device without a free slot does not run (warning in the log,
   `bt list`: "no free connection slot"). Passive devices need no slot and are unlimited (only by RAM).
3. **The radio** is shared by Bluetooth and Wi-Fi; the scan is therefore deliberately not open all the time (60 ms every 100 ms).

BT devices disturb **neither master nor slave devices**: there is no conflict like two master devices on the same line, and the one-device rule of the slave devices does not apply to BT devices.
Switching on a BT device never switches off another device, and vice versa.

## 4. Configuration

| Key | Type | Meaning |
|---|---|---|
| `dev.<id>` | on/off | BT device on/off, in every role (takes effect after `reboot`) |
| `<id>.mac` | text | MAC address of the device. Devices that serve several identical devices (for example several sensors) take several MACs, separated by commas (at most 8); how many is stated with the device |
| `<id>.<name>` | number | Setting of a device (takes effect after `reboot`), for example `ruuvi.interval` (seconds between new values per sensor, 1..3600, default 10); `bt list <id>` shows it with the current value |

`cfg set` checks: MAC format (upper or lower case), no MAC twice (also not within a list), no more MACs than the device takes, no MAC that another BT device has, a valid MAC before
switching on, not clearing a MAC while the device is switched on, and the connection slots. Further settings of a device are described with the device.

## 5. Console `bt`

```
bt                     all BT devices (like bt list)
bt list                all BT devices: kind, RS485 address, MAC, state
bt list <id>           one device, plus per MAC: connection, signal, last advertisement
bt scan [seconds]      search for BLE devices nearby (default 8 s, 1..30)
```

**Memory of the Bluetooth stack:** it uses about 38 KB of heap (measured with passive listening). The buffers in `sdkconfig.defaults` are reduced for passive listening (Ruuvi): NimBLE MSYS_1 8 and MSYS_2 12 blocks, advertising-report flow control 50, duplicate cache 20. At log level `debug`, `status` shows the smallest free count since start for each NimBLE buffer (`NimBLE msys_2: smallest free count 11 of 12`). If it stays below half of the blocks, raise the value in `sdkconfig.defaults` again. **Devices with a connection (cooler) need more: measure again for them.**

`cfg list` marks BT devices behind the switch: `(BT device, passive: reads advertisements)` or `(BT device, connects)`; `status` shows a line `Bluetooth: …` with the state of the stack, the active devices and the connection slots in use.

States in `bt list`: `off` · `active` · `active, off after reboot` · `on, active after reboot` · `on, not started (no MAC address: set <id>.mac)` ·
`on, not started (no free connection slot, limit N)`. Connection states per MAC: `listening` (passive), `waiting for the device to advertise`, `connecting`, `connected`,
`retry in N s`. The command works in both roles. If Bluetooth is not part of the build (`LBA_BT_ENABLE` off) there are no BT keys and `bt` says so.

## 6. MQTT

Each active BT device with an MQTT interface lives under **`<base>/bt/<id>/…`** (in Home Assistant as its own device `<node_id>_<id>`, linked to the adapter). The rules are those of the
master area ([MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md), section 10): commands on `…/set`, not retained, values only on change, complete after every reconnect. In addition:

| Topic | Content |
|---|---|
| `<base>/bt/<id>/bus_fault` | `ON`/`OFF`, retained, only on change: BT bus fault of **this** device (see section 7). Diagnostic entity in Home Assistant |
| `<base>/bt/bus_fault` | `ON`/`OFF`, retained: **global** BT bus fault (at least one BT device). Only present while a BT device runs. HA entity "BT bus fault" on the adapter device; it is removed when no BT device runs any more |

This holds in **every role**, also in slave operation with `inetbox`: there a second MQTT instance only handles the BT devices, the adapter itself (status, adapter discovery, Truma topics) stays with the
Truma bridge. Home Assistant entities of inactive BT devices are removed.

Values of several sensors go out one after the other: Ruuvi, TPMS, Govee and the gas sensors deliver the readings of one sensor per query (in turn), and the next device only gets its turn once the MQTT client has accepted everything so far. With many sensors it therefore takes a little longer after connecting until all values are current.

## 7. BT bus fault and LED

Like every bus participant, each BT device has its **own fault flag**:

* It is set when **no valid data record came from the device for 30 s**, counted from the start while none has come yet. A valid data record clears it. For connecting devices this means:
  no answer to the polls, for passive ones: no advertisement. A switched-off, far-away or (for connecting devices with only one connection) elsewhere connected device keeps the fault
  and therefore the LED permanently on.
* If the Bluetooth stack cannot start, all BT devices report a fault after 30 s.

| Value | Where | Meaning |
|---|---|---|
| per device | MQTT `<base>/bt/<id>/bus_fault`, RS485 function `0x02` of the device | this device only |
| BT overall | MQTT `<base>/bt/bus_fault` | at least one BT device reports a fault |
| LIN overall | MQTT `<base>/lin/bus_fault`, `lin status` | at least one LIN participant (LIN only, without BT) |
| **LED/fault pin**, RS485 `#:CL#` | | **LIN or BT**: the LED only shows that something is not OK |
| Source | RS485 `#:CL1#` and `CA`/`Ca` address 0 function 1 | which group or which device ([RS485.en.md](RS485.en.md)) |

## 8. RS485

BT devices have two commands ([RS485.en.md](RS485.en.md), section "CA and Ca"): **`CA`** for devices that **accept commands**, **`Ca`** for devices that **only deliver data** and have no settings. Each
command has its own address space 1..14 (without 13); the address of a device is fixed. Read answers have a frame with a length byte so that a device can deliver any amount of data
at once (for example all measured values of a sensor).

## 9. Build and memory

* `LBA_BT_ENABLE` (Kconfig "Bluetooth (BT devices)", default on): the NimBLE stack (BLE only, central and observer only, see `sdkconfig.defaults`) and the BT devices are part of the build.
  Without it the table stays empty, there are no BT keys, `bt` says "not part of this build". Also remove `CONFIG_BT_ENABLED` from `sdkconfig.defaults` for that.
* `LBA_BT_MAX_CONN` (default 3, 1..9): simultaneous connections, limited by `CONFIG_BT_NIMBLE_MAX_CONNECTIONS`.
* The stack costs flash and RAM, even if it never starts (flash and IRAM) or only when it starts (heap). If you do not need it, switch `LBA_BT_ENABLE` off.
* **IRAM:** The Bluetooth controller of the ESP32 uses a lot of IRAM; without countermeasures the linker overflows (`section '.iram0.text' will not fit in region 'iram0_0_seg'`). `sdkconfig.defaults` therefore
  switches off the IRAM optimizations of the Wi-Fi driver (`CONFIG_ESP_WIFI_IRAM_OPT`, `CONFIG_ESP_WIFI_RX_IRAM_OPT`; the adapter does not need the Wi-Fi throughput) and builds for size (`CONFIG_COMPILER_OPTIMIZATION_SIZE`).
  After every change to `sdkconfig.defaults` delete `sdkconfig` (`rm -f sdkconfig`, see [README.en.md](../README.en.md)). If that is not enough, add `CONFIG_FREERTOS_PLACE_FUNCTIONS_INTO_FLASH=y`.

## 10. Adding a BT device

The structure of a device (interface `BtDevice`, descriptor, table, tests) is in `main/bt_device.h`, `main/bt_registry.h` and `main/bt_devices.cpp`.
