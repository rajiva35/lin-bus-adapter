# Flash the firmware in your browser (no esptool needed) and configure it

[🇩🇪 Deutsch](README.md) | [🇬🇧 English](README.en.md)

This page writes the LIN-Bus-Adapter firmware to the ESP32 directly in the browser — without an installed esptool and without ESP-IDF. And it can do more: the integrated **USB console** also lets you configure the adapter directly in the browser afterwards (Wi-Fi, MQTT, role, devices) — without a terminal program. It flashes the complete image (`lin_bus_adapter-full-<language>.bin`, flash address `0x0`) from the latest [GitHub release](../../../releases/latest), i.e. exactly the file that is also used for the USB flash in the [README](../../README.en.md#first-installation-usb-flash).

## Requirements

- **Chrome or Edge** on a desktop computer (these browsers ship the Web Serial API that ESP Web Tools uses for flashing). Firefox and iOS are not supported.
- The ESP32 must be put into **bootloader mode** (see step 2 below) — just like for the USB flash with esptool.

## How to flash

1. Open <https://rajiva35.github.io/lin-bus-adapter/> in Chrome/Edge and connect the adapter to the computer via USB.
2. **Bootloader mode:** On boards with a `BOOT` button, hold `BOOT`, tap `EN`/`RESET`, release `BOOT`. On this project's hardware adapter (no `BOOT` button), bridge GPIO0 to ground and press reset:

   ![Bridge for bootloader mode on the hardware adapter](../../docs/images/Adapter-BOOT.png)

3. Pick the firmware language (at the top of the page; the default is English — it decides the language of the console and log texts; a language change is only possible via a USB flash, including here).
4. Click **Flash firmware** and select the ESP32's serial port in the browser dialog. ESP Web Tools asks before flashing whether the flash memory should be erased — answer “Yes” for the first installation.
5. After flashing, remove the bridge or release `BOOT` and press `EN`/`RESET` so the firmware starts.

Then continue as after the USB flash in the README: open the USB console (`status`, `help`), set up Wi-Fi/MQTT, pick the role and enable a device (see the quick start in the README). No terminal program is needed for this: the flash page itself has a console below the flash section (“USB console — connect directly”) — connect there and type the commands right in the browser.

## Notes

- **The configuration is erased.** The complete image also overwrites the configuration storage (NVS) and `otadata` — afterwards the adapter is in factory state (no device active, boot from `ota_0`). This is the same behaviour as the USB flash with esptool from the README. For an update that keeps the configuration, use OTA ([OTA.en.md](../../docs/OTA.en.md)): after the first installation here, continue with `ota start`, RS485 or the MQTT button.
- **Always the latest release is flashed.** The page shows the version it will flash. A specific older release cannot be selected on this page — download the file from that release and flash it with esptool instead.
- **USB console directly in the browser.** Below the flash section there is a standalone console (115200 baud, like the firmware's USB console): connect and configure exactly as in a terminal (`cfg set …`, `cfg save`, `reboot`, `status`, `help`) — without esptool and without flashing first. The *Reset adapter* button restarts the ESP (only takes effect if the USB bridge routes DTR/RTS to the chip).
- **The flashing wizard is in English.** ESP Web Tools has no German translation of its dialog texts yet — the firmware itself comes in the language selected above. The decisive steps in the wizard: *Connect* (pick the serial port), *Install* (confirm the installation, *Erase device* first if desired), then wait for *Installation complete!* This note is also shown on the flash page itself, right below the button.
- **Fallback:** Without Chrome/Edge, the proven way is esptool from Python ([README, first installation](../../README.en.md#first-installation-usb-flash)).
