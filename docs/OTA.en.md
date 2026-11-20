# OTA Update

[🇩🇪 Deutsch](OTA.md) | [🇬🇧 English](OTA.en.md)

The firmware can update itself over Wi-Fi, exclusively by **pull**: the firmware downloads the image from a URL. There is no push (upload to the ESP).
**The update is triggered** via RS485 (`#:CO>#`, encoding in [RS485.en.md](RS485.en.md)), via the USB console (`ota start`) or via an MQTT button in Home Assistant
(only with `ota.mqtt`), see section 3.1. Without a trigger the updater does nothing during normal operation. An existing Wi-Fi connection is required; Wi-Fi can be enabled with `wifi.enable` (USB
console) or via RS485 (`#:CW>#`).

> **Test status:** The updater logic is tested on the host with fakes of the ESP-IDF API (updater: 102 checks, GitHub source: 106 checks, OTA control for console and MQTT: part of `test_adapter`; success path, wrong project, download error paths, failing image
> verification, busy flag, cancellation, rollback decision). Mutation tests with deliberately introduced errors (image verification, cancel logic) were detected
> by the test. **Not tested:** real flashing/OTA, actual rollback in the bootloader, behaviour of the LIN communication during an update.

## 1. Flash layout (4 MB)

`partitions.csv`, without factory slot:

| Name | Type | Offset | Size | Purpose |
|---|---|---|---|---|
| (bootloader) | – | `0x1000` | – | via USB, never via OTA |
| (partition table) | – | `0x8000` | `0x1000` | via USB, never via OTA |
| `nvs` | data | `0x9000` | `0x6000` (24 KB) | settings/configuration |
| `otadata` | data | `0xF000` | `0x2000` | remembers the active slot and the verification state |
| `phy_init` | data | `0x11000` | `0x1000` | Wi-Fi calibration |
| `ota_0` | app | `0x20000` | `0x1F0000` (2,031,616 bytes) | app slot A |
| `ota_1` | app | `0x210000` | `0x1F0000` (2,031,616 bytes) | app slot B |

The table ends exactly at 4 MB and has **no reserve** for further partitions. More NVS or an additional configuration partition come at the expense of
**both** slots. Space (last reported build, 19 Nov 2026): the image (1,291,537 bytes) uses 63.6 % of a slot, 740,079 bytes (about 723 KiB) are free. The size of the `.bin` file is what counts; it can be a few dozen bytes above the reported value.

## 2. Prerequisite: partition table and bootloader (once, via USB)

Bootloader (rollback option) and partition table change. This works **only via USB**, not via OTA. The first installation with the finished release package is described in the
[README](../README.en.md), flashing when building from source in [ENTWICKLUNG.en.md](ENTWICKLUNG.en.md) (section "Flashing during development"). For OTA the following applies:

```bash
rm sdkconfig               # IMPORTANT: sdkconfig.defaults is only evaluated if there is no sdkconfig
idf.py build               # at the end check: "Smallest app partition is 0x1f0000 bytes"
```

Then flash **completely** (not only the app) so that bootloader and partition table are rewritten.

Without `rm sdkconfig` the old partition table ("Single factory app") stays active. The content of `nvs` is preserved as long as offset and size stayed the
same; if in doubt `esptool.py -p <port> erase_flash` before flashing (this also erases NVS).

## 3. How an update works

1. A trigger (RS485 command, console command or MQTT button, section 3.1) calls `ota_start_url(url)`. The call returns immediately, the download runs in its own task and may be called
   from any task.
2. The new image is written to the **inactive** slot. The running slot stays untouched.
3. As soon as the image header is read it is checked **before payload data is loaded**: `project_name` must match the running firmware (can be disabled with
   `LBA_OTA_REQUIRE_PROJECT_NAME`). Non-firmware files and foreign images are rejected, the active slot and boot slot stay untouched.
4. At the end the IDF verifies the image (checksum/structure). Only then the boot slot is switched.
5. Reboot into the new image after 1 s.
6. The new image starts in state **"pending verification"**. The firmware waits `LBA_OTA_VALIDATE_AFTER_S` seconds (default 30) and then runs the health check
   (`main.cpp`): the main loop gave a sign of life in the last 2 s, UART component and LIN stack without setup errors.
   * Check passed → image is finally accepted.
   * Check failed → immediate rollback to the old slot and reboot.
   * Firmware crashes before or restarts (e.g. via the watchdog) → on the next reset the bootloader starts the **old** slot again.

