# LIN Master

[🇩🇪 Deutsch](LIN_MASTER.md) | [🇬🇧 English](LIN_MASTER.en.md)

This page describes the master role. Hardware, pins and role switching: [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md). Operation through the console
(`lin …`): [USB_DEBUGGER.en.md](USB_DEBUGGER.en.md). Settings: runtime `master.*` ([USB_DEBUGGER.en.md](USB_DEBUGGER.en.md)), defaults
[CONFIG.en.md](CONFIG.en.md).

## 1. Overview

Component `components/lin_master/` (self-contained, no dependency on other parts of the project, own Kconfig).

The master has **nothing to do with the slave code of the slave devices**: it does not control CP Plus devices but devices on the CI bus (first the Dometic refrigerator
RC 10.4). The exact protocol has to be determined by reverse engineering.

### Frame sequence (`LinMaster::execute`)

1. Wait until the minimum gap to the previous frame has passed (default: maximum frame time).
2. **Break** ("lower the baud rate" method): lower the baud rate to `baud rate × 9 / break bits` (at 19200 baud and 13.5 bits: 12800 baud), send byte `0x00` (9 dominant bits), restore the baud
   rate. The stop bit of the carrier byte forms the delimiter.
3. Discard the echo of the break byte, then **sync `0x55` + PID in one write call**.
4. Check the echo (TX is read back on RX): deviation = `ECHO_ERROR` (collision/short circuit/no echo hardware). The wait is the transmission time of the bytes plus the delay of the UART driver (see below) plus 5 ms reserve. On `ECHO_ERROR` the output shows the bytes that were actually read back (with `lin hdr` and devices via `lin trace on`; `echo rx=[00 55]`, `echo rx=none` if none, with the level at the RX pin, see below).
5. Depending on the type: header only (`HEADER_ONLY`), master sends data + checksum (`PUBLISH`) or read the slave's response (`SUBSCRIBE`).

**Several jobs in one bus job:** `execute_pair(first, wait_ms, second)` (send, pause, read or send) and `execute_sequence(steps)` (up to 8 steps, each with a pause before it)
hold the bus mutex the whole time; no other traffic gets in between, and every step runs even after an error. Console: `lin txrx`, `lin txtx` ([USB_DEBUGGER.en.md](USB_DEBUGGER.en.md)).
The pause runs on the FreeRTOS tick (1 ms) and overlaps with the frame gap.

Result: `OK`, `TIMEOUT`, `CHECKSUM`, `ECHO_ERROR`, `INVALID`, `UART_ERROR`. On errors the received raw bytes are kept.

### Timing (calculated values, break 13.5 bits)

| Quantity | 19200 baud, 8N1 (default) | 9600 baud, 8N2 |
|---|---|---|
| Break (low) | 703 µs at break baud rate 12800 (specification: at least 13 bits = 677 µs) | 1406 µs at baud rate 6400 (at least 13 bits = 1354 µs; slave detects from 11 bits) |
| Delimiter | 78 µs (1 stop bit at 12800 baud) plus `LIN_MASTER_DELIMITER_EXTRA_US` | 312 µs (2 stop bits at 6400 baud) plus `LIN_MASTER_DELIMITER_EXTRA_US` |
| Header total | approx. 1823 µs (specification maximum 2479 µs) | approx. 4010 µs (specification maximum 4958 µs) |
| Maximum frame (8 data bytes, factor 1.4) | approx. 9.11 ms | approx. 20.05 ms |
| Response timeout (8 data bytes) | 11 ms | 19 ms |

The response timeout is factor × response time plus the delay of the UART driver (one character) plus 3 ms reserve. The numbers follow from the formulas in the code (`lin status` shows the same calculated values), they are not measured.

