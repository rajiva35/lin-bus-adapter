# Howto: From Protocol to Your Own Slave Device (Example: Alde Heater, Internal Bus)

[🇩🇪 Deutsch](SLAVE_HOWTO.md) | [🇬🇧 English](SLAVE_HOWTO.en.md)

> **Goal:** This document shows how to build a **slave device** for this adapter for a LIN bus on which **another participant is the master**: from recording the bus
> (reverse engineering) and checking it without the real device to the C++ class that decodes values and provides them via MQTT and RS485. The example is the **Alde heater**
> (internal 9600 baud bus, `alde_3020` and `alde_3030p`). The howto only shows the **steps**; frames, bytes and plausibility limits are in [CIBUS_ALDE.en.md](CIBUS_ALDE.en.md), section 7.

> **Warning:** The protocol of the Alde heater comes from community sources and is **not published by Alde**. An observer sends nothing, but whether an additional participant loads a foreign bus
> cannot be said in general. For the observer input on a GPIO, measure the levels before connecting ([CIBUS_ALDE.en.md](CIBUS_ALDE.en.md), section 9). **Build at your own risk.**

> **Maintenance:** German and English are changed **together**.

---

## Overview

The path is similar to that of a master device ([MASTER_HOWTO.en.md](MASTER_HOWTO.en.md)), with one important difference: the adapter is **not the master** here. It listens (or answers), and the timing of the bus
comes from another participant.

| Phase | Goal | Tool |
|---|---|---|
| 1. Collect the protocol | baud rate, stop bits, checksum, IDs, meaning of the bytes | community sources, manual, **observer/sniffer** |
| 2. Prepare the adapter | slave role, no device, observer on | `role`, `cfg …` |
| 3. Evaluate the capture | frames cleanly separated, line is right | log (tag `lin_observer`) |
| 4. Practise without the real device | put known frames on the bus | second adapter as master (`lin tx`, `lin repeat`) |
| 5. Decoder | bytes → values, as pure functions | `alde_bus.*` as a template |
| 6. Descriptor | id, line, kind, RS485 address | `slave_devices.cpp` |
| 7. Wiring | observer → decoder → MQTT/RS485 | `main.cpp` |
| 8. Host test | secure the logic without hardware | `host_test/` |
| 9. Device test | real bus, endurance | `slave list`, log, `status` |

Phases 2 to 4 are done **by hand with the log**. Only when line and frames are right on the real bus does phase 5 turn them into code.

## 0. Which kind of slave device?

Every slave device has a **kind** (`SlaveKind`, described in [SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md), section 6):

| Kind | What it does | For a new device? |
|---|---|---|
| `RX_ONLY` | only listens, sends nothing, a decoder turns it into values | **yes, this is the path of this howto** (template: Alde) |
| `RESPONDER` | listens and answers set frame IDs with fixed data | no: this is the test bench `dbg_slave` for master development |
| `TX_STACK` | complete slave stack with answers on the bus | no: so far only `inetbox`, its LIN core comes unchanged from upstream |

A device that has to **answer** on the bus is therefore not covered. There is no general building block for that apart from the debug slave. Anyone who needs this should discuss it in the
repository before building.

At most **one** slave device is active at any time, because it uses the UART and the bus driver alone ([SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md), section 1).

## 1. Find out the protocol (reverse engineering)

The goal is a **protocol description** in its own file in the style of [CIBUS_ALDE.en.md](CIBUS_ALDE.en.md): sources, line, frames byte by byte, value ranges and a **status per statement** ("source" or
"confirmed on the device"). Anything that comes from one source only counts as unverified until it is confirmed on the device.

**1.1 Collect sources.** Manufacturers rarely publish internal buses. Helpful are community projects and their captures, service and user manuals (which values does the service menu show?) and the
type plate and series: a protocol often applies to one model only, and the same frame ID can mean something different per model (the case with Alde, which is why there are two descriptors).

**1.2 Record it yourself.** The adapter only listens and sends nothing:

```bash
role set slave
cfg set slave.observer on       # no slave device active (default)
cfg set slave.baud 9600         # assumed line, vary if needed
cfg set slave.stop 1            # 1 or 2
cfg set slave.checksum enhanced # classic, enhanced or enhanced-np
cfg save
reboot
```

The frames appear as INFO in the log with the tag `lin_observer` (format and settings: [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md), [USB_DEBUGGER.en.md](USB_DEBUGGER.en.md), "Setting up observer / sniffer").
On the foreign bus the adapter **only reads**; the wiring (common ground, bus driver) is described in [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md).

