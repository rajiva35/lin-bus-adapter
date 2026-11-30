# Firmware languages

[🇩🇪 Deutsch](LANGUAGE.md) | [🇬🇧 English](LANGUAGE.en.md)

The firmware prints its runtime texts (console, `help`, error messages, log) in the language chosen at build time. Available: **English (`en`)** and **German (`de`)**. There is no default language: you choose the language at the first installation (matching file from the release) and the device keeps it during OTA updates. This page explains how it is built and how to add a **new language** (section 3). German version: [LANGUAGE.md](LANGUAGE.md).

## 1. How it works

| Part | File | Purpose |
|---|---|---|
| Language choice | `main/Kconfig.projbuild` (menu *Language*) | `choice LBA_LANGUAGE` (one `LBA_LANGUAGE_<CODE>` per language) and `LBA_LANGUAGE_CODE` (e.g. `"en"`, follows the choice) |
| Text tables | `components/lba_text/include/lba_text_<code>.h` | one file per language, containing `#define LBA_T_<NAME> "..."` for every text |
| Selection at compile time | `components/lba_text/include/lba_text.h` | includes the matching table depending on `CONFIG_LBA_LANGUAGE_<CODE>` |
| Use in code | `main/`, `components/lin_master/` | instead of a string literal the code contains `LBA_T_<NAME>`, e.g. `ESP_LOGW(TAG, LBA_T_WIFI_STOPPED)` or `con.print(LBA_T_ROLE_SAVE_FAILED)` |
| Build overlay | `sdkconfig.defaults.<code>` | sets `CONFIG_LBA_LANGUAGE_<CODE>=y` for that language (one file per language, English included) |
| Release | `.github/workflows/release.yml` | builds an OTA image and a complete image per language (matrix `lang`) |
| Check | `tools/check_texts.sh` | compares all tables with each other (also runs in `host_test/run_tests.sh`) |
| Check of the guides | `tools/check_doc_language.sh` | checks that German guides (`*.md`) show the **German** and English guides (`*.en.md`) the **English** console messages; the command itself stays English (also runs in `run_tests.sh`) |

The `choice` in Kconfig technically needs a preset value (`LBA_LANGUAGE_EN`). It only applies to a local build without any overlay and is not a default language of the releases. The language that was built is shown by the build log ("Firmware language: …") and the `status` command (`Firmware` line).

Texts are macros containing a string literal. The compiler therefore still knows the printf formats (`-Wformat`), and languages that are not built cost no memory.

**Release assets.** Two files per language: `lin_bus_adapter-<code>.bin` (OTA image) and `lin_bus_adapter-full-<code>.bin` (complete image for the first installation via USB, address `0x0`). During an OTA update a device always downloads the asset **of its own language** (`LBA_GITHUB_ASSET_PREFIX` + `-` + `LBA_LANGUAGE_CODE` + `.bin`) and so stays in its language. Changing the language needs a USB flash. Details: [OTA.en.md](OTA.en.md), section "Languages and asset names".

## 2. What is translated and what is not

**Translated** are all texts the firmware prints for humans at runtime: console output and `help` lines, `cfg` notes and key descriptions, error and check messages, all `ESP_LOGx` messages of `main/` and `components/lin_master/`. The menu and help texts in the Kconfig files are English only and are not part of the tables.

**Not translated** is everything that is an interface: command names (`status`, `cfg`, `lin tx` ...), `cfg` keys (`wifi.ssid`), MQTT topics and payloads, Home Assistant entities, RS485 commands, the role names `master`/`slave`, the status names of the LIN master (`ok`, `timeout` ...). Third-party code stays as it is: `components/truma_inetbox/` (LIN core) and `components/esphome_compat/` print their English messages; the comments in the source are German.

**Input** is language neutral: `cfg set` accepts `on/off/1/0/true/false` and `an/aus/ja/nein` for switches in every language variant. A new language may add its own words in `main/config.cpp` (the switch parser) but does not have to.

### Rules for good texts

1. **Translate by meaning, not word by word.** Technical terms stay as developers know them: *stack, heap, debug, log, slot, image, token, broker, task, watchdog, panic, brownout, timeout, baud, break, delimiter, checksum* and the like. "Console stack: at least 4144 of 8192 bytes free" becomes, in German, "Console-Stack: mindestens 4144 von 8192 Byte frei", not a literal translation of "stack". Rule of thumb: if a developer of that language would expect the English word rather than the translation, keep the English word.
2. **Placeholders keep their order.** The arguments are fixed in the code; `%d` and `%s` must be neither swapped nor dropped. Please do not use positional specifiers such as `%1$s`. If the sentence structure needs a different order, rephrase the sentence. `tools/check_texts.sh` reports every deviation (count, kind, order).
3. **Line breaks at the start or end** (`\n`) and spaces at the edges (`" characters)"`) belong to the output formatting and stay. The script checks the `\n`.
4. **Short and factual**, in the style of the existing texts. Messages say what to do where possible (`cfg save`, `reboot`) and name commands and keys unchanged.
5. **UTF-8.** Special characters show up on the serial console only if the terminal supports UTF-8. For languages with other scripts, try it on the device first.
6. **Terms of the existing languages** (for orientation): Wi-Fi = WLAN, restart = Neustart (the command stays `reboot`), factory settings = Werkseinstellungen, saved/unsaved = gespeichert/ungespeichert, console = Konsole, network worker = Netzwerk-Worker, observer mode = Observer-Modus.

