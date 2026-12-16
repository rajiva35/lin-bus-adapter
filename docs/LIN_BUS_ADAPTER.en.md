# LIN Bus Adapter: Hardware, Interfaces and Roles

[🇩🇪 Deutsch](LIN_BUS_ADAPTER.md) | [🇬🇧 English](LIN_BUS_ADAPTER.en.md)

> ⚠️ **Private hobby project: building, installing and using it is entirely at your own risk and responsibility.** The LIN bus adapter is not a safety device.
> Please be sure to read the [disclaimer](#disclaimer) at the end of this page.

This document describes the assembly of the hardware adapter that connects an ESP32 via the LIN bus to LIN-capable devices and enables control via MQTT or RS485 in a
motorhome. The LIN bus adapter is part of the DIY smart camper control (<https://camper.biber-mania.eu/?control>), and the RS485 interface is used e.g. by this
self-built control. If you do not trust yourself to build it, feel free to contact me, for example via the [Telegram support group](<https://telegram.me/SmartCamperControl>), and we will find a solution.

The page also describes the interfaces and the two roles on the LIN bus. Individual topics have their own documents:

| Topic | Document |
|---|---|
| LIN master (frames, timing, checksum, break) | [LIN_MASTER.en.md](LIN_MASTER.en.md) |
| RS485 interface (command protocol) | [RS485.en.md](RS485.en.md) |
| USB debugger and runtime configuration (`cfg`) | [USB_DEBUGGER.en.md](USB_DEBUGGER.en.md) |
| Settings only available via `menuconfig` | [CONFIG.en.md](CONFIG.en.md) |
| MQTT interface (all devices, Home Assistant) | [MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md) |
| OTA update | [OTA.en.md](OTA.en.md) |

<br/>

<p style="text-align: left;">
  <img src="images/LIN-Bus-Adapter-PCB.png" style="width: 400; height: auto;" alt="LIN-Bus-Adapter PCB" />
</p>

## 1. Hardware assembly

### Required parts

| No. | Component | Model / note |
|---|---|---|
| 1 | PCB (incl. U3, IC1) | [Eco PCB](https://shop.biber-mania.eu/en/25/lin-bus-adapter-module-eco-pcb?sRef=GitHub) or [Pro PCB incl. U3 und IC1](https://shop.biber-mania.eu/en/26/lin-bus-adapter-modul-pro-pcb?sRef=GitHub) |
| 2 | ESP32 Mini | WROOM-32 (4MB), <https://link.amazon/B0egIELUL> \* |
| 3 | Small parts according to the assembly plan | e.g. [Reichelt shopping cart](https://www.reichelt.de/my/2403999) (with Pro PCB without IC1)|
| 4 | Cable | stranded wire ≥ 0.5 mm², different colours recommended |
| 5 | Fuse | 1 A blade fuse incl. holder, <https://link.amazon/B02iKM3Lj> \* |
| 6 | Optional: RS485 module | <https://link.amazon/B02buIWNw> \* |
| 7 | Optional: connection cable | RJ12 plug, 6-pin (Truma port), <https://link.amazon/B05qvsGRq> \* |

\* Links marked with \* are so-called affiliate links. If you buy a product through the link the author receives a small commission. The price stays the same for you,
and you can support the project this way.

### Assembly plan

![Assembly plan of the LIN bus adapter](images/LIN-Bus-Adapter.png)

| Part | Designation |
|---|---|
| U1 | ESP32 Mini |
| U2 | RS485 module |
| U3 | TJA1021 |
| IC1 | LM 340 MP-5.0 |
| T1 | BC547C |
| T2 | ZVP 2106 A |
| C1, C2, C4 | Z5U-2,5 100N |
| C3 | Z5U-5 470N |
| C5 | NPO-2,5 220P |
| D1 | P6KE 24CA |
| D2 | 1N 4148 |
| D3 | 1N 4007 |
| D4 | 1N 5817 |
| R1, R2 | METALL 100 |
| R3, R5, R6, R8 | METALL 10,0K |
| R4 | METALL 4,70K |
| R7 | METALL 1,00K |
| R9 (optional) | METALL 120 |
| LIN, Power, RS485 | CTB0509-6 |
| Pin header ESP | 2 × MPE 087-2-020 |
| Pin header RS485 | MPE 087-1-005 |
| Pin header RS485 | MPE 087-1-004 |
| Socket header RS485 | BKL 10120947 |
| Socket header RS485 | BKL 10120946 |
| Enclosure | GEH KS 28 |

### Connections for the user

The user only has **6 connections** on the box (three screw terminals with two poles each). All ESP32 pins are **hard-wired on the PCB and must not be changed**.
The pin description in section 3 is meant for internal use only and for the case that the ESP32 is operated on a different hardware board.

| Terminal | Pole | Signal |
|---|---|---|
| RS485 | 1 | B− |
| RS485 | 2 | A+ |
| POWER | 1 | +12 V (directly from the vehicle supply) |
| POWER | 2 | GND |
| LIN | 1 | GND |
| LIN | 2 | LIN |

The PCB also has (see the assembly plan):

- **"RS485" pin headers:** a 4-pin one (VCC, TXD, RXD, GND, pins 1 to 4) and an opposite 3-pin one. The optional RS485 module (U2) is plugged in here.
- **2 × 10-pin pin headers:** the ESP32 (U1) is plugged in here.
- **PAD1 to PAD3:** they provide the internal voltages (PAD1 = +5 V, PAD2 = GND, PAD3 = 3.3 V). They are currently not used.


---

### Hardware & Wiring Principles (Master Mode)

```
 Dometic Fridge ── LIN ── LIN-Bus-Adapter
```
The LIN bus adapter acts as the **sole** master on the LIN bus; no other master is permitted on the bus.

### Hardware & Wiring Principles (Slave Mode)

```
 Truma Heater ── LIN ── CP Plus (Master)
                  │
                  └── LIN-Bus-Adapter
```
The LIN bus adapter is connected in **parallel** to the LIN bus, just like an actual iNet Box. It does not replace anything, nor does it switch anything. There is no switching mechanism, and the connection between the CP Plus ↔ heater is never interrupted.
The example shows the iNet Box emulation (`inetbox`). An Alde observer is likewise connected in parallel to a bus but only listens (connections below, [CIBUS_ALDE.en.md](CIBUS_ALDE.en.md), section 7).


### LIN Bus adapter → RJ12 (Truma port)

<img src="./images/PIN.png" width="300" alt="RJ12 pin assignment">

| Cable | From | To |
|---|---|---|
| Orange | LBA => LIN | RJ12 **pin 3** |
| Blue | LBA => GND | RJ12 **pin 5** |


### LIN Bus adapter → RJ12 (Alde Yellow Connector - looking into socket)
```
┌─────────────────┐
│ 6  5  4  3  2  1│
└─────────────────┘
        │
        └───── Pin 4: LIN bus signal (10.5V idle) ← LBA => LIN
                                Power Supply GND  ← LBA => GND
```


### LIN Bus adapter → RJ12 (Alde Red Connector - looking into socket)
```
┌─────────────────┐
│ 6  5  4  3  2  1│
└─────────────────┘
     │  │     │
     │  │     └── Pin 2: LBA => GND
     │  └──────── Pin 4: LIN bus signal ← LBA => LIN (or alde.tap_pin with 2nd TJA1021 - RX-Only)
     └─────────── Pin 5: 12V supply (LBA => +12V)
```


### LIN Bus adapter → Tap-Pin Connection without 2nd TJA1021

<img src="./images/Tap-Pin.png" alt="Tap Pin Alternative">

| Part | Value |
|---|---|
| R11 | 10 kΩ |
| R10 | 22 kΩ |
| D5 | Z-Diode 3,3V |

---

## Safety notes

> ⚠️ **Never swap plus (+) and minus (−)** — this damages the LIN bus adapter immediately and permanently.

> ⚠️ **The LIN bus adapter needs 12 V directly from the vehicle supply** — no 5 V from the camper control

> ✅ **Make all connections first, then switch on the power.**

> ✅ **A 1 A fuse** in the 12 V positive line is recommended, as close to the battery as possible.

---

## Before the first power-on

- [ ] Plus and minus correctly polarized everywhere?
- [ ] No cable pinched or damaged?
- [ ] LIN RJ12 plug firmly inserted?
- [ ] Fuse inserted?

---

## 2. Hardware overview

* **ESP32-WROOM-32** (classic ESP32, `esp32dev`). The default pin assignment does **not** work with PSRAM modules (WROVER), because GPIO 16/17 are used
  for PSRAM there.
* **TJA1021 LIN transceiver** on a dedicated module. The circuit is tailored to this firmware: LIN (UART2), role switching (slave/master), RS485
  interface (UART1) and USB debugger (UART0) are combined on the module. The LIN transceiver needs **12 V directly from the vehicle supply**.
* **CS/SLP pin:** The ESP's CS pin (`LBA_LIN_CS_PIN`, default GPIO 4) drives pin **SLP_N** (pin 2) of the TJA1021. Active (high) wakes the transceiver,
  otherwise it sleeps. The pin applies in **both roles**: the master activates it before the bus check and then waits `LBA_LIN_CS_WAKE_MS` (default
  10 ms) for the transceiver. Look up the chip's wake-up time in the datasheet (the default is a conservative assumption). If the master is rejected (bus
  not free), the pin goes inactive again and the slave sets it itself.

## 3. Interfaces and pins

| Interface | UART | Default GPIO | Kconfig | Parameters |
|---|---|---|---|---|
| USB (console, debugger, logs) | UART0 | USB serial of the board | – | `CONFIG_ESP_CONSOLE_UART_BAUDRATE` |
| LIN (slave or master) | UART2 | TX 17, RX 16 | `LBA_LIN_TX_PIN` / `LBA_LIN_RX_PIN` | slave: fixed per device, e.g. 9600 baud, 8N2 ([SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md)); master: see [LIN_MASTER.en.md](LIN_MASTER.en.md) |
| RS485 | UART1 | TX 25, RX 26 | `LBA_RS485_TX_PIN` / `_RX_PIN` | 9600 baud, 8N1, half duplex, no DE/RE pin |
| Role switching | – | 27 | `LBA_ROLE_PIN` | high = master, high impedance = slave |
| CS/SLP of the LIN driver | – | 4 (`-1` = off) | `LBA_LIN_CS_PIN` (`_INVERTED`, `LBA_LIN_CS_WAKE_MS`) | both roles |
| Fault of the LIN driver (optional) | – | 2 (`-1` = off), inverted | `LBA_LIN_FAULT_PIN` (`_INVERTED`) | both roles (output, LED) |

**Fault pin (LED):** The default is **GPIO 2** (many ESP32 boards have the on-board LED there), **inverted**. The pin is an **output in both roles** and shows **any bus fault**, **LIN or BT**:
inverted means high = fault (the LED lights only while a fault is reported), without `_INVERTED` low = fault (on GPIO 2 the LED would then light at idle). With
`LBA_LIN_FAULT_PIN = -1` the indication is off. The firmware does not **read** the pin; a fault signal from hardware cannot be connected to this pin.

Every bus participant has its **own fault flag**, the adapter a **global value** as the OR of all flags. The global value goes off only when no participant reports a fault any more:

| Value | MQTT | Meaning |
|---|---|---|
| global LIN | `<base>/lin/bus_fault` | at least one **LIN** participant reports a fault (without BT); like `lin status` |
| global BT | `<base>/bt/bus_fault` | at least one BT device reports a fault ([BT_DEVICES.en.md](BT_DEVICES.en.md)); only present while a BT device runs |
| **LED/fault pin**, RS485 `#:CL#` | – | **LIN or BT**; the source is told by `#:CL1#` ([RS485.en.md](RS485.en.md)) |
| master device | `<base>/master/<id>/lin/bus_fault` | this device only (e.g. `dom_rc10`), diagnostic entity in Home Assistant |
| slave device `inetbox` | `<base>/slave/truma/lin/bus_fault` | this device only, diagnostic entity in Home Assistant |
| Alde observer | `<base>/slave/<id>/lin/bus_fault` | this device only, diagnostic entity in Home Assistant |
| BT device | `<base>/bt/<id>/bus_fault` | this device only, diagnostic entity in Home Assistant ([BT_DEVICES.en.md](BT_DEVICES.en.md)) |

* **Master devices:** a fault is set when a sequence of the device ends with `TIMEOUT`, `CHECKSUM`, `ECHO_ERROR` or `UART_ERROR`, and cleared by the **next completely successful sequence of the same
  device**. Another device does not clear it. An invalid request (`INVALID`, the bus was not touched) changes nothing. A refrigerator that is not connected or switched off (`TIMEOUT`)
  keeps its fault and therefore the LED on permanently.
* **Alde observer (both roles):** the fault is set when **no valid frame arrived for 30 s**, counted from the start as long as none has arrived; a valid frame clears it. Same timeout as "offline" in `<base>/slave/<id>/availability`. A heater that is switched off or a tap that is not connected therefore keeps the fault and the LED on permanently.
* **Slave role, device `inetbox`:** the fault is set when (1) the Truma **does not respond** (after start until the first CP Plus request, then 90 s without a request, the same condition as
  `lin/cp_plus_connected` = `OFF`; this corresponds to the timeout of a master device) or (2) the **LIN stack has a setup error** (UART driver or LIN tasks). It goes off as soon as the Truma
  requests again. A Truma that is switched off or without power therefore keeps the fault and the LED on permanently. Checksum, frame and overflow errors during operation are **not** detected by the
  firmware in the slave: the UART events go to the core, which discards them (not tappable without changing the core), parity is off and the driver's frame error interrupt is not active.

**Strapping pins (0, 2, 5, 12, 15):** They define the boot behaviour at power-up. According to the ESP32 datasheet GPIO 2 must be low or open to flash over USB (download mode);
a fault signal that holds the pin high at power-up can prevent flashing. For CS and other pins avoid strapping pins where possible.

**Pin debugger:** All free pins can be changed at runtime (nothing is saved): USB `pin` ([USB_DEBUGGER.en.md](USB_DEBUGGER.en.md)), RS485 `#:CP…#` ([RS485.en.md](RS485.en.md)).
Protected are RX/TX of UART0 to UART2 and the role pin; CS and fault can be changed.

## 4. Roles

The adapter runs **either** as **slave** (emulate or listen to a slave device, e.g. the Truma iNet-Box emulation) **or** as **master**. The role applies from startup; changing it requires a reboot.

| Topic | Behaviour |
|---|---|
| Selection | NVS (namespace `lba_role`, key `role`), otherwise Kconfig `LBA_DEFAULT_ROLE_MASTER` (default: slave) |
| Changing | USB console: `role set master` or `role set slave`, then `reboot` |
| IO27 (`LBA_ROLE_PIN`) | ESP output. High = master, high impedance = slave (external pull-down). High impedance right at startup; high only after a successful bus check |
| Bus check | Before starting as master the adapter listens for `LBA_MASTER_PROBE_MS` (default 2 s) with IO27 high impedance. If it hears traffic, a master (e.g. the CP Plus) is already running or there is interference: the master is **rejected** and the adapter runs as slave (`info/role` ≠ `info/role_requested`). `LBA_MASTER_FORCE` forces the master anyway |
| Role independent | Wi-Fi, MQTT, OTA, USB console, RS485, CS pin, HA discovery of the adapter device |
| Slave only | the observer/sniffer (with or without a slave device); with `dev.inetbox` switched on additionally the Truma bridge and its topics (`heater/…`, `timer/…`, `clock/…`), the HA discovery of the Truma and the clock functions (`Ct`); with `dev.alde_3020` or `dev.alde_3030p` switched on instead the Alde observer and its topics (`<base>/slave/<id>/…`) |
| Master only | `lin …` commands; with an Alde master device and `alde.tap_pin` additionally the observer input and its topics (`<base>/slave/<id>/…`); MQTT: `status`, `info/…`, the HA discovery of the adapter device and the topics of the switched-on master devices (`<base>/master/<id>/…`) |

### Slave

In the slave role at most one **slave device** is active (switch `dev.<id>`, list and line per device: [SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md)). The device sets the LIN line (baud rate, stop bits, checksum):

* **`inetbox`** (Truma iNet-Box emulation, slave stack that answers): 9600 baud 8N2. The checksum is `enhanced-np` (default: master frames with the PID without parity bits, slave frames enhanced) or `classic` (Kconfig
  `LBA_TRUMA_LIN_CHECKSUM_V1`). The LIN core and the Truma application layer come from [havanti/esphome-truma](https://github.com/havanti/esphome-truma) and are
  **unchanged** (see [PORTIERUNG.en.md](PORTIERUNG.en.md)).
* **`alde_3020`, `alde_3030p`** (Alde observers, pure receiver, send nothing): 9600 baud, enhanced, 3020 with 8N2, 3030 Plus with 8N1 ([CIBUS_ALDE.en.md](CIBUS_ALDE.en.md), section 7).
* **`dbg_slave`** (debug slave, answers configured frame ids with fixed data): the line comes from `slave.baud`, `slave.stop` and `slave.checksum` ([SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md), section 7).

**Observer / sniffer** (`slave.observer on`, reboot): the observer only listens and sends nothing. It reads the bus independently of the slave stack of a device:

* **Next to an active slave device** (e.g. `dev.inetbox` on) it reads along the bytes the device receives, with the settings of the device. The device keeps
  working unchanged, and the clock functions (`Ct`, `clock.from_cp`) stay available.
* **Without an active slave device** (default) the observer owns the UART and uses `slave.baud`, `slave.stop` and `slave.checksum`, e.g. 19200 8N1, to read
  the traffic of **another LIN master** (so an adapter in master mode can be monitored by a second adapter in slave mode). The bus driver is on, nothing is sent.

The frames appear **as INFO in the log** with the tag `lin_observer` (a lower runtime log level deliberately suppresses them, see `log level` in
[USB_DEBUGGER.en.md](USB_DEBUGGER.en.md)). One line per frame: `PID 0C      22.05.00.01.00.00.80.80` (ID and data bytes), with ` - MASTER` or ` - SLAVE` only
with the checksum `enhanced-np` (Truma profile), `INVALID` for a wrong checksum, `order no answer` for a header without a response and `partial data received` for an
incomplete frame. Because the observer only sees bytes, it recognises the start of a frame by the sequence `00 55 <PID with valid parity>` and a gap before it;
if that sequence happens to occur in the payload, one or two wrong lines can appear in rare cases, after which the output is correct again. If the internal buffer
is full, the observer reports how many bytes it could not record; the slave device never loses bytes because of it.

### Master

See [LIN_MASTER.en.md](LIN_MASTER.en.md). The master has nothing to do with the slave devices: it controls devices on the CI bus (see [MASTER_DEVICES.en.md](MASTER_DEVICES.en.md), example [CIBUS_DOMETIC.en.md](CIBUS_DOMETIC.en.md)). In master operation the adapter provides `<base>/status` (`online`, last will `offline`) and
`<base>/info/…` (`role`, `role_requested`, `ip`, `wifi_rssi`, `uptime`) via MQTT and the Home Assistant discovery of the adapter device, so the adapter also shows up in HA without a master device. The topics and commands of a switched-on master device are under `<base>/master/<id>/…` ([MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md)); the OTA commands ([OTA.en.md](OTA.en.md)) and their status topics are only added with `ota.mqtt`.

## 5. Kconfig (hardware and role)

| Menu | Options |
|---|---|
| LIN-Bus-Adapter (lba) → LIN-Bus | `LBA_LIN_UART_NUM`, `LBA_LIN_TX_PIN`, `LBA_LIN_RX_PIN`, `LBA_LIN_CS_PIN`, `LBA_LIN_CS_PIN_INVERTED`, `LBA_LIN_CS_WAKE_MS`, `LBA_LIN_FAULT_PIN`, `LBA_LIN_FAULT_PIN_INVERTED` |
| … → Rolle (role) | `LBA_ROLE_PIN` (27), `LBA_DEFAULT_ROLE_MASTER`, `LBA_MASTER_PROBE_MS` (2000), `LBA_MASTER_FORCE` |
| … → USB-Konsole (console) | `LBA_ENABLE_CONSOLE`, `LBA_CONSOLE_ECHO` |
| … → RS485 | `LBA_ENABLE_RS485`, `LBA_RS485_UART_NUM`/`_TX_PIN`/`_RX_PIN`/`_BAUD`/`_CMD_TIMEOUT_MS` |

All options at a glance: [CONFIG.en.md](CONFIG.en.md). (The menu titles in `menuconfig` are in German.)

## Disclaimer

**Use at your own risk.** Not everything has been tested down to the last detail.

The LIN bus adapter in this GitHub repository is a private hobby project, free of charge and without any commercial activity. It monitors and switches real equipment in
the vehicle (heater, gas and water tank, water pump, roof hood and roof fan, batteries). Errors in software, settings, hardware or installation can damage devices, the
vehicle or other property and endanger people.

- Building, installing and using it is entirely at your own risk and responsibility.
- The LIN bus adapter is not a safety device. It replaces neither the manufacturers' controls and protective functions nor gas, CO or smoke detectors, the frost
  protection valve or regular inspections. Displayed values and warnings can be wrong, late or missing. Do not rely on them.
- Work on the gas system, 230 V and vehicle electrics only by qualified persons, observing the applicable regulations and the manufacturers' instructions. Connecting to
  third-party devices can jeopardize their warranty, guarantee or approval.
- To the extent permitted by law, the author is not liable for damages of any kind arising from the use of the LIN bus adapter, its documentation or devices built with it,
  or from the inability to use them (see also sections 15 and 16 of the GNU GPL v3). Only liability that cannot be excluded by law remains unaffected, in particular in the
  case of intent and gross negligence, injury to life, body or health, and under mandatory product liability law where applicable.
