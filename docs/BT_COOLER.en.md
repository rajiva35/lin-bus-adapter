# BT devices `cooler_c44` and `cooler_c69`: Truma cool boxes

[🇩🇪 Deutsch](BT_COOLER.md) | [🇬🇧 English](BT_COOLER.en.md)

The adapter controls a Truma Cooler C44 or C69 over Bluetooth: on/off, set temperature, turbo (C44 only), inside temperature. Each box needs **a permanent connection** ([BT_DEVICES.en.md](BT_DEVICES.en.md)).
While the adapter is connected, an app probably cannot connect.

> **Testing without a cool box:** with the [simulator](COOLER_SIM.en.md) on a second adapter board.
> Whether the box answers without pairing and how much heap the connection costs is open. Feedback with `status` and `bt list` is welcome.

| | C44 | C69, C96 |
|---|---|---|
| Identifier | `cooler_c44` | `cooler_c69` |
| Switch | `dev.cooler_c44` | `dev.cooler_c69` |
| MAC | `cooler_c44.mac` | `cooler_c69.mac` |
| Poll interval | `cooler_c44.poll` | `cooler_c69.poll` |
| RS485 `CA` | address 1 | address 2 |
| Zones / turbo | 1 / yes | 2 / no |

## 1. Switching it on

```
bt scan 30                                  find the MAC of the box (disconnect the app first)
cfg set cooler_c44.mac AA:BB:CC:DD:EE:FF
cfg set dev.cooler_c44 on
cfg set cooler_c44.poll 10                  seconds, 2..300, default 10
cfg save
reboot
```

**Protection against low memory:** the adapter connects **30 s** after start at the earliest and only if at least 20480 bytes of heap are free (largest block 8192). Otherwise it waits and reports this in the
log at most once a minute. If the adapter restarts repeatedly after connecting, every start leaves 30 s for `cfg set dev.cooler_c44 off`, `cfg save`, `reboot`.

## 2. Behaviour

* A command is done when a status message shows it, otherwise it has failed after 8 s.
* A **set temperature while the box is off** is noted and only sent after switching on. OFF discards it.
* ON to a running box sends nothing. On the C44 a turbo OFF follows ON (as in the source).
* Without a connection commands are rejected and open requests are discarded.
* Bus fault (`bus_fault`, MQTT, Home Assistant and RS485): 30 s (with a longer poll interval: three times the interval) without a valid status message, counted from the start as long as none arrived yet.

## 3. MQTT (`<base>/bt/<identifier>/…`, retained)

| Topic | Value |
|---|---|
| `connected` | `ON`/`OFF` (connected and first status received) |
| `power`, `compressor` | `ON`/`OFF` |
| `action` | `off`, `idle`, `cooling` |
| `mode` | C44: `off`/`cool`; C69: `cool` |
| `temperature`, `target_temperature` | C44, °C |
| `zone1/…`, `zone2/…` | C69, each `temperature` and `target_temperature` |
| `turbo` | C44, `ON`/`OFF` |
| `raw` | the last status message as hex |
| `bus_fault` | `ON`/`OFF`: no valid status message for 30 s (with a longer poll interval: three times the interval); also reported without a connection |

Commands: `power/set` (`ON`/`OFF`), on the C44 `mode/set` (`off`/`cool`), `turbo/set` and `target_temperature/set`, on the C69 `zone1/target_temperature/set` and `zone2/…`. Set temperatures −22 to 10 °C.

Without a connection the last values stay in the broker; they are only valid while `connected` is `ON`. Home Assistant shows the entities as unavailable then.

**Home Assistant:** C44: climate “Cooler” (off/cool, set temperature), switch “Turbo”. C69: switch “Power”, climate “Zone 1” and “Zone 2”. On both also “Compressor” and the diagnostic entities
**“Connected”** and **“Bus fault”**; these two stay visible without a connection.

## 4. RS485 (`CA`)

| Function | Content | Write |
|---|---|---|
| `0x10` | on/off | 0/1 |
| `0x11`, `0x12` | set temperature zone 1, zone 2, °C | int8 |
| `0x13`, `0x14` | temperature zone 1, zone 2, 0.1 °C | – |
| `0x15` | compressor | – |
| `0x16` | turbo (C44) | 0/1 |
| `0x20` | last status message, 16 bytes | – |

As with all BT devices there are the meta functions `0x01` online (connected and status received), **`0x02` bus fault (0/1, like `bus_fault` in MQTT)** and `0x03` write state. Online, bus fault and write
state can be read without a connection. At address 0 the bus fault of every `CA` device is a bit (function 1).

Frames, error codes and write state: [RS485.en.md](RS485.en.md). A noted set temperature counts as accepted at once.