**1.3 Find out the meaning of the bytes.** Change one thing on the device (setpoint, mode, on/off), **compare the frames before and after** and note which byte moved.
Especially important: which values can be checked on the device itself (display, service menu)? Only those are `VERIFIED`; whatever comes from bus data alone is `MEASURED` (this is how the Alde decoder distinguishes them).

**1.4 Write it down.** Everything goes into the protocol file: line, IDs, bytes, trust level, contradictions between sources. Always record captures **with the checksum** and name the device and the connection point.

---

## 2. Prepare the adapter (once)

```bash
role set slave
reboot
role                   # shows chosen and active
```

Without an enabled slave device the slave role is passive ([SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md), section 2). The observer alone then owns the UART and uses `slave.baud`, `slave.stop` and `slave.checksum`.
As soon as the device from phase 6 is built, its **fixed profile** replaces these values (they stay stored but have no effect).

## 3. Evaluate the capture

One line per frame, e.g. `PID 0C      22.05.00.01.00.00.80.80`. What to look at:

| Line in the log | Meaning |
|---|---|
| frames with data bytes, no `INVALID` | line and checksum are right |
| many `INVALID` | wrong checksum (`classic` ↔ `enhanced` ↔ `enhanced-np`) |
| `partial data received` or many headers without a response (`order no answer`) | baud rate or stop bits wrong, or the master polls slaves that do not answer |
| nothing at all | wrong baud rate or wiring, bus driver not on |

If you are guessing the baud rate, you recognise the right one by headers, data and checksums appearing cleanly. Whether the bus has one or two stop bits (**8N1 or 8N2**) is given by the sources; if in doubt, try both
and compare the number of `INVALID` lines and incomplete frames. The break arrives at the UART as byte `0x00`; the parser recognises a frame by `00 55 <PID with valid parity>` and a gap before it.

## 4. Practise without the real device

A second adapter in the **master role** (without a master device) puts real frames on the bus, with break, sync and checksum. This tests the observer, and later the decoder, on the real UART path too.

```bash
lin baud 9600 1                          # line as in the protocol (8N1 here; 8N2: lin baud 9600 2)
lin cs enhanced
lin tx 0x15 40 01 00 02 00 00 00 00      # one frame with known data bytes (just an example here)
lin repeat 500 tx 0x15 40 01 00 02 00 00 00 00   # every 500 ms until "lin stop"
```

The log of the observing adapter must show exactly these bytes. Syntax and further commands: [USB_DEBUGGER.en.md](USB_DEBUGGER.en.md). With an active master device the debugger rejects `lin baud` and `lin cs`,
because the device dictates the line.

> Conversely the debug slave (`dev.dbg_slave`, [SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md), section 7) helps when you develop a **master** and have no real device. You do not need it for a slave device.

---

## 5. The decoder (pure functions)

The decoder does not know where a frame comes from (UART, edge input, tap in the slave stack) and only gets **valid** frames: `LinObserver::set_frame_sink` delivers `lin::ObservedFrame` (ID, data, length,
timestamp) only if parity and checksum are right. The template is `main/alde_bus.*`:

```cpp
size_t decode(alde::Variant v, const lin::ObservedFrame &f, Reading out[kMaxReadings]);
```

Rules that have proved useful:

1. **Pure function:** bytes in, values out. No bus, no MQTT, no state, no time. It can then be tested on the host with synthetic frames.
2. **The model is given**, it cannot be detected from the bus. One descriptor per model.
3. **Check length and status:** only `VALID` and the expected data length, otherwise 0 values (the frame stays a raw line in the log).
4. **Own plausibility limit per field.** An implausible value discards only itself, not the whole frame.
5. **An unknown state never becomes "off".** Whatever is not interpreted stays without a value.
6. **Only secured values become entities.** Everything else stays a raw line in the observer log.
7. **Stable keys:** `field_key()` (snake_case) is the basis for JSON fields and entities and does not change; the order and number of a field are part of the RS485 protocol (section 8).
8. Define units as integers (tenths of a degree, hundredths of a volt, etc.) and document them in the decoder; the conversion to decimal numbers is done only by the MQTT layer.

## 6. Descriptor and table entry

In `main/slave_devices.cpp` the device gets a `SlaveDeviceDesc` ([SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md)):

```cpp
const SlaveDeviceDesc kAlde3030P = {AldeCi::kId3030P, AldeCi::kName3030P, alde::kBusVersion,
                                    {9600, 1, 8, SlaveChecksum::ENHANCED}, SlaveKind::RX_ONLY, 3};
static_assert(slave_id_valid(AldeCi::kId3030P), "invalid id");
```