## 3. Adding a new language

Example: French, code `fr`. The code is the ISO 639-1 language code in lower case. It ends up in the file names of the release assets. **Five files** need to be touched, nothing else:

**Step 1: Kconfig** (`main/Kconfig.projbuild`, menu *Language*). Add an entry to `choice LBA_LANGUAGE`, and a line to `LBA_LANGUAGE_CODE` **before** `default "en"`:

```
        choice LBA_LANGUAGE
            ...
            config LBA_LANGUAGE_FR
                bool "Français"
        endchoice
        config LBA_LANGUAGE_CODE
            string
            default "de" if LBA_LANGUAGE_DE
            default "fr" if LBA_LANGUAGE_FR
            default "en"
```

**Step 2: text table.** Copy `components/lba_text/include/lba_text_en.h` to `lba_text_fr.h` and translate **only the values** (the text in quotes), never the macro names:

```
#define LBA_T_WIFI_STOPPED "Wi-Fi stopped"      ->   #define LBA_T_WIFI_STOPPED "Wi-Fi arrêté"
```

**Step 3: selection.** Add a branch in `components/lba_text/include/lba_text.h`:

```
#elif defined(CONFIG_LBA_LANGUAGE_FR)
#include "lba_text_fr.h"
```

**Step 4: overlay.** Create `sdkconfig.defaults.fr` in the project root containing `CONFIG_LBA_LANGUAGE_FR=y` (template: `sdkconfig.defaults.de`; every language has its own file).

**Step 5: release workflow.** Add the code to the matrix list in `.github/workflows/release.yml`: `lang: [en, de, fr]`. The workflow appends the overlay itself (`sdkconfig.defaults.<code>`), checks the language code after the build and publishes `lin_bus_adapter-fr.bin` and `lin_bus_adapter-full-fr.bin` together with the other languages. Important: the release is only created once **all** languages have been built.

Nothing else is needed: CMake (the `lba_text` component contains headers only), the host tests and the syntax check are language generic and pick up a new `lba_text_<code>.h` automatically. Optional: mention the language in the documents (README, this page).

### Checking

```bash
bash tools/check_texts.sh             # same texts and printf placeholders as English, no dead entries
bash tools/check_doc_language.sh     # console messages in the guides in the language of the guide
bash host_test/syntax_check_main.sh   # compiles the ESP files once per language (no substitute for a real IDF build)
bash host_test/run_tests.sh           # host tests (fixed to English, they call check_texts.sh too)
```

Building locally (delete an old `sdkconfig` first, otherwise the overlay values are not applied):

```bash
rm -f sdkconfig
idf.py -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.fr" build
grep LBA_LANGUAGE sdkconfig           # CONFIG_LBA_LANGUAGE_FR=y and CONFIG_LBA_LANGUAGE_CODE="fr"
```

Then look at `status`, `help`, `cfg list` and an error message (e.g. `cfg set wifi.enable maybe`) on the device: does the output look clean (special characters, column width, sentence structure)?

## 4. Changing or adding texts in the code

* **Never write a string literal for a text directly into the code.** Create a macro `LBA_T_<NAME>`: first in `lba_text_en.h`, then in every other language file (names start with the area: `LIN_`, `CFG_`, `CC_` (cfg command), `OTA_`, `NET_`, `WIFI_`, `MQTT_`, `GH_` (GitHub), `ST_` (status), `ROLE_` ...).
* Use as a format: `ESP_LOGW(TAG, LBA_T_MAIN_ROLE_SLAVE, uart, tx, rx);` To join with variables use `std::string(LBA_T_X) + value`, or two macros around the variable (`LBA_T_CFG_SAVE_KEY_A` + name + `LBA_T_CFG_SAVE_KEY_B`) when the variable sits in the middle of a sentence.
* Every macro must be used in the code and vice versa. `tools/check_texts.sh` reports missing, surplus and unused entries.
* **Host tests** check text fragments in English (`has("Usage: lin tx")`). Check text fragments in tests only where the text itself is part of the behaviour, and note: a negated test (`!has("...")`) silently becomes ineffective when a text changes, so look at the negated checks after text changes.
* If a text belongs to an interface (topic, key, command) it does **not** belong in the table.

## 5. Translating the documentation

The documents in `docs/` exist in German (`NAME.md`) and English (`NAME.en.md`). In the German documents everything the German firmware prints is in German (messages, example output), in the English documents in English, each exactly as the firmware prints it. When a text in `lba_text_<code>.h` changes, it has to be updated in the documents of that language too (search `docs/` for the old text). Further languages of the documentation are independent of the firmware language and not planned at the moment.