Source of the specification values: LIN specification as per manufacturer documents (NXP/Microchip): header nominal 34 bits, response 10 × (N+1) bits,
maximum times 1.4 times each; checking the maximum time is a matter for tools/tests, not for the nodes. These numbers are given for 10-bit characters (8N1, the master's default); the 8N2 column (11 bits) contains my conversions. A manufacturer erratum describes slaves that do not reliably detect a delimiter of only 1 bit, which is why the default
delimiter is well above that.

**Automatic response length** (`lin rx <id>` without length): the master reads until 5 ms of silence after the last byte and then evaluates n−1 data bytes
+ 1 checksum byte.

### Checksum

| Variant | Calculation |
|---|---|
| `classic` | data bytes only. Always for diagnostic IDs 60..63 (`AUTO`) |
| `enhanced` | PID **with** parity bits (specification) |
| `enhanced-np` | PID **without** parity bits (experiments only) |

The default for sent data is the specification variant `enhanced` (PID **with**
parity bits; Kconfig `LIN_MASTER_DEFAULT_CHECKSUM`, at runtime `lin cs …`). It matches the community information on the Dometic CI bus (see
[CIBUS_DOMETIC.en.md](CIBUS_DOMETIC.en.md), **not verified**). `enhanced-np` is kept as an experimental variant. When reading, both variants are accepted for
"enhanced"; the result names the matching one.

### Baud rate and stop bits

Kconfig `LIN_MASTER_BAUD` (default **19200**) and `LIN_MASTER_STOP_BITS` (default **1**, i.e. 8N1) only apply in the master role (at runtime `master.baud`/`master.stop` or `lin baud`). A slave device has its line fixed in the descriptor (`inetbox`: 9600 8N2, the Alde observers 9600 8N2 or 8N1, see [SLAVE_DEVICES.en.md](SLAVE_DEVICES.en.md)); `slave.baud`/`slave.stop` only apply to the observer without a slave device, see [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md). The values come from community sources on the Dometic CI bus, not from Dometic.

### Diagnostic transport (`lin diag`)

Frames `0x3C` (request) and `0x3D` (response), classic. Single frame (≤ 6 bytes), first/consecutive frames up to 4095 bytes, sequence numbers 1..15 then
0..15. After the request `0x3D` is polled until a frame with a matching NAD arrives (`0x7F` = any NAD); slaves that are not ready do not answer (the
timeout is skipped). Time budget per frame: default 1 s.

### Devices

How to build your own device: [MASTER_HOWTO.en.md](MASTER_HOWTO.en.md).

`MasterDevice` (in `lin_master.h`): `type()`, `name()`, `next(now_ms, Slot*)`, `on_done(...)`. The **scheduler** (`LinMaster::run_devices`, in the master task about every millisecond) asks all
registered devices with `next()`: a **slot** is a sequence of 1..8 steps (one bus job), a priority (0 = highest) and the due time. It picks the ready slot with the smallest priority (round robin
on a tie), runs **one** sequence (`execute`/`execute_sequence`) and reports the result with `on_done()`. Per device it counts runs, failures, delay and longest bus time (`LinMaster::device_stats`). A device never blocks on the bus itself.
The enumeration `MASTER_DEVICE` contains `NONE`, `DEBUG` (reserved, unused), `SCHEDULED` and `DEVICE` (registry devices). The **debugger** is not a device and not special code in the master but the console
with the `lin …` commands; it calls `execute()` directly (bus mutex).
Management, activation and the shared bus of several devices: [MASTER_DEVICES.en.md](MASTER_DEVICES.en.md).

### CS/SLP pin of the transceiver

The master activates `LBA_LIN_CS_PIN` (SLP_N of the TJA1021) **before** the bus check and waits `LBA_LIN_CS_WAKE_MS` so the transceiver has woken up (see
[LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md)). If the master is rejected the pin goes inactive again.

### Bus fault (fault pin, MQTT, RS485)

Every device of type `DEVICE` keeps its own flag (`MasterDevice::bus_fault()`). After each sequence of a device (`run_devices`): if a step ends with `TIMEOUT`, `CHECKSUM`, `ECHO_ERROR` or
`UART_ERROR`, the flag of **this device** is set. If a sequence runs completely with `OK`, **its** flag is cleared; another device does not clear it. An invalid request (`INVALID`) changes
nothing. The global value `LinMaster::bus_fault()` is set while at least one device reports a fault. It drives the fault pin (LED), `<base>/lin/bus_fault`, `#:CL#` and `lin status`
(wiring and values: [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md)). The break test (`lin hdr`, type `SCHEDULED`) and console requests (`lin rx`, `lin tx` etc.) belong to no device and do not
change the fault.

### RX timeout of the UART driver (echo error on every header)

The ESP-IDF driver moves received bytes into the ring buffer only when the FIFO threshold is reached or the line has been quiet for a while (RX timeout,
default **10 characters**). At 19200 baud that is about 5 ms. The echo of the header (2 bytes, about 1 ms) was therefore readable only after about 6 ms, but the
master's echo wait was only 6 ms long (no reserve after the transmission time): every header ended in `ECHO_ERROR` although the signal at the RX pin
was fine (confirmed with an oscilloscope). The break itself did not cause an error: the carrier byte `0x00` is a valid byte for the receiver, its stop bit is high.

The master sets the RX timeout to **1 character** (`uart_set_rx_timeout`, in `setup()` and after `lin baud`) and includes this delay in the echo and
response waits. The cause is derived from the code and the behaviour of the driver.
If `ECHO_ERROR` remains on the device, the command output (with `lin hdr` and devices `lin trace on`) shows what was read back.

### Echo check off (`lin echo off`)

`lin echo off` (or `master.echo` off) only switches off the **check**, not the echo itself: a LIN transceiver returns everything sent on RX, also with the check off. For `SUBSCRIBE` the master therefore
still takes the echo (sync + PID) out of the receive buffer but does not evaluate it; an echo error then never occurs. If the echo is missing (set-up without loop-back) the first received bytes are already the response and are kept.
Header without response (`lin hdr`) and `PUBLISH` do not change.

**Known limit:** without echo hardware and with the check off, a response that begins exactly with `0x55` and the PID is consumed as echo (practically impossible).

### Echo error without bytes: level at the RX pin

On `ECHO_ERROR` when **no** byte came back at all, the master records the level at the RX pin at the moment of the error. The output shows it after `echo rx=none` (with `lin hdr` and devices via `lin trace on`):

* `(RX pin low: bus held dominant or shorted?)`: RX stays low, something holds the bus dominant (another device, short circuit, transceiver).
* `(RX pin high: nothing received)`: the bus is free but the transmitted signal did not come back (e.g. transceiver not active, TX path).

### Echo and response without a pause: FIFO threshold 1

The UART driver puts received bytes into the ring buffer only when the FIFO threshold is reached **or** the line was idle for at least `rx_timeout` characters. If a slave starts its response faster than one character after the header
(at 19200 baud under 0.52 ms) there is no pause between echo and response: the echo only becomes readable together with the whole response (at 19200 baud after about 6.3 to 8 ms) while the master's echo window ends after 7 ms.
The result was a sporadic `ECHO_ERROR` without bytes, observed on the Dometic refrigerator whose response delay varies. The master therefore sets the FIFO threshold to 1 (`uart_set_rx_full_threshold`, after start and after every change of baud rate or
stop bits): every byte is delivered immediately, the echo wait no longer depends on the slave. The cause is derived from the driver model, the refrigerator's response delay was not measured.

### Raw mode (`lin rx <id> raw [max]`)

For debugging and reverse engineering: after the header **all** bytes that arrive are read until the line is silent (5 ms after the last byte) or `max` is reached (default 32, at most 64). There is no length and
checksum evaluation. The result is `OK` if at least one byte arrived, otherwise `TIMEOUT`. The header echo is not part of the raw data; the echo check applies as usual. Example: `lin rx 0x0c raw` shows
`LIN SUB id=0x0C pid=0x4C raw 11 bytes [22 01 02 05 00 00 80 90 78 …] -> OK 9.1 ms`. The wait limit for the first byte is the response time for 8 bytes (`Request::timeout_ms` overrides it).

### ScheduledFrame (generic periodic device)

`lin::ScheduledFrame` is a `MasterDevice` that periodically executes a job (header, publish or subscribe) in the master task (grid approx. 1 ms, no
catching up when late, `start()/stop()` allowed from other tasks). The break test (`lin hdr`) uses it, and so does `lin repeat` (up to 8 instances `rep1` to `rep8`, each with a sequence of 1 to 8 steps and a result callback per run); the same mechanism carries the devices of the registry (e.g. the status polling of the Dometic refrigerator). Devices must be registered **before** `start_task()`.

### Measuring the break (oscilloscope)

The default break value of 13.5 bits is a **starting value without measurement**. Procedure:

1. Master role, trigger on the falling edge at the ESP's LIN TX (ideally additionally on the bus after the driver), 1 ms/div.
2. `lin hdr 0x3D 0 50` sends a header (break, sync, PID `0x7D`) every 50 ms until `lin stop`. Every start resets the counters of `lin status` (ok, timeout, checksum, echo, invalid) to 0; a rejected start (test already running) leaves them unchanged. With a fixed count the message `Header test finished: N sent, M failed` appears at the end.
3. Measure: low time of the break (should be ≥ 13 bit times of the chosen baud rate: 1.354 ms at 9600, 0.677 ms at 19200), delimiter (clearly > 104 µs), bit
   width of the sync byte (104 µs), gap between break end and sync, total header duration (≤ 5.25 ms), jitter over many frames, also with Wi-Fi/MQTT running.
4. Adjust with `lin brk bits …` and `lin brk delim …`, permanently via the Kconfig values `LIN_MASTER_BREAK_BITS_X10` and `LIN_MASTER_DELIMITER_EXTRA_US`.

Open (can only be clarified by measurement): whether the break is long and stable enough on real hardware, whether the end of the carrier byte (baud rate
change) shortens the delimiter, and whether the value is identical across different ESP32-WROOM (the calculation implies: the break itself yes, the gap
break→sync depends on load).

The tool (`lin_break_tester.*`) can be disabled completely (`LIN_MASTER_BREAK_TESTER`) and used on another ESP32 with `raw_header_fn()` without `LinMaster`.

## 2. MQTT in master operation

Only `<base>/status` and `<base>/info/…`, see [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md) and [MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md).