| Field | Meaning |
|---|---|
| id | 1..11 characters from `a-z 0-9 _`, starts with a letter; gives the switch `dev.<id>` and the topic area `<base>/slave/<id>/…` |
| name | display name; if the same id is in the master table it **must** be the same (`slave_table_valid` checks it) |
| version | version of the device code |
| profile | baud rate, stop bits, data bits, checksum: **fixed in the source**, not adjustable |
| kind | `RX_ONLY` |
| RS485 address | 1..14 **without 13**, unique per table, **never changes** (clients rely on it); 0 = none |

Then add the entry to `slave_device_table()` (the order decides at start-up if several are on in NVS; `dbg_slave` comes last). The switch `dev.<id>`, `slave list`, the
exclusivity and the line clean-up all come from the entry. If there is already a master device for the same device (as with Alde), use **the same id and the same name**: the key then applies in
both roles, and the role of the adapter decides what it means.

## 7. Wiring in `main.cpp`

Unlike the master there is **no hook**: the instance of a slave device is created in `main.cpp`. The sequence in the slave role:

1. `resolve_slave_devices()` picks the active device at start-up. By kind, `start_slave_rx_only()` starts: own UART with the profile of the descriptor, bus driver awake, nothing is sent, IO27 stays high-impedance.
   The observer (ring and parser) **always** runs, the log only with `slave.observer on`.
2. In the MQTT part the device class is created (with Alde `AldeBusDevice`), attaches to the observer with `s_obs.set_frame_sink(...)` and is registered with `MasterMqtt` via `add_device(id, dev, bus_fault, "slave")`.
3. For RS485 (`CS`) it is entered into `s_rs485_slaves` with the address from the descriptor **before** the RS485 port starts.

Today the `RX_ONLY` branch in `main.cpp` builds an `AldeBusDevice`. Another `RX_ONLY` device needs its own branch by id there (and, if it is not an Alde, its own class following the pattern below).

If the device is a pure observer, an observer input on a GPIO is also possible in the master role (`alde.tap_pin`, [CIBUS_ALDE.en.md](CIBUS_ALDE.en.md), section 9). The decoder is the same for it; only the source of the bytes
is different (`LinEdgeDecoder`, `main/lin_edge.*`).

## 8. MQTT, Home Assistant and RS485

The device class inherits from two general interfaces without knowing anything about the bus:

| Interface | File | Purpose |
|---|---|---|
| `MqttDevice` | `main/master_device_mqtt.h` | `command_suffixes()` (empty here, read only), `on_command()` (empty), `collect(full, out)` returns what is new to publish |
| `Rs485Device` | `main/rs485_device.h` | meta values and functions for the command `CS` |

**MQTT** (pattern `AldeBusDevice`, `main/alde_bus_mqtt.*`; topics in [MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md), section 11):

* `<base>/slave/<id>/state`: JSON with all values received so far, retained, at most once per second and only on change; keys = `field_key()`.
* `<base>/slave/<id>/availability`: `online` as long as valid frames arrive, `offline` after 30 s of silence.
* `<base>/slave/<id>/lin/bus_fault`: the **bus fault** of the observer (diagnostic entity, exists from the start), the timeout runs from start-up.
* **Entities (HA discovery) only after the first value per field**, QoS 1, retained; the device `<node_id>_<id>` is attached to the adapter via `via_device` (same id as a master device, so both become **one** HA device).
* The decoder runs in the main loop (`on_frame` and `collect` are not concurrent); everything the RS485 task reads sits behind a mutex.

**RS485 (`CS`)** ([RS485.en.md](RS485.en.md), section `CS`): the device provides the meta values (`rs485_online()`, `rs485_bus_fault()`, `rs485_write_state()` = always `IDLE`) and defines the functions from `0x10` itself. With Alde
function `0x10 + field number` is the last value of the field (the field number is the order of `Field` and **must never change**), `0x1F` the validity mask. A field the model does not provide is "unknown function",
a field without a value or a silent bus is "offline". `rs485_write` rejects everything as long as the device only reads. `rs485_read` never causes bus traffic and must not block.

**Texts** (console, log) as everywhere via the tables `lba_text_*.h` ([LANGUAGE.en.md](LANGUAGE.en.md)); `tools/check_texts.sh` checks them.

---

## 9. Host test without hardware

The logic is checked on the PC **before** the first use on the device (`host_test/run_tests.sh`, [ENTWICKLUNG.en.md](ENTWICKLUNG.en.md)). The templates:

