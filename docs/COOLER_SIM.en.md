# Cool box simulator

[🇩🇪 Deutsch](COOLER_SIM.md) | [🇬🇧 English](COOLER_SIM.en.md)

A small firmware of its own (`tools/cooler_sim`) with which a **second adapter board** imitates a Truma Cooler C44 or C69. It lets you check `cooler_c44`/`cooler_c69` ([BT_COOLER.en.md](BT_COOLER.en.md))
without a cool box: connection, commands, heap, display in Home Assistant, bus fault.

> **The simulator rests on the same assumptions as the client.** It does not show whether the real cool box talks like this. It has not run on hardware yet.

Run the board on the bench, **not on the vehicle's LIN or RS485 bus** (the simulator does not drive these pins).

## 1. Flashing

In an ESP-IDF shell, with no serial monitor open:

```
tools/cooler_sim/flash.sh /dev/ttyUSB1
```

The script builds the simulator, checks the partition table on the board and writes **only** into the unused OTA slot. The running adapter firmware, bootloader and configuration stay. Only the older firmware
in the other slot is overwritten. **No `idf.py flash`** in `tools/cooler_sim`: it can overwrite the adapter slot and the bootloader.

**Back to the adapter:** enter `back` on the simulator, or `tools/cooler_sim/flash.sh /dev/ttyUSB1 back`. If something goes wrong, flash the adapter by USB as usual.

## 2. Testing

At start the simulator (115200 baud) prints its MAC and checks the handles. If it says `MISMATCH`, the adapter cannot understand it: please report the line.

On the adapter:

```
cfg set cooler_c44.mac <MAC of the simulator>
cfg set dev.cooler_c44 on
cfg save
reboot
```

| Input on the simulator | Effect |
|---|---|
| `status` | show the state |
| `on`, `off`, `turbo on`, `turbo off` | like a button on the box |
| `temp <°C> [zone]` | set the measured temperature |
| `set <°C> [zone]` | change the set temperature on the box |
| `mute on` / `mute off` | stop answering (bus fault after 30 s) |
| `drop` | cut the connection (the adapter reconnects) |
| `model c44` / `model c69` | change the model (before connecting) |
| `back` | back to the adapter firmware |

Commands received from the adapter appear as `command: …`. After a restart the simulator is a C44 again, switched off.
