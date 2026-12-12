# Slave devices

[🇩🇪 Deutsch](SLAVE_DEVICES.md) | [🇬🇧 English](SLAVE_DEVICES.en.md)

Slave devices are devices the adapter **emulates** or **listens to** on the LIN bus while another participant is the master. There are three kinds: the
**iNet Box emulation** (id `inetbox`): the adapter registers as an iNet Box at the Truma CP Plus. And the **Alde observers** (ids `alde_3020` and `alde_3030p`): the adapter only listens to the internal 9600 baud bus
of an Alde heater and sends nothing ([CIBUS_ALDE.en.md](CIBUS_ALDE.en.md), section 7). Added to that is the **debug slave** (id `dbg_slave`): a test bench for developing a master that answers configured frame ids with
fixed data (section 7). The counterpart for devices the adapter drives itself as master is described in
[MASTER_DEVICES.en.md](MASTER_DEVICES.en.md). How to build a new slave device: [SLAVE_HOWTO.en.md](SLAVE_HOWTO.en.md).

The slave devices of the firmware at a glance (`slave list` shows the same table live):

| Id (`dev.<id>`) | Name | Kind ([section 6](#6-kind-of-a-slave-device)) | LIN line | Topic area | Commands, bus fault |
|---|---|---|---|---|---|
| `inetbox` | Truma iNet Box (CP Plus) | `TX_STACK` | 9600 8N2, checksum `enhanced-np` (or `classic`) | `<base>/slave/truma/…` | commands and bus fault ([MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md), sections 1 to 9) |
| `alde_3020` | Alde Compact 3020 | `RX_ONLY` | 9600 8N2, enhanced | `<base>/slave/alde_3020/…` | read only, with bus fault (section 11) |
| `alde_3030p` | Alde Compact 3030 Plus | `RX_ONLY` | 9600 8N1, enhanced | `<base>/slave/alde_3030p/…` | read only, with bus fault (section 11) |
| `dbg_slave` | Debug slave (fixed responses) | `RESPONDER` | from `slave.baud`, `slave.stop`, `slave.checksum` | none (no MQTT entities) | none (section 7) |

The topic area is the id of the device, **with one exception**: the iNet Box emulation (`inetbox`) lives under `slave/truma/…` (the topic name stays `truma` so that existing Home Assistant entities and automations keep working).

## 1. One switch per device, at most one device active

Each slave device has **one** changeable value: the switch `dev.<id>` (on/off), that is, the key itself (example: `dev.inetbox`). It is stored in NVS
(`cfg save`), survives an OTA and applies **after a reboot**. The default is **off**, for every slave device.

```
cfg set dev.inetbox on
cfg save
reboot
```

**At most one** slave device is active at any time, because a slave uses the UART and the bus driver on its own. When you switch a device on, the adapter
switches a previously enabled one off in RAM and says so in the output of `cfg set`. If several devices are still `on` in NVS, the one that comes first in the
table `main/slave_devices.cpp` starts at boot; the others do not start (warning in the log, state in `slave list`). Nothing is deleted in NVS.

Ids are unique **per table** (master, slave). The same id may appear in both tables if it is **the same device** (same display name): `dev.<id>` is a shared
namespace, the switch then applies in both roles (`cfg list` shows "(master and slave device)") and the role of the adapter decides what it means. An id has 1..11
characters from `a-z 0-9 _` and starts with a letter (the key may have at most 15 characters, `dev.` takes 4).

Exclusivity (at most one slave device) only applies when the selected role is **slave**. In the master role, switching on a slave switch does not switch any other
device off, so that a master device with a shared id is not switched off by it. The write guard of the master devices (same line, shared frame IDs, see
[MASTER_DEVICES.en.md](MASTER_DEVICES.en.md)) applies to a shared key in both roles.

## 2. Without an active slave device the adapter is passive

If the adapter runs in the **slave** role but no slave device is enabled, it does nothing on the LIN bus: no LIN stack, IO27 stays high-impedance and the bus
driver (`LBA_LIN_CS_PIN`) sleeps. Wi-Fi, MQTT, RS485, USB console and OTA keep running as in master operation without devices. There is no notice for this,
neither in the log nor in `status`.

The iNet Box emulation only runs once it is switched on (`cfg set dev.inetbox on`, `cfg save`, `reboot`). In **safe mode** the defaults apply, so all devices are off.

The LIN line (baud rate, stop bits, checksum) is set by the slave device itself and cannot be configured. **Exception:** the debug slave (section 7) has no fixed profile and uses `slave.baud`, `slave.stop` and `slave.checksum`. These keys otherwise only apply to the observer without an active slave device (section 5); with an active slave device they stay stored but have no effect, and `cfg set` points this out (like `master.*` with an active master device). `clock.from_cp` only takes effect while `dev.inetbox` is on and the adapter
started as a slave.

## 3. Console command `slave`

```
slave                  all slave devices of the firmware
slave list             same as above
slave list <id>        one device with its setting (key dev.<id>)
slave resp ...         fixed responses of the debug slave (section 7)
```

For each device the command shows id, name, version, the fixed LIN line (baud rate, stop bits, checksum) and the **state**:

| State | Meaning |
|---|---|
| `off` | switch off, device does not run |
| `active` | running since the start and stays on after a reboot |
| `active, off after reboot` | still running, but switched off (`cfg set dev.<id> off`) |
| `on, active after reboot` | switched on, starts at the next reboot |
| `on, not started (adapter does not run as slave)` | master role selected or the adapter runs as master |
| `active as observer at GPIO34 (master role)` | Alde device in the master role with `alde.tap_pin` set: the observer input is running ([CIBUS_ALDE.en.md](CIBUS_ALDE.en.md), section 9) |
| `on, not started (slave device <id> is active)` | several are on in NVS, another one comes first in the table |

The command works in both roles, since it shows firmware data. The line shown is the one the device actually uses. For `inetbox` the checksum is `enhanced-np`
(Kconfig default `LBA_TRUMA_LIN_CHECKSUM_V2`: master frames with the PID without parity bits, slave frames enhanced) or `classic` (`_V1`).

## 4. Home Assistant and MQTT

Each slave device publishes under `<base>/slave/<topic area>/…` (table above) and appears in Home Assistant as its own device, linked to the adapter. Only the topics and entities of the device that is currently active exist.
When you switch a device off, the adapter does **not** remove its entities from Home Assistant automatically. You can delete them there by hand.

* **`inetbox`:** topics under `<base>/slave/truma/…` ([MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md), sections 1 to 9). The heater and air-conditioner entities are only created at runtime, from what the CP Plus reports.
  This device accepts commands and has its own bus fault (`lin/bus_fault`).
* **`dbg_slave`:** no topics and no entities.
* **`alde_3020`, `alde_3030p`:** topics under `<base>/slave/<id>/…` ([MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md), section 11). The value entities appear only after the first value has been received, the diagnostic entity "LIN bus fault" from the start. There are no commands. The bus fault (`lin/bus_fault`) goes on when no valid frame arrived for 30 s (counted from the start).

## 5. Observer

The observer (`slave.observer on`, reboot) only reads a LIN bus along and prints every frame as INFO in the log (format: [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md)).

* **With an active slave device** it runs next to it and uses the line of the device. It does not change the device's operation or MQTT.
* **Without an active slave device** it owns the UART and uses `slave.baud`, `slave.stop` and `slave.checksum` (`classic`, `enhanced` or `enhanced-np`). The bus
  driver is on, nothing is sent. This is the way to record a foreign bus ([USB_DEBUGGER.en.md](USB_DEBUGGER.en.md), "Setting up observer / sniffer").

The observer's parser has two independent consumers. The **log** shows every frame, including invalid and incomplete ones. A **decoder** (frame sink,
`LinObserver::set_frame_sink`) only receives valid frames whose parity and checksum are correct, with a timestamp. The parser does not care where the bytes come from:
it gets them with a timestamp through `LinObserver::tap` (tap at the UART of a slave stack, its own reader task, or any other source that delivers the break as byte
`0x00`). A decoder therefore works the same with each of these sources.

## 6. Kind of a slave device

The descriptor sets the kind (`SlaveKind`):

* **`TX_STACK`** (default): a complete slave stack that owns the UART and the bus driver and answers on the bus.
* **`RX_ONLY`**: a pure receiver. UART and bus driver are only operated for reading, nothing is sent and IO27 stays high-impedance. The descriptor dictates the line
  (`slave.baud`, `slave.stop` and `slave.checksum` do not apply). The observer (ring and parser) always runs, the log only with `slave.observer on`; a decoder attaches
  through the frame sink. The Alde observers are of this kind; their line is fixed per model (9600 baud, enhanced, 3020 HE with 8N2, 3030 Plus with 8N1).
* **`RESPONDER`**: the debug slave. It reads like `RX_ONLY` (observer, ring, parser, log with `slave.observer on`) and additionally answers configured frame ids. It has **no fixed profile**: `slave.baud`, `slave.stop` and `slave.checksum` apply (section 7).

**RS485 (`CS`):** Slave devices can be queried over RS485 like master devices ([RS485.en.md](RS485.en.md), section `CS`). For this the descriptor carries a **fixed address** `rs485_id` (1..14 except 13, unique per table, 0 = none, never changes): `inetbox` = 1, `alde_3020` = 2, `alde_3030p` = 3, `dbg_slave` without an address. Unlike the master there is no hook: the instance of a slave device is created in `main.cpp` and registered there under this address. `inetbox` can also be **controlled** over RS485 (heater, water, energy mix, air conditioner, `main/truma_rs485.*`), the Alde observers are read only. `CS` applies as soon as the device is running, also for the Alde observer in the master role (`alde.tap_pin`).

## 7. Debug slave (`dbg_slave`)

The debug slave makes developing a master easier: it answers the header of a configured frame id with fixed data, without a real device on the bus. Setup: **two adapters** on one LIN bus, one as master (under
development), the other as slave with `dbg_slave`. This also tests the bus hardware (bus driver, wiring, echo).

```
cfg set dev.dbg_slave on        (switches off inetbox or an Alde observer; role slave)
cfg save
reboot
slave resp set 0x21 11 22 33    on the slave adapter: answer frame 0x21 with 11 22 33
lin rx 0x21 3                   on the master adapter: returns 11 22 33
```

* **Line:** from `slave.baud` (default 9600), `slave.stop` (default 2) and `slave.checksum` (`classic`, `enhanced`, `enhanced-np`). It must match the master (`master.*` or `lin baud`/`lin cs`). There are no further settings. The response checksum is the one over the protected PID for `enhanced` and
  `enhanced-np`, without PID for `classic`.
* **Requirements:** role `slave` and no other slave device active (at most one runs; `dbg_slave` is last in the table). The observer runs along; with `slave.observer on` the log shows every frame including the own response.
* **Commands (only while it runs, table in RAM only, empty after a reboot):**

```
slave resp set <id 0..63> <byte> [<byte> ...]   set a response (1 to 8 bytes hex, with or without 0x; id decimal or 0x..); overwrites an existing one
slave resp del <id>                              remove one response
slave resp clear                                 remove all
slave resp list                                  all responses and the counters (also: slave resp)
```

`slave resp list` ends with the counters: responses sent, headers of other ids, headers with wrong parity, the **echo** (`ok` / `missing` / `differs`) and the **longest time from the PID to the start of sending**. This time counts from the moment the task reads the PID; a delay in the UART driver before that is not included.

**Behaviour and limits**

* The read task detects the break (as byte `0x00`), sync `0x55` and a PID with valid parity. If the id is in the table it sends data and checksum immediately. Headers of other ids stay unanswered (they belong to another slave).
* LIN is a single-wire line: the own response comes back as **echo** and is compared with what was sent. If it differs (collision), `differs` is counted. If it fails to appear or arrives too late (gap above 3 byte times), `missing` is counted: either the bus driver provides no echo on RX, or the UART driver delivers the bytes late (RX timeout, see below).
* The table only applies to frames the slave sends (the master reads). If the master itself sends data on the same id, the response collides with it.
* Since only bytes arrive (no break event), the sequence `00 55 <valid PID of a table id>` can also appear in the payload of a foreign frame and would be answered. On a test bench this is unlikely.
* **Timing:** the response must start shortly after the PID. At 9600 baud and 8 data bytes roughly 5 ms remain after header and response up to the maximum frame time. The task runs at high priority (24), and the UART driver delivers every byte immediately (FIFO threshold 1, RX timeout 1 character; with the IDF defaults the PID would arrive about 10 characters too late). The actual value is shown by the longest time in `slave resp list`. It can only be
  measured on the device.
* **Hardware:** the slave adapter runs in the slave role (IO27 high-impedance, no master circuitry), the master circuitry of the bus is provided by the master adapter (IO27 high, see [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md)). The bus driver of the slave adapter stays awake so that it can listen and send.