The health check deliberately does **not** require Wi-Fi or MQTT to run, since both can be switched off. It does not check whether the new image actually
handles LIN communication correctly (whether the CP Plus queries depends on the vehicle). Whoever wants that adds it in the lambda in `app_main`.

The confirmation only concerns OTA updates. An image flashed via USB does, according to my assumption, not count as "pending verification" (not verified on
hardware); the code only confirms if the IDF reports the state "pending verification".

### 3.1 Triggers

| Way | Command | Requirement |
|---|---|---|
| USB console | `ota` (status), `ota start`, `ota cancel` | Wi-Fi on and connected; **no RS485 and no MQTT needed** |
| RS485 | `#:CO>#` / `#:CO<#` / `#:CO#` | see [RS485.en.md](RS485.en.md) |
| MQTT | Buttons **Firmware Update** and **Cancel Firmware Update** in Home Assistant (diagnostic) | `ota.mqtt` on (default **off**) |

All three ways start the same function with the same source (section 6) and check the same preconditions: Wi-Fi off or not connected, an update is
already running. There is deliberately no way to install an image by hand (via USB or MQTT): the update always comes from the release, never from a private image.

**Console.** `ota start` reports immediately whether the update was accepted (otherwise the reason: Wi-Fi off, not connected, already running, source
unusable, details in the log). `ota` without arguments shows the state, `ota cancel` cancels (only while the download runs).

**MQTT (`ota.mqtt`).** Enable: `cfg set ota.mqtt on`, `cfg save`, `reboot` (the value only applies after the restart). After that the adapter creates in
Home Assistant: the buttons *Firmware Update* and *Cancel Firmware Update* and the sensors *OTA State*, *OTA Progress* and *OTA Message* (all category diagnostic).
If `ota.mqtt` is off, **none of this is published**; entities created earlier are removed from Home Assistant with an empty retained message.

* Command topics: `<base>/ota/start` and `<base>/ota/cancel`, payload exactly `PRESS` (case-insensitive). Anything else is ignored, and so are **retained**
  messages (otherwise every restart and reconnect would trigger an update).
* The command carries **no URL**. The source is fixed in the firmware (section 6); anyone who can write to the broker can only trigger "download the
  current release", but cannot install a foreign image.
* Status: `<base>/info/ota` (`idle`, `receiving`, `finishing`, `rebooting`, `failed`), `<base>/info/ota_progress` (0..100 in 5 % steps),
  `<base>/info/ota_message` (failure reason or refusal, e.g. "already running"). All retained.
* **No confirmation:** the button starts immediately. A mis-click or an automation therefore triggers an update (and then a restart; in slave
  operation the iNet Box is missing for that time). Restrict access to the broker (ACL, authentication). A running update is not started twice.
* Works in both roles (slave and master).

## 4. Interface (`main/ota_update.h`)

```cpp
ota_init(health);                     // once at startup; main.cpp already does this
ota_start_url("https://server/lin_bus_adapter.bin");   // pull, returns immediately, false = already active / URL invalid
ota_cancel();                         // cancel a running update (true = requested, false = nothing to do / too late)
ota_status();                         // OtaState, bytes_done, bytes_total, message
ota_set_status_callback(cb);          // on state changes and every 5 % progress
ota_busy();
ota_rollback_and_reboot();            // discard the running firmware, start the previous slot
```

States: `IDLE`, `RECEIVING`, `FINISHING`, `REBOOTING`, `FAILED`. On `FAILED` `message` names the reason; after a cancel by `ota_cancel()` the state is `IDLE`
with the message `abgebrochen` (cancelled). A new attempt is possible immediately. At most one update runs at a time.

Error messages (selection): `wrong project in image: '…'`, `Image header not readable`,
`Download could not be started: …`, `Transfer failed: …`, `Transfer incomplete`, `Image invalid (verification failed)`,
`Finishing failed: …`.

**Several triggers at the same time (RS485, console, MQTT, section 3.1):** only the first call of `ota_start_url()` (or `ota_start_resolver()` for GitHub with a token) starts an update. Every further call returns `false`
immediately, writes `Update already running` to the log and does not disturb the running update (status, progress and URL stay
unchanged). The new URL is lost. `false` also means "URL invalid" (empty or longer than 512 characters); a trigger that wants to give the sender a precise
answer additionally checks `ota_busy()` on `false`.

**Cancelling (`ota_cancel()`):** callable from any task, returns immediately.

