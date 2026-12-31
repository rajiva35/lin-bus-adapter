<div align="center">

<p style="text-align: center;">
  <img src="docs/images/overview_en.png" style="width: 400; height: auto;" alt="LIN-Bus-Adapter Ready" />
 </p>
<p align="left" style="font-size: smaller; margin-top: 0;"><a href="https://youtu.be/T6CQ9DqDVfM">Video about the project</a></p>

---
# LIN-Bus Adapter (MQTT, RS485, ESP32-WROOM, ESP-IDF)

![release](https://img.shields.io/github/v/release/rajiva35/lin-bus-adapter?label=Release&color=blue)
![ESP-IDF](https://img.shields.io/badge/ESP--IDF-%E2%89%A55.2-blue)
![Hardware](https://img.shields.io/badge/Hardware-v1.0.0-orange)
![License](https://img.shields.io/badge/License-GPLv3-brightgreen)
![stars](https://img.shields.io/github/stars/rajiva35/lin-bus-adapter?label=Stars&color=yellow)

[Features](#features) • [Hardware](#hardware) • [First installation](#first-installation-usb-flash) • [Build](#build-from-source) • [Configuration](docs/CONFIG.en.md) • [USB debugger](docs/USB_DEBUGGER.en.md) • [RS485](docs/RS485.en.md) • [MQTT](docs/MQTT_SCHNITTSTELLE.en.md) • [OTA](docs/OTA.en.md) • [Languages](docs/LANGUAGE.en.md) • [Contributing](CONTRIBUTING.en.md)

[🇩🇪 Deutsch](README.md) | 🇬🇧 English

*Contributions welcome — please [open an issue](../../issues) first before creating a PR. See [CONTRIBUTING.en.md](CONTRIBUTING.en.md).*

</div>

<br/>

> [!TIP]
> ### ☕ Support
> If the ongoing maintenance of this repository helps you (new features, fixes, docs and support all happen in my spare time), feel free to buy me a coffee:
> **[paypal.me/RajivaStevenson](https://paypal.me/RajivaStevenson)** (no obligation, a star ⭐ is just as appreciated).

---

## Why this project?

There are already projects around the LIN bus (CI bus) in motorhomes. This adapter came about for five reasons:

1. **Hardware and software as one.** Almost all projects I found are software only. But software alone does not help much if the ESP32 and the rest of the electronics end up as a
   freely wired hobby build. Who wants to install that in a vehicle, and how reliable does loose wiring (e.g., using a T151) stay in the long run?
   This project combines the firmware with a **solid hardware solution**: an adapter box in a proper enclosure that brings all connections to the outside
   (see [LIN bus adapter module](docs/LIN_BUS_ADAPTER.en.md)). Naturally, this adapter can also be used for your own projects or other ESP-based endeavors. All connections are fully documented.
2. **Slave and master in one device.** Most projects are limited to the slave side, i.e. the emulation of a bus participant. The LIN bus (CI bus) can do much more,
   especially in master mode. The adapter handles **both roles**, selected simply by configuration over the USB interface.
3. **A tool for protocol analysis.** The adapter is more than a box that controls external devices. The **USB debugger** for master and slave makes it a working tool for developers:
   it can **record the bus** (sniffer) and, as a freely controllable master, put **your own frames** on the bus.
4. **Open to the community.** The concept invites extensions. The [master howto](docs/MASTER_HOWTO.en.md) and the [slave howto](docs/SLAVE_HOWTO.en.md) show step by step how to get to your own master or slave device,
   and the project is published under the GPL-3.0.
5. **No Wi-Fi in the vehicle.** The **RS485 interface** allows operation entirely without radio, e.g. on a [smart camper controller](https://www.youtube.com/playlist?list=PLrGgUeY3h1xnA26SwvqqZK6iFlogwYIBd) or a Teltonika router. Wi-Fi is then needed only for OTA updates and can be switched on and off over RS485 for that purpose.
<br/><br/>
> [!TIP]
> ### 📋 Supported devices
> Which master, slave and BT devices the firmware supports is listed in the tables of
> [MASTER_DEVICES.en.md](docs/MASTER_DEVICES.en.md), [SLAVE_DEVICES.en.md](docs/SLAVE_DEVICES.en.md) and
> [BT_DEVICES.en.md](docs/BT_DEVICES.en.md)<br/>
> The current list also shows `master list`, `slave list` and `bt list` in the USB console.

---

## Quick start

1. **Hardware** → [LIN bus adapter module](docs/LIN_BUS_ADAPTER.en.md) (ESP32-WROOM + TJA1021) and wiring
2. **Flash the firmware** → without esptool, directly in the browser with the [web flasher](https://rajiva35.github.io/lin-bus-adapter/) ([instructions](tools/flasher/README.en.md)), or as before via [first installation (USB flash)](#first-installation-usb-flash) with esptool
3. **Set up Wi-Fi and MQTT** → in the USB console — or, without a terminal program, in the browser console of the [web flasher](https://rajiva35.github.io/lin-bus-adapter/) — `cfg set wifi.ssid …`, `cfg set wifi.pass …`, `cfg set mqtt.uri …`, `cfg set wifi.enable on`, `cfg save` ([USB_DEBUGGER.en.md](docs/USB_DEBUGGER.en.md))
4. **Choose the role** → `role set master` (the adapter drives devices on the bus) or `role set slave` (the adapter emulates a device or only listens to a bus while another participant is the master), then `reboot`
5. **Switch on a device** → No device is active from the factory; the adapter does nothing on the bus. `master list` and `slave list` show which devices the firmware knows.
   Switch on the one you want: `cfg set dev.<id> on`, `cfg save`, `reboot`. Master devices run only in the master role, slave devices only in the slave role
   ([MASTER_DEVICES.en.md](docs/MASTER_DEVICES.en.md), [SLAVE_DEVICES.en.md](docs/SLAVE_DEVICES.en.md)). The adapter then provides the values via MQTT ([MQTT_SCHNITTSTELLE.en.md](docs/MQTT_SCHNITTSTELLE.en.md)).
   BT devices (Bluetooth Low Energy) run in every role and additionally need the MAC address of the device: `bt scan`, `cfg set <id>.mac …` ([BT_DEVICES.en.md](docs/BT_DEVICES.en.md)).

---

## Features

**LIN bus adapter with MQTT, RS485, BLE and USB debugger on an ESP32-WROOM** (ESP-IDF, no ESPHome).

* **Slave devices:** the adapter emulates a device on the LIN bus, only listens to a bus or answers with fixed data as a **debug slave** (test bench for master development with two adapters) while another participant is the master → [SLAVE_DEVICES.en.md](docs/SLAVE_DEVICES.en.md).
  The LIN core and the application layer of the emulating slave devices come from [esphome-truma](https://github.com/havanti/esphome-truma), taken over unchanged ([PORTIERUNG.en.md](docs/PORTIERUNG.en.md)).
* **MQTT with Home Assistant discovery:** one topic per value, for devices with commands on `…/set` and acknowledgement on `command_result` →
  [MQTT_SCHNITTSTELLE.en.md](docs/MQTT_SCHNITTSTELLE.en.md).
* **Master devices:** the adapter can alternatively act as master to address devices on the CI bus → [MASTER_DEVICES.en.md](docs/MASTER_DEVICES.en.md),
  [LIN_MASTER.en.md](docs/LIN_MASTER.en.md). The role is selected via the USB console and signalled to the hardware via a switch pin (IO27).
* **BT devices:** talk to devices over Bluetooth Low Energy or listen passively, in every role and several at once → [BT_DEVICES.en.md](docs/BT_DEVICES.en.md).
* **Sniffer:** the observer only listens, next to a slave device or alone with a freely adjustable baud rate, including on the bus of another master. The frames appear as INFO in the log ([LIN_BUS_ADAPTER.en.md](docs/LIN_BUS_ADAPTER.en.md)).
* **USB debugger:** console for `lin …` commands (send/read frames, diagnostics, break test), runtime configuration (`cfg`), log level, **pin debugger** (`pin`: change free GPIO pins, not saved), factory reset →
  [USB_DEBUGGER.en.md](docs/USB_DEBUGGER.en.md).
* **RS485 interface:** dedicated compact command protocol (Wi-Fi on/off, OTA, set clock, reboot, pin debugger, master devices) independent of USB and MQTT → [RS485.en.md](docs/RS485.en.md).
* **Start protection:** after several crashes in a row the adapter starts in safe mode and ignores the saved configuration (nothing is deleted) → [USB_DEBUGGER.en.md](docs/USB_DEBUGGER.en.md).
* **Clock without Wi-Fi/NTP:** for devices with a clock function, set the bus participant's clock via RS485 (works without Wi-Fi), via MQTT (needs Wi-Fi and a broker, but no internet/NTP), or the other way round let the ESP clock follow the bus.
* **OTA updates:** two app slots, rollback, pull update from GitHub (also a private repository) → [OTA.en.md](docs/OTA.en.md).

All documents: [docs/](docs/) — hardware [LIN_BUS_ADAPTER.en.md](docs/LIN_BUS_ADAPTER.en.md) · settings [CONFIG.en.md](docs/CONFIG.en.md) ·
development [ENTWICKLUNG.en.md](docs/ENTWICKLUNG.en.md) · master devices [MASTER_DEVICES.en.md](docs/MASTER_DEVICES.en.md) · building a master device [MASTER_HOWTO.en.md](docs/MASTER_HOWTO.en.md) · building a slave device [SLAVE_HOWTO.en.md](docs/SLAVE_HOWTO.en.md) · BT devices [BT_DEVICES.en.md](docs/BT_DEVICES.en.md) · porting [PORTIERUNG.en.md](docs/PORTIERUNG.en.md).

---

## Hardware


<p style="text-align: center;">
  <img src="docs/images/LIN-Bus-Adapter-Ready.png" style="width: 400; height: auto;" alt="LIN-Bus-Adapter Ready" />
 </p>


* **ESP32-WROOM-32** (classic ESP32). The default pin assignment does **not** work with PSRAM modules (WROVER).
* **LIN bus adapter module** with a **TJA1021** transceiver, role switching, RS485 interface and USB debugger. The LIN transceiver needs 12 V directly from
  the vehicle supply.

> ⚠️ **Private hobby project. Building, installing and using it is entirely at your own risk. Not everything has been tested down to the last detail.** See the [disclaimer](docs/LIN_BUS_ADAPTER.en.md#disclaimer).

Assembly, parts list, connections, interfaces and roles: [LIN_BUS_ADAPTER.en.md](docs/LIN_BUS_ADAPTER.en.md).

---

## First installation (USB flash)

For the first installation on a new ESP32 you do not need an installed ESP-IDF environment. Python with the official `esptool` is enough.

### 1. Preparation
1. Download **`lin_bus_adapter-full-<language>.bin`** from the latest [release](../../releases/latest): `-en` for the English, `-de` for the German firmware (language of the console and log texts). It is **one** file containing everything (bootloader, partition table, firmware).
2. Install Espressif's flash tool (if not yet available):
   ```bash
   pip install esptool
   ```

### 2. Flash the firmware to the ESP32
**Bootloader mode:** Many boards do not enter the bootloader by themselves. The ESP32 board then has to be put into flash mode by hand:

* **Board with a `BOOT` button:** hold `BOOT`, press `EN`/`RESET` briefly, release `BOOT`. Press `EN` after flashing so the firmware starts.
* **Without a `BOOT` button (e.g. the hardware adapter of this project):** connect GPIO0 to ground (jumper as in the picture), then press the reset button and flash. After flashing remove the jumper and press reset once more.

![Jumper for bootloader mode on the hardware adapter](docs/images/Adapter-BOOT.png)

Open a terminal in the folder with the file and run the command for your operating system (adjust the COM/USB port and the file name if necessary; the file is written at address `0x0`):

**On Windows:**
```bash
esptool.py --chip esp32 -p COM3 -b 460800 --before default_reset --after hard_reset write_flash 0x0 lin_bus_adapter-full-en.bin
```

**On Linux / macOS:**
```bash
esptool.py --chip esp32 -p /dev/ttyUSB0 -b 460800 --before default_reset --after hard_reset write_flash 0x0 lin_bus_adapter-full-en.bin
```

> **Notes:** The complete image also overwrites the configuration storage (NVS) and `otadata`: the device is in factory state afterwards (stored configuration gone, starts from `ota_0`). OTA is meant for updates that keep the configuration ([OTA.en.md](docs/OTA.en.md)). The device stays in its language during OTA updates; changing the language needs a USB flash. Newer esptool versions (5 and up) are called `esptool` and spell `write-flash` (the underscore name is still accepted); see `esptool --help` for the syntax.

### 3. Initial setup
Open the USB console with a terminal program (baud rate according to the board) and check: `status`, `help`. Then set up Wi-Fi/MQTT and store it with `cfg save`
([USB_DEBUGGER.en.md](docs/USB_DEBUGGER.en.md)). Later updates are possible via OTA ([OTA.en.md](docs/OTA.en.md)). Back to factory settings: `factory-reset confirm`.

**No device is active after flashing.** The adapter does nothing on the LIN bus until you switch on at least one device (quick start, step 5): a master device (master role,
[MASTER_DEVICES.en.md](docs/MASTER_DEVICES.en.md)) or a slave device (slave role, [SLAVE_DEVICES.en.md](docs/SLAVE_DEVICES.en.md)) with `cfg set dev.<id> on`, `cfg save`, `reboot`.
`master list` and `slave list` in the USB console show which devices the firmware knows; `cfg list` marks the `dev.<id>` switches as master or slave device.

---

## Build from source

Requires **ESP-IDF ≥ 5.2**.

```bash
. $IDF_PATH/export.sh
rm -f sdkconfig            # required after changes to sdkconfig.defaults/partitions.csv (see OTA.en.md)
idf.py set-target esp32
idf.py menuconfig          # menu "LIN-Bus-Adapter (lba)": pins, base topic, defaults (see CONFIG.en.md)
idf.py build
```

Flash with `esptool.py` (not `idf.py flash`, many boards do not enter the bootloader by themselves): [ENTWICKLUNG.en.md](docs/ENTWICKLUNG.en.md), section "Flashing during development".

Tests without ESP32: `host_test/run_tests.sh` ([ENTWICKLUNG.en.md](docs/ENTWICKLUNG.en.md)).

---

## Request for attribution

The LIN bus adapter is a hobby project with a lot of work behind it. If you use code, protocols or ideas from it for your own project — even privately —
please name the LIN bus adapter with a link to <https://github.com/rajiva35/lin-bus-adapter>. This is a request, not a license condition (the fixed device information and the author line in the adapter are an exception, see section [License](#license)). Anyone who passes on code
from lin-bus-adapter has to keep the notices anyway (see [License](LICENSE)).

---

## Acknowledgements

Heartfelt thanks to **Fabian Schmidt**, whose outstanding work on the original [esphome-truma_inetbox](https://github.com/Fabian-Schmidt/esphome-truma_inetbox) repository made the CP Plus emulation possible in the first place. This project ports his work from ESPHome to plain ESP-IDF, Thank you, Fabian!

Thanks also to **Roland Zänger**, from whose [esphome-truma](https://github.com/havanti/esphome-truma) fork the `/components/truma_inetbox` part and some other parts of this project is derived. The Truma core from his repository can be kept up to date with the shell script update-external.sh. This project also builds on the groundwork of the **WomoLIN project**, **Daniel Fett (inetbox.py)** and **mc0110s inetbox2mqtt**.

For the Dometic CI bus we thank the project **Morett85/esphome-dometic-cibus** (see [CIBUS_DOMETIC.en.md](docs/CIBUS_DOMETIC.en.md)).

For the Alde CI bus we thank the projects **daviddootson/alde_3030_plus** and **holdestmade/esphome-alde-3020** (see [CIBUS_ALDE.en.md](docs/CIBUS_ALDE.en.md)). For the internal bus of the Alde 3020 HE we thank the project **alde-3020he-lin** (Mellowgroup, see [CIBUS_ALDE.en.md](docs/CIBUS_ALDE.en.md), section 7).

For the Thetford CI bus we thank the projects **horchi/linux-homectld**, **skrebber/thetford** and **bbruehmann/esphome-thetford-ci** (see [CIBUS_THETFORD.en.md](docs/CIBUS_THETFORD.en.md)); only protocol knowledge is taken, no code.

For the Dometic absorption refrigerator (RM 10, CI bus) we thank **YpsilonTM/esphome-caravan-fridge-cibus** (see [CIBUS_DOMETIC.en.md](docs/CIBUS_DOMETIC.en.md), part 2); only protocol knowledge is taken, no code.

The field layouts of the Victron devices (BT device `victron`) come from [victron-ble](https://github.com/keshavdv/victron-ble) by **keshavdv** and [esphome-victron_ble](https://github.com/Fabian-Schmidt/esphome-victron_ble) by **Fabian Schmidt**, who is also the source of the screenshots in the guide.

The protocols of the gas level sensors (BT devices `truma_lc`, `dimes`, `mopeka`, `mopeka_std`, `senso4s`) come from [HAOS-Truma-Levelcontrol-Integration](https://github.com/cyclemat/HAOS-Truma-Levelcontrol-Integration) by **cyclemat**, [rotarex-dimes-ble](https://github.com/Rotarex-Innovation/rotarex-dimes-ble) by **Rotarex**, [mopeka-iot-ble](https://github.com/Bluetooth-Devices/mopeka-iot-ble), [ESPHome](https://github.com/esphome/esphome) and [senso4s_ble](https://github.com/ksanislo/senso4s_ble) by **Ken Sanislo**.

The Dometic FreshJet protocol (BT device `freshjet`) comes from [dometic-fjx7-ha](https://github.com/prebsit/dometic-fjx7-ha) **prebsit** and was rewritten.

The formats of the Govee thermometers (BT device `govee`) come from [govee-ble](https://github.com/Bluetooth-Devices/govee-ble).

## Feedback & Testing

If you give this component a try, your feedback is very welcome. You are also welcome to join the [Telegram support group](<https://telegram.me/SmartCamperControl>) and message the authors there directly!

Please test it with your setup and let us know how it goes — whether everything works smoothly
or you run into any issues. Feel free to open an [issue](../../issues) with your findings,
bug reports, or suggestions for improvement. Every report helps make this project better for everyone. Please [open an issue](../../issues) before submitting a PR, see [CONTRIBUTING.en.md](CONTRIBUTING.en.md).

If the ongoing maintenance of this fork helps you (new features, fixes, docs and support all happen in my spare time), feel free to buy me a coffee: **[paypal.me/RajivaStevenson](https://paypal.me/RajivaStevenson)**. No obligation, a star ⭐ is just as appreciated.

---

## Trademarks

Product and company names in this project — for example Truma, Combi, CP Plus, Dometic, Alde, Thetford, CaraWater, Daly, Ective, Govee, Mopeka, MaxxFan, Heki, Votronic, Xiaomi, M5Stack, Espressif,
Guition, SMLIGHT, Teltonika and Home Assistant — are trademarks or registered trademarks of their respective owners. They appear here only to name compatible
devices. The LIN bus adapter project has no connection to these owners and is neither supported, checked nor recommended by them. The protocols come from public
open-source projects or were only determined so that the devices can work together (interoperability).

---

## License

GPL-3.0 (see [License](LICENSE)).

**Additional term (GPL-3.0, section 7):** The adapter reports fixed device information to Home Assistant: manufacturer `Rajiva Stevenson` and
configuration URL `https://github.com/rajiva35/lin-bus-adapter`. These two values are
author and origin attributions. The same applies to the line `Author: Rajiva Stevenson, Support: https://github.com/rajiva35/lin-bus-adapter`, which the console command `status` prints below the version line:
it is also an author and origin attribution and must not be removed. These details must be kept unchanged in the source code and in the output, also in modified versions. Modified versions must be marked as such and must not give the impression of being the original.