| Test | Checks |
|---|---|
| `host_test/test_alde_bus.cpp` | decoder: every ID and every byte, limits per field, length, status, model choice, keys |
| `host_test/test_alde_bus_mqtt.cpp` | device class: timeout, number format, availability, repeat, discovery content |
| `host_test/test_slave.cpp` | registry: table, keys, exclusivity, selection at start-up, states, name rule |
| `host_test/test_rs485_slave.cpp` | command `CS` against the device |
| `host_test/test_lin_parser.cpp` | parser and observer; shows that UART, UART with delay and edge input deliver the same frames |

What to check:

* Every decoded ID delivers the expected values from **real captures** (with checksum), also at the limits of the value range.
* An implausible value discards only itself, a frame with the wrong length or another status delivers nothing.
* An unknown state never becomes "off".
* Availability and bus fault: 30 s of silence, also before the first frame; entities only after the first value.
* RS485: known, unknown and non-writable functions; validity mask; offline.

**Mutation tests** are also worthwhile: deliberately build in faults (byte position swapped, limit moved, wrong offset, timeout changed) and check that a test fails. Surviving mutants are test gaps or
equivalent.

## 10. Device test and endurance

```bash
cfg set dev.<id> on
cfg save
reboot
slave list <id>        # state and fixed line
```

* `slave list <id>` shows the device as active; `status` shows the free stack of the read task `lin_obs_rx` and the free heap.
* With `slave.observer on` the log additionally shows every frame; this is how you compare the raw lines with the published values.
* Change values on the device: the matching value must change in the next frame. That is the proof that byte position and interpretation are right.
* Check endurance: Wi-Fi/MQTT on and off, OTA, restart, broker gone. The bus fault must not trigger while the master sends frames. If bytes were lost because the internal buffer of the observer was full, it reports this in the log.

## 11. Checklist "Real slave device"

| ✅ | Step |
|----|------|
| ☐ | Protocol collected and recorded, protocol file with status per statement |
| ☐ | Role `slave`, `reboot`, observer shows clean frames (no `INVALID`) |
| ☐ | Line (baud rate, stop bits, checksum) determined and reproduced with the second adapter |
| ☐ | Decoder as a pure function, plausibility limits per field, trust level per value |
| ☐ | Descriptor entered, RS485 address assigned (never 13), `slave list` shows the device |
| ☐ | Registered in `main.cpp`: frame sink, `add_device(…, "slave")`, `s_rs485_slaves` |
| ☐ | Texts in both tables, docs DE and EN, sources and acknowledgements named |
| ☐ | Host tests and mutation tests green |
| ☐ | Device test: values follow the changes on the device, MQTT and RS485 deliver the same |
| ☐ | Endurance (Wi-Fi/MQTT, OTA, restart): no bus fault while the master runs |

## 12. Common pitfalls

| Symptom | Likely cause | Remedy |
|---|---|---|
| Log shows nothing | wrong baud rate, bus driver not on, ground missing | check wiring and `slave.baud`, oscilloscope |
| many `INVALID` | wrong checksum (`classic`/`enhanced`/`enhanced-np`) or stop bits | try the variants, compare 8N1 and 8N2 |
| Frames ok, values implausible | wrong model or wrong byte position | check the model of the descriptor, compare frames with the source |
| Entity missing in Home Assistant | the value has never been received | entities appear only after the first value (intended) |
| Bus fault although the master runs | 30 s timeout from start, wrong line, frames do not arrive | check the log with `slave.observer on` |
| `dev.<id>` cannot be switched on | another slave device is active or the role is master | `slave list`, `role` |
| `CS` reports "unknown function" | the model does not have the function or the address is wrong | check address and function from the descriptor |

## 13. References

* [SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md): slave devices, kinds, switch, `slave list`, debug slave
* [CIBUS_ALDE.en.md](CIBUS_ALDE.en.md): protocol of the example device (frames, bytes, levels, operating modes)
* [MASTER_HOWTO.en.md](MASTER_HOWTO.en.md): the counterpart for devices the adapter controls as master
* [USB_DEBUGGER.en.md](USB_DEBUGGER.en.md): `lin …`, `cfg …`, `log …`, observer/sniffer
* [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md): hardware, roles, format of the observer log
* [MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md): topics and discovery
* [RS485.en.md](RS485.en.md): command `CS`
* [ENTWICKLUNG.en.md](ENTWICKLUNG.en.md): build, flashing, host tests

> **Next milestone:** Once the checklist in section 11 is complete ✅, the adapter runs as a **real slave device**: listening, queryable via MQTT and RS485, OTA-capable and without the USB debugger.