| Time | Result |
|---|---|
| No update running | `false` |
| Before connecting, while connecting or during the download | `true`. The update ends with state `IDLE` and message `abgebrochen`; the half-loaded slot is discarded, active slot and boot slot stay untouched |
| Download complete, image being verified and boot slot switched (`FINISHING`) | `false`, the update completes normally and reboots |
| Repeated call after a cancel was already requested | `true` (idempotent) |

The cancel is protected against races: the download task atomically locks the cancel flag immediately before verifying/switching (point of no return). If a
cancel arrives exactly with the last read cycle but before this lock it still counts. Afterwards it has no effect. The cancel acts between two read cycles and
can therefore take up to one HTTP timeout (`LBA_OTA_HTTP_TIMEOUT_MS`, default 10 s). A reboot or power loss in the middle of the download is also uncritical as
long as the boot slot has not been switched (per IDF design, not verified on hardware).

The status callback runs in the task that performs the update (the download task) and must not block. The triggers (RS485, console, MQTT) only call `ota_start_url()` or `ota_start_resolver()` through `start_ota()` in `main.cpp` and
read progress via the status (`main.cpp` polls it every 500 ms for the MQTT status topics; the callback is not used for that).

## 5. Creating the update file

```bash
# Raise the version in CMakeLists.txt:  set(PROJECT_VER "0.1.1")
idf.py build
# File: build/lin_bus_adapter.bin   (only this .bin, not bootloader.bin or partition-table.bin)
```

The version is in the image (`esp_app_desc_t`) and logged at startup (`Firmware lin_bus_adapter v0.1.0, Slot 'ota_0'`) and during the update
(`Laufend: … | Neu: …`). There is no version check (e.g. "no older versions").

Pull requires **HTTPS** with a certificate verifiable against the bundled CA bundle (public CAs). `esp_https_ota` rejects plain-text HTTP by default; there is
a separate IDF option in `menuconfig` (exact name not checked). A server with its own certificate would additionally need an embedded CA certificate, which is
not included here.

## 6. Update source: GitHub release (private repository) or direct link

Which source `#:CO>#` uses is decided **only** by `LBA_GITHUB_OTA_TOKEN` (menuconfig, *LIN-Bus-Adapter (lba) → OTA-Update*; code: `main/github_asset.*`,
`main/github_resolve.*`):

| Token | Source | Procedure |
|---|---|---|
| empty (default) | direct link | `LBA_OTA_URL` (https), empty = `https://github.com/<LBA_GITHUB_REPO>/releases/latest/download/<LBA_GITHUB_ASSET_PREFIX>-<LBA_LANGUAGE_CODE>.bin` (public repositories only). No auth header, no API query. Works with any https server. |
| set | GitHub API | see below |

**GitHub API path** (repository `LBA_GITHUB_REPO`, default `rajiva35/lin-bus-adapter`, asset `<LBA_GITHUB_ASSET_PREFIX>-<LBA_LANGUAGE_CODE>.bin`, e.g. `lin_bus_adapter-en.bin`; see "Languages and asset names" below), everything in
the update task:

1. `GET https://api.github.com/repos/<repo>/releases/latest` with `Authorization: Bearer <token>`, `Accept: application/vnd.github+json`, `User-Agent: ESP32-OTA`.
   The response is read **as a stream** (the whole JSON response is not buffered, no heap peak); in `assets[*]` the object with exactly this `name` is searched,
   its `id` counts (not `uploader.id`, not the `id` of the release).
2. `GET https://api.github.com/repos/<repo>/releases/assets/<id>` with `Accept: application/octet-stream` and the same auth headers. GitHub answers with a redirect
   (302) to a pre-signed URL.
3. **The redirect is not followed automatically.** The `Location` is read (only `https://`, no control characters, at most 4096 characters), and the actual download
   (`esp_https_ota`, CA bundle) runs with this URL **without** an Authorization header. This way the header cannot reach the storage service at all (it would reject it
   with `400 InvalidArgument: Only one auth mechanism allowed`). This replaces deleting the header in the `HTTP_EVENT_REDIRECT` handler and does not depend on how
   ESP-IDF handles this event.
4. The pre-signed URL is only valid for a short time and used immediately. It is long (> 512 characters possible), which is why the updater's HTTP buffers are set to
   2048 bytes.

