# BT device `freshjet`: Dometic FreshJet (roof air conditioner)

[🇩🇪 Deutsch](BT_FRESHJET.md) | [🇬🇧 English](BT_FRESHJET.en.md)

The adapter pairs, connects encrypted, reads the values, sends commands and offers both over MQTT (with Home Assistant discovery) and RS485.

Intended for FreshJet FJX4, FJX7 and FJZ7. The unit needs **a permanent connection** (one of 3 slots, [BT_DEVICES.en.md](BT_DEVICES.en.md)). While the adapter is connected, the Dometic app cannot connect.

## 1. Enable and pair

```
bt scan 30                              find the MAC (name starts with SHE_)
cfg set freshjet.mac AA:BB:CC:DD:EE:FF
cfg set dev.freshjet on
cfg save
reboot
```

On a real unit, hold **+ and − for 3 s** on the control panel before the first connection (pairing mode). The simulator does not need this. The key stays stored in the adapter (NVS).
**Resetting the pairing:** `cfg set freshjet.mac ""` immediately deletes all stored keys (also without `cfg save`, and also if the address was empty already). `cfg reset freshjet.mac` and `cfg reset all` do the same.
The running connection is closed; pairing happens again only after a restart:

```
cfg set freshjet.mac ""
cfg set freshjet.mac AA:BB:CC:DD:EE:FF
cfg save
reboot
```

**Automatic:** if the key no longer matches (e.g. the simulator after `forget`), encryption fails with result 573 (MIC failure). After three in a row the adapter deletes the key of this unit and pairs again on the next attempt (a real unit must be in pairing mode for that). If the unit itself reports that it has no key, it deletes at once.

## 2. What you see on the console output

`log level debug`, then:

| Message | Meaning |
|---|---|
| `FreshJet …: connected and encrypted` | pairing and characteristic discovery succeeded |
| `FreshJet …: power=1 … room=23.5 …` | reported values, after changes |
| `Heap FreshJet …` | free heap before pairing, afterwards and after the first values |
| `FreshJet …: secure connection failed` | the connection is closed and retried later |
| `Secure connection: step N, result R` | step 1 encrypt, 2 write characteristic, 3 notify characteristic, 4 descriptor, 5 enable notifications; result 0 = success |

Values: `power` 0/1, `mode` 0 cool, 1 heat, 2 fan, 3 auto, 4 dry, `fan` 0 low, 1 medium, 2 high, 3 turbo, 5 auto, `set` and `room` in °C, `limit` FJZ only (0..3 = 4..7 A, 7 = unlimited).

## 3. MQTT (`<base>/bt/freshjet/…`, retained)

| Topic | Value | Command `…/set` |
|---|---|---|
| `connected` | `ON`/`OFF` (connected encrypted and status received) | – |
| `power` | `ON`/`OFF` | `ON`/`OFF` |
| `mode` | `off`, `cool`, `heat`, `fan_only`, `auto`, `dry` | same; a mode also switches the unit on |
| `target_temperature` | °C | 16 to 31, whole degrees |
| `temperature` | room temperature, °C | – |
| `fan_mode` | `low`, `medium`, `high`, `turbo`, `auto` | same |
| `fan_percent` | fan, % | – |
| `preset` | `none`, `sleep` | same |
| `light_indoor`, `light_outdoor` | `ON`/`OFF` | `ON`/`OFF` |
| `current_limit` | FJZ only: `4 A`, `5 A`, `6 A`, `7 A`, `unlimited` | same |
| `bus_fault` | `ON`/`OFF`: no report for 90 s; also reported without a connection | – |

In Home Assistant: climate, two lights, room temperature, fan %, `Connected`, `Bus fault`. **`Current limit` only appears once the unit reports the value.**
A command has arrived when the unit reports the value back (the adapter asks again after 1 s). Without confirmation after 8 s: message in the log and the old state is sent again.

## 4. RS485 (`CA`, address 3)

| Function | Content | Write |
|---|---|---|
| `0x10` | on/off | 0/1 |
| `0x11` | mode: 0 cool, 1 heat, 2 fan, 3 auto, 4 dry (does not switch on) | 0..4 |
| `0x12` | target temperature, °C | 16..31 |
| `0x13` | fan: 0 low, 1 medium, 2 high, 3 turbo, 5 auto | same |
| `0x14` | sleep mode | 0/1 |
| `0x15`, `0x16` | light indoor, outdoor | 0/1 |
| `0x17` | current limit (FJZ only): 0..3 = 4..7 A, 7 = unlimited | same |
| `0x18` | room temperature, 0.1 °C | – |
| `0x19` | fan, % | – |

Meta functions (online, bus fault, write state) and frames: [BT_DEVICES.en.md](BT_DEVICES.en.md), [RS485.en.md](RS485.en.md).

## 5. Simulator

`tools/freshjet_sim` turns a **second adapter board** into an imitated FreshJet. Run the board on the bench, not on the LIN or RS485 bus.

```
tools/freshjet_sim/flash.sh /dev/ttyUSB1
```

Flashing and the way back work as with the [cool box simulator](COOLER_SIM.en.md): only into the unused OTA slot, **no `idf.py flash`**. The simulator prints its MAC at start.

| Command | Effect |
|---|---|
| `show` | all values and which are subscribed |
| `room 19.5` | set the room temperature (otherwise it moves every 10 s) |
| `set 3 1` | set a parameter (hex) to a value |
| `drop` | disconnect |
| `model fjx` / `model fjz` | without / with current limit (takes effect after `drop`) |
| `forget` | delete the stored bond (then reset the adapter, section 1) |
| `back` | start the adapter firmware |

Unlike the real unit the simulator accepts a bond at any time. It rests on the same assumptions as the adapter and does not show whether the real unit talks like this.
