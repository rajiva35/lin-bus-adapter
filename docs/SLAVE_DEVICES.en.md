# Slave devices

Slave devices are devices the adapter **emulates** on the LIN bus while another participant is the master. The first and so far only one is the
**iNet Box emulation** (id `inetbox`): the adapter registers as an iNet Box at the Truma CP Plus. The counterpart for devices the adapter drives itself as master is described in
[MASTER_DEVICES.en.md](MASTER_DEVICES.en.md).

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

Ids are unique across **master and slave devices together**, because `dev.<id>` is a shared namespace. An id has 1..11 characters from `a-z 0-9 _` and starts
with a letter (the key may have at most 15 characters, `dev.` takes 4).

## 2. Without an active slave device the adapter is passive

If the adapter runs in the **slave** role but no slave device is enabled, it does nothing on the LIN bus: no LIN stack, IO27 stays high-impedance and the bus
driver (`LBA_LIN_CS_PIN`) sleeps. Wi-Fi, MQTT, RS485, USB console and OTA keep running as in master operation without devices. There is no notice for this,
neither in the log nor in `status`.

**Important after an update:** Until now an adapter in the slave role always started the iNet Box emulation. It now has to be switched on once
(`cfg set dev.inetbox on`, `cfg save`, `reboot`). Until then the adapter is passive and the iNet Box values in Home Assistant stay as they were. This also applies in
**safe mode** (the defaults apply there, so all devices are off).

The LIN line (baud rate, stop bits, checksum) is set by the slave device itself and cannot be configured. The keys `slave.baud`, `slave.stop` and
`slave.checksum` only apply to the observer without an active slave device (section 5); with an active slave device they stay stored but have no effect, and `cfg set` points this out (like `master.*` with an active master device). `clock.from_cp` only takes effect while `dev.inetbox` is on and the adapter
started as a slave.

## 3. Console command `slave`

```
slave                  all slave devices of the firmware
slave list             same as above
slave list <id>        one device with its setting (key dev.<id>)
```

For each device the command shows id, name, version, the fixed LIN line (baud rate, stop bits, checksum) and the **state**:

| State | Meaning |
|---|---|
| `off` | switch off, device does not run |
| `active` | running since the start and stays on after a reboot |
| `active, off after reboot` | still running, but switched off (`cfg set dev.<id> off`) |
| `on, active after reboot` | switched on, starts at the next reboot |
| `on, not started (adapter does not run as slave)` | master role selected or the adapter runs as master |
| `on, not started (slave device <id> is active)` | several are on in NVS, another one comes first in the table |

The command works in both roles, since it shows firmware data. The line shown is the one the device actually uses. For `inetbox` the checksum is `enhanced-np`
(Kconfig default `LBA_TRUMA_LIN_CHECKSUM_V2`: master frames with the PID without parity bits, slave frames enhanced) or `classic` (`_V1`).

## 4. Home Assistant and MQTT

The entities of the iNet Box emulation and its topics under `<base>/slave/truma/…` (the topic name stays `truma`) exist only while `dev.inetbox` is on and the adapter runs as a slave. When you switch the device
off, the adapter does **not** remove its entities from Home Assistant automatically (the heater and air-conditioner entities are only created at runtime, from
what the CP Plus reports). You can delete them in Home Assistant by hand.

## 5. Observer

The observer (`slave.observer on`, reboot) only reads a LIN bus along and prints every frame as INFO in the log (format: [LIN_BUS_ADAPTER.en.md](LIN_BUS_ADAPTER.en.md)).

* **With an active slave device** it runs next to it and uses the line of the device. It does not change the device's operation or MQTT.
* **Without an active slave device** it owns the UART and uses `slave.baud`, `slave.stop` and `slave.checksum` (`classic`, `enhanced` or `enhanced-np`). The bus
  driver is on, nothing is sent. This is the way to record a foreign bus ([USB_DEBUGGER.en.md](USB_DEBUGGER.en.md), "Setting up observer / sniffer").