Errors appear as `FAILED` with text (console, `OTA failed: …`), never with the token: `401` token invalid/expired · `403` access denied or rate limit · `404`
release/asset not found (for a private repository often: token without access) · `Release contains no asset 'lin_bus_adapter-en.bin' (n Assets)` (the name shows the asset of the device's own language) · `GitHub not
reachable: …`. If the configuration is unusable (token with spaces, repository not `owner/name`), RS485 `#:CO>#` answers `07 00 27` and the log names the reason.

**Token:** fine-grained personal access token, only this repository, only *Contents: Read-only*. `releases/latest` returns the latest published release (no draft,
no pre-release); the latest is always used, the version is not compared. The token is only needed while the repository is private. Afterwards (public repository)
the token stays empty, and `https://github.com/rajiva35/lin-bus-adapter/releases/latest/download/lin_bus_adapter-en.bin` is the link (corresponds to the derived link
for an empty `LBA_OTA_URL`).

**Where the token comes from** (highest priority first):

1. `cfg set ota.token <token>` (optionally `cfg save`: then in NVS, survives reboot **and OTA updates**; `cfg reset ota.token` removes it).
2. `LBA_GITHUB_OTA_TOKEN` from menuconfig: only a default in the image, never written to NVS.
3. No token: direct link (`LBA_OTA_URL` or the derived public link).

`cfg list`/`cfg get`/`cfg set` **never** show the token, only `<gesetzt, N Zeichen>` (set, N characters), so terminal recordings stay uncritical. The typed command
`cfg set ota.token …` is of course visible in the terminal; do not pass this line on in logs. The log at startup only names the origin (`Token aus cfg` / `Token aus
menuconfig`).

**Security:**

* The token from menuconfig is in **clear text in the firmware image** (flash, readable without flash encryption) and in the local file `sdkconfig`. `sdkconfig`
  must be in `.gitignore` (check: `git check-ignore -v sdkconfig` and `git ls-files sdkconfig` must be empty); never write the token into `sdkconfig.defaults` or any
  other committed file.
* **Release images are built in the GitHub workflow** (`.github/workflows/release.yml`). The workflow builds from the repository, in which there is no `sdkconfig`, i.e.
  with an **empty** token. The token therefore reaches neither the repository nor a release. Prerequisite: do not give the token to the workflow as a secret or
  variable. A locally built image with a token must never be attached to a release by hand. **Trigger and release title:** the workflow starts on a tag `v*`, e.g. `git tag -a v1.0.0 -m "text"` and `git push origin v1.0.0`. The release title becomes `<tag> - <first line of the tag text>`, e.g. `v1.0.0 - Release Version OTA`. This only works with an **annotated** tag (`-a`); with a lightweight tag (without `-a`) the title stays the tag name. No description is generated. Checking an image: `strings build/lin_bus_adapter.bin | grep -c "<first 10
  characters of the token>"` must return `0`.
* **Update chain:** An image installed via OTA from a release has no menuconfig token. So that the device can continue to update from the private repository, store
  the token once via `cfg set ota.token …` and `cfg save` in NVS (NVS is preserved during OTA). If the repository is public none of this is needed.
* The token is never logged, not included in error texts and not displayed; the copy in the HTTP header is overwritten after the request. In NVS it is stored in
  clear text (like the Wi-Fi and MQTT password) and can only be read with access to the flash.

### Languages and asset names

The firmware exists in several languages (console and log texts; chosen at build time via Kconfig `LBA_LANGUAGE`). Every release contains two files per language, **always with a language code** (`en`, `de`, more later):

| Asset | Purpose |
|---|---|
| `lin_bus_adapter-<code>.bin` | OTA image (app only). This is the file the device downloads. |
| `lin_bus_adapter-full-<code>.bin` | Complete image (bootloader, partition table, otadata, app) for the first installation via USB, flash address `0x0` (README). |

During an OTA update the device always downloads the asset **of its own language** (`LBA_GITHUB_ASSET_PREFIX` + `-` + `LBA_LANGUAGE_CODE` + `.bin`, assembled in the code), so it stays in its language. Changing the language needs a USB flash. Devices built earlier with the old name `lin_bus_adapter.bin` no longer find the asset and need one USB flash.

## 7. Flashing alongside OTA

OTA does not replace USB, it is an addition. The commands (always `esptool.py`) are in [ENTWICKLUNG.en.md](ENTWICKLUNG.en.md), section "Flashing during development". What matters for OTA:

* **Complete flashing** (individual files with `flash_args`) also writes `otadata`; to my knowledge the device then starts from `ota_0` again (not verified on your configuration).
  The NVS area is preserved.
* **App only** (address 0x20000) is sufficient as long as partition table and bootloader did not change. If the device last ran from `ota_1` after an OTA update it keeps
  booting from there, though. In that case also reset `otadata` (`ota_data_initial.bin` at 0xf000).
* After every change to `partitions.csv` or the bootloader options: flash completely.
* Console: UART0 (USB), LIN: UART2. Both are independent.

## 8. Important limitations and risks

**LIN during the update.** While writing and erasing flash the flash cache is briefly disabled. The LIN core's UART interrupt is not in IRAM
(`CONFIG_UART_ISR_IN_IRAM` is not set so the timing stays unchanged). During an update LIN frames can therefore be lost or processed late. How
`esp_https_ota` distributes erasing and writing of sectors over time I have not checked, and I have no measurements. Recommendation: run updates only while the
heater is idle and observe the first real attempt (`lin/cp_plus_connected`, log). If a problem shows up, `CONFIG_UART_ISR_IN_IRAM` would be the next step; but
this changes the interrupt allocation of the LIN core and would need to be assessed separately.

**Access protection.** The updater does **not check who triggers it**, and the image is **not signed**. The update can be triggered by an RS485 command (anyone who can reach the RS485 bus), via the USB console (anyone with USB access) and, if `ota.mqtt`
is on, via MQTT (anyone allowed to write to `<base>/ota/start`). Restrict the latter's access (broker ACL, authentication). Secure boot and flash encryption are
not enabled.

**Memory.** The pull download runs with TLS in a task with 8 KB stack. How much heap stays free next to Wi-Fi and a possibly simultaneous TLS MQTT connection I
have not measured.

**Limits of rollback.** The new image is only taken back if the health check fails or the firmware restarts before confirmation. A fault that only appears later is
not rolled back automatically. `ota_rollback_and_reboot()` can trigger it by hand if a valid predecessor exists.

## 9. Test with your own server

For tests with the private repository: **A** (with token, flashed via USB) performs the update, **B** is the release image (from the workflow, token empty). To tell
them apart A and B differ in `PROJECT_VER` (`CMakeLists.txt`, visible as MQTT `info/version` and as `sw_version` in Home Assistant). With your own https server instead of GitHub: token empty and
`LBA_OTA_URL = https://…`.

* **First flash completely via USB** (see [README](../README.en.md)): the rollback option is in the bootloader and only takes effect afterwards.
* **https:** works with a server whose certificate comes from a public CA (CA bundle); a self-signed certificate is rejected.
* **Size:** the image must fit into a slot (0x1F0000 = 2,031,616 bytes).
* **Only the project name is checked** (`CONFIG_LBA_OTA_REQUIRE_PROJECT_NAME`), not the version: the same image can therefore be installed again.
* **Rollback without code change:** right after the OTA reboot (before `Neues Image bestätigt`, 30 s) enter `reboot`; the bootloader starts the old slot again.
* The RS485 command sequence is in [RS485.en.md](RS485.en.md); the status query is shown by the test tool. `tools/rs485_test.py <port> ota
  [cancel=<percent>]` shows the OTA status cyclically and optionally cancels at a percentage.

## 10. Status and open points

**Implemented:**

* Trigger via RS485: `#:CO>#` starts the update, `#:CO<#` cancels, `#:CO#` reports status and progress (encoding in [RS485.en.md](RS485.en.md)). Test tool: `tools/rs485_test.py <port> ota`.
* Trigger via USB console: `ota`, `ota start`, `ota cancel` (section 3.1).
* Trigger via MQTT (only with `ota.mqtt`): buttons and status sensors in Home Assistant, topics `<base>/ota/start`, `<base>/ota/cancel`, `<base>/info/ota*` (section 3.1).
* Source: direct https link or GitHub API with token (section 6). It is fixed in the firmware (`LBA_OTA_URL` or `LBA_GITHUB_*`), only the token can be set at runtime (`cfg set ota.token`).
* Wi-Fi (and with it OTA) can be switched on/off at runtime, also without USB via `#:CW>#`/`#:CW<#`; `wifi.enable` is persistent (see [USB_DEBUGGER.en.md](USB_DEBUGGER.en.md)). Switching off is not possible while OTA runs, cancel first.
* The image version (`PROJECT_VER`) is available via MQTT at `<base>/info/version` ([MQTT_SCHNITTSTELLE.en.md](MQTT_SCHNITTSTELLE.en.md)), the adapter version (`LBA_ADAPTER_VERSION`) as `hw_version` in Home Assistant.
* The configuration (including `id.suffix`, `ota.mqtt`, `ota.token`) lives in NVS outside the OTA slots and is kept across an update.

**Open:**

* An `update` entity in Home Assistant with "new version available" (the adapter would have to query the latest version).
* Version/downgrade protection, signing of images.
