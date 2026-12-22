# Entwicklung: Projektaufbau, Namen, Tests

[🇩🇪 Deutsch](ENTWICKLUNG.md) | [🇬🇧 English](ENTWICKLUNG.en.md)

## Projektaufbau

Projektname (CMake): `lin_bus_adapter`, das Build-Ergebnis ist `build/lin_bus_adapter.bin`.

```
main/                         WLAN, SNTP, esp-mqtt, MQTT-Bridge, Home-Assistant-Discovery, Rollen, Konsole, RS485
  main.cpp                    app_main: LIN zuerst, dann WLAN/MQTT, Main-Loop-Task (Core 1)
  truma_bridge.*              Zustände ↔ Topics, Befehle ↔ Truma-Actions (kein ESP-IDF nötig, host-testbar)
  truma_bridge_discovery.cpp  HA-Discovery des Truma-Geräts (Slave)
  truma_rs485.*               RS485-Schnittstelle der iNet Box (`CS` Slave 1): Schnappschuss der Statusframes zum Lesen, Warteschlange der Schreibwünsche für die Hauptschleife (host-testbar)
  adapter_discovery.*         HA-Discovery des Adapter-Geräts (inkl. OTA-Entities mit ota.mqtt), gemeinsam für den Slave mit `inetbox` (TrumaBridge) und alle übrigen Fälle (MasterMqtt: Master, passiver Slave, Alde-Beobachter)
  adapter_identity.*          Kennung mit id.suffix (Base-Topic, Node-ID, Gerätename, Client-ID, Hostname), Suffix-Prüfung, host-testbar
  adapter_commands.h          Befehle an den Adapter selbst über MQTT (OTA-Button): nur "PRESS", nie retained, Ausführung in der Main-Loop
  ota_control.*               OTA starten/abbrechen für Konsole und MQTT (Vorbedingungen, Texte, Zustandswörter), host-testbar
  lba_version.h               LBA_ADAPTER_VERSION (Version des Adapters)
  mqtt_esp.*, wifi.*          Anbindung an esp-mqtt / WLAN+SNTP (wiederholt start-/stoppbar, SNTP sperrbar)
  net_control.*               WLAN/MQTT zur Laufzeit ein/aus (wifi.enable), host-testbar
  clock_ctl.*                 Uhr: Zeit setzen, Richtung CP Plus → ESP (clock.from_cp), host-testbar
  rs485_commands.*            RS485-Befehle CW (WLAN), CO (OTA), Ct (Uhr), CR (Neustart), CP (Pin-Debugger), CL (Busfehler), CM (Master-Geräte), CS (Slave-Geräte)
  pin_control.*, pin_hw.*     Pin-Debugger: Logik (host-testbar, Schutzliste, Pull/Pegel) und ESP-IDF-GPIO-Anbindung; Konsole `pin`, RS485 `CP`
  boot_guard.*, boot_store_nvs.*  Start-Schutz: Zähler der Fehlstarts (host-testbar) und NVS-Speicher (`lba_boot`/`cnt`), Safe Mode
  ota_update.*                OTA-Updater (nur Pull per HTTPS, Rollback-Bestätigung)
  github_asset.*, github_resolve.*  OTA-Quelle: direkter Link oder GitHub-API mit Token (Auswahl host-testbar, HTTP-Aufrufe in github_resolve.cpp)
  status_info.h               Formatierung für "status" (Task-Stacks, Netzzeile, IDF-Version), host-testbar
  json.h, mqtt_transport.h,   kleine Hilfsmodule: JSON-Builder für die Discovery, MQTT-Schnittstelle (Fake im Host-Test),
  mqtt_backoff.h, wifi_reason.h  Wartezeit/Klartext bei abgelehnter MQTT-Anmeldung, Klartext zum WLAN-Trennungsgrund
  config*.cpp                 Laufzeit-Konfiguration (NVS), cfg-Befehle
  role.*, console*.cpp,       Rollenwahl (NVS, IO27), USB-Konsole, Debug-Befehle, RS485-Parser und -Port,
  debug_commands.*, rs485*,   MQTT im Master-Betrieb
  master_mqtt.*
  master_registry.*, master_devices.*, master_commands.*  Registry der Master-Geräte (Descriptor, Schalter `dev.<id>`, Verträglichkeit), Tabelle der Geräte, Konsolenbefehl `master`
  slave_registry.*, slave_devices.*, slave_commands.*     Registry der Slave-Geräte (Descriptor, Schalter `dev.<id>`, höchstens ein Gerät aktiv), Tabelle der Geräte (`inetbox`, `alde_3020`, `alde_3030p`, `dbg_slave`; Art `TX_STACK`/`RX_ONLY`/`RESPONDER`), Konsolenbefehle `slave` und `slave resp`
  bt_types.*, bt_device.h, bt_registry.*, bt_devices.*   BT-Devices (dritte Kategorie, [BT_DEVICES.md](BT_DEVICES.md)): MAC, Schnittstelle `BtDevice`, Descriptor, Schlüssel, Wächter, Auswahl, Tabelle
  bt_host.*, bt_nimble.*, bt_commands.*                   BT-Host (Scan, Verbindungen, Backoff) hinter `BtLink`, NimBLE-Anbindung (nur ESP-IDF), Konsole `bt`
  ruuvi.*, ruuvi_proto.*                                  BT-Device `ruuvi` ([BT_RUUVI.md](BT_RUUVI.md)): Dekodierung der Ruuvi-Werbepakete (Format 5 und 3), Plätze, `Ca`, MQTT, Discovery
  tpms.*, tpms_proto.*                                    BT-Device `tpms` ([BT_TPMS.md](BT_TPMS.md)): drei Reifendruck-Formate, Plätze, `Ca`, MQTT, Discovery
  bt_cooler.*, bt_cooler_proto.*                          BT-Devices `cooler_c44`, `cooler_c69` ([BT_COOLER.md](BT_COOLER.md))
  discovery_memory*.*                                     Discovery-Merker: Löschnachrichten nur für früher Veröffentlichtes (Transport zwischen Sendern und MQTT-Client)
  lin_observer.*, lin_observer_port.cpp                Observer: Byte-Abgriff -> Ringpuffer -> Parser -> Log-Zeilen und Frame-Sink; Lese-Task ohne Slave-Gerät, mit Antwort-Zweig für den Debug-Slave (`lin_responder_rx_start`)
  (components/lin_slave) lin_responder.*             Debug-Slave: Header erkennen (Break, Sync, PID), feste Antworten mit Prüfsumme, Echo-Prüfung; reine Logik (host-getestet)
  master_device_mqtt.h        `MqttDevice`: MQTT-Schnittstelle eines Master-Geräts (Werte veröffentlichen, Befehle annehmen), allgemein
  rs485_device.h              `Rs485Device`: RS485-Schnittstelle eines Geräts (Funktionen lesen/schreiben, Schreibstatus), allgemein für Master- und Slave-Geräte (`CM`, `CS`)
  dometic_proto.*             Dometic-Kühlschrank, Protokoll als reine Funktionen (host-testbar)
  dometic_fridge.*, dometic_discovery.cpp  Dometic-Kühlschrank: Gerät (Status lesen, Schreiben mit SYNC-Impuls, MQTT) und HA-Discovery
  dometic_absorber*.*         Dometic-Absorber RM 10 (`dom_rm10`, nur lesen): Protokoll, Gerät, HA-Discovery
  thetford_proto.*, thetford_fridge.*, thetford_discovery.cpp  Thetford T2000/N4000 (`thet_t2000`, `thet_n4000`): Protokoll, Gerät, HA-Discovery
  alde_proto.*, alde_ci.*, alde_discovery.cpp  Alde-Heizung am CI-Bus als Master-Device (`alde_3020`, `alde_3030p`)
  alde_bus.*, alde_bus_mqtt.*  Alde-Beobachter: Dekoder des internen 9600-Baud-Busses (reine Funktionen) und Gerät (Werte, Verfügbarkeit, HA-Entities unter `<base>/slave/<id>/…`, RS485 `CS`, Zustand hinter einem Mutex)
  lin_edge.*, lin_edge_port.*, alde_tap.*  Beobachter-Eingang am Pin (`alde.tap_pin`, Master-Rolle): Flanken -> Bytes, ESP-Interrupt und Task, Pin-Prüfung
partitions.csv                4 MB: nvs, otadata, phy_init, ota_0, ota_1 (je 0x1F0000 = 1984 KB)
components/truma_inetbox/     LIN-Kern + Truma-Anwendungsschicht aus havanti/esphome-truma (tools/update-external.sh), unverändert
components/lin_slave/         Frame-Parser, Ringpuffer und Zeilenformat des Observers (nur Empfang), eigenständig
components/lin_master/        LIN-Master (Break, Frames, Diagnose-Transport, Break-Testwerkzeug), eigenständig
components/esphome_compat/    Dünne Shims für die wenigen ESPHome-Schnittstellen, die der Kern nutzt
                              (Logging, millis/micros, Component-Scheduler, CallbackManager, GPIO, UART-Wrapper)
host_test/                    Host-Tests und Syntaxchecks (ohne ESP-IDF lauffähig)
tools/                        rs485_test.py (RS485-Testclient), update-external.sh (Upstream laden, Patches anwenden, falls vorhanden:
                              --check, --make-patch), check_texts.* und check_doc_language.* (Sprachprüfungen, laufen in run_tests.sh)
docs/                         Dokumentation (Deutsch und Englisch)
```

Thread-Modell (wie unter ESPHome): die zwei LIN-Tasks laufen auf **Core 0** (UART-Event-Task Priorität 24, LIN-Event-Task Priorität 2), Main-Loop und
MQTT-Bridge auf **Core 1**. Befehle aus dem MQTT-Task werden an die Main-Loop übergeben, die Truma-Actions laufen also ausschließlich dort.
Die RS485-Befehle `Ct` rufen die Uhr-Steuerung aus dem RS485-Task auf (die Truma-Action setzt nur ein atomares Flag).

## Namen und Präfixe

| Bereich | Schema | Beispiel |
|---|---|---|
| Projekt, CMake, OTA-Projektname | `lin_bus_adapter` | `build/lin_bus_adapter.bin` |
| C++-Namespace (`main/`) | `lin_bus_adapter` | `lin_bus_adapter::TrumaBridge` |
| Kconfig und Makros | `LBA_` | `CONFIG_LBA_RS485_BAUD` |
| Truma-spezifische Kconfig | `LBA_TRUMA_` | `CONFIG_LBA_TRUMA_LIN_CHECKSUM_V2` |
| Log-Tags, Task-Namen, NVS-Namespaces | `lba_<modul>` | `lba_main`, `lba_wifi`, `lba_cfg` |
| Config-Schlüssel | `wifi.*`, `mqtt.*`, `slave.*`, `master.*`, `clock.*`, `ota.*`, `id.*`, `tz` | `slave.observer`, `master.baud` |
| MQTT-Basis, Hostname (Standard; mit `id.suffix` `_<suffix>`/`-<suffix>`) | `lin_bus_adapter`, `lin-bus-adapter` | `lin_bus_adapter/info/version` |

`lba` ist die Kurzform von `lin_bus_adapter`. Unverändert aus dem ESPHome-Projekt bleiben `namespace esphome::truma_inetbox`, `TRUMA_INETBOX_VERSION`,
`TRUMA_DEVICE` und alle `Truma*`-Klassen. Der Name `lin_bus_adapter` ist ein **Arbeitstitel** und bewusst vom späteren Produktnamen getrennt.
Markenrechtlich geprüft ist nichts.

**Versionen:**
- **Image-Version** (laufendes Binary): `PROJECT_VER` aus `CMakeLists.txt` → `esp_app_desc_t.version`, MQTT: `<Basis>/info/version`, Home Assistant `sw_version`.
- **Adapter-Version** (Hardware-Version): `LBA_ADAPTER_VERSION` in `main/lba_version.h`, Home Assistant `hw_version` (nicht auf MQTT).
- **Truma-Anwendungsschicht**: `TRUMA_INETBOX_VERSION` (MQTT: `<Basis>/slave/truma/info/version`).

## Flashen beim Entwickeln (esptool.py)

Geflasht wird mit `esptool.py`, nicht mit `idf.py flash` und nicht mit dem Flash-Button in VS Code: Viele Boards wechseln nicht selbst in den
Bootloader (keine DTR/RTS-Schaltung). **Bootloader-Modus von Hand** (mit `BOOT`-Taster oder per GPIO0-Brücke nach Masse beim Hardware-Adapter, siehe [README](../README.md), Abschnitt „Erstinstallation (USB-Flash)“), dann den Befehl
starten; nach dem Flashen Reset bzw. Brücke entfernen und Reset. Der Port in den Beispielen (`COM3`, `/dev/ttyUSB0`) ist anzupassen. In der PowerShell `"@flash_args"` in Anführungszeichen setzen.
Gebaut wird weiter mit `idf.py build`.

* **Vollständig (Bootloader, Partitionstabelle, otadata, App; NVS bleibt unberührt):** im Ordner `build`
  `esptool.py --chip esp32 -p COM3 -b 460800 write_flash "@flash_args"`. Die Datei `flash_args` erzeugt der Build mit den richtigen Adressen und
  Flash-Parametern. Der NVS-Bereich steht nicht darin, die gespeicherte Konfiguration bleibt also erhalten. Nach jeder Änderung an `partitions.csv` oder den
  Bootloader-Optionen vollständig flashen (und vorher `rm sdkconfig`, siehe [OTA.md](OTA.md)).
* **Ohne Overlay-Datei wird Englisch gebaut** (Kconfig-Vorgabe; das Build-Log zeigt „Firmware language: …“, `status` die Zeile `Firmware: … | Sprache …`).
* **Sprachvariante lokal bauen:** `sdkconfig` löschen und mit der Overlay-Datei der Sprache bauen, z. B. Deutsch: `idf.py -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.de" build`
  (Einstellung `LBA_LANGUAGE` im menuconfig). Release-Builds je Sprache macht der Workflow (`.github/workflows/release.yml`, Liste `lang`).
  Das Gesamtimage der Releases (`lin_bus_adapter-full-<code>.bin`) ist nur für die Erstinstallation durch Endnutzer; beim Entwickeln wird wie hier selektiv geflasht.
* **Nur die App (am schnellsten):** `esptool.py --chip esp32 -p COM3 -b 460800 write_flash 0x20000 build/lin_bus_adapter.bin`. Lief das Gerät zuletzt nach einem
  OTA-Update aus `ota_1`, startet es weiter von dort und nicht deinen neuen Build in `ota_0`. Dann zusätzlich die Slot-Auswahl zurücksetzen:
  `write_flash 0xf000 build/ota_data_initial.bin 0x20000 build/lin_bus_adapter.bin`.
* **Gespeicherte Konfiguration löschen:** Firmware-Befehl `factory-reset confirm`, oder nur den NVS-Bereich: `esptool.py -p COM3 erase_region 0x9000 0x6000`
  (Offset und Größe laut Partitionstabelle, [OTA.md](OTA.md) Abschnitt 1). Alles löschen: `esptool.py -p COM3 erase_flash`.
* esptool ab Version 5 schreibt Befehle und Optionen bevorzugt mit Bindestrich (`write-flash`, `no-reset`); die Schreibweise mit Unterstrich ist nach meinem Wissen
  weiter nutzbar, bitte bei deiner Version prüfen.

## Eigenes Master-Device bauen

Wie man für ein Gerät am LIN-/CI-Bus ein Master-Device baut, vom Protokoll (Reverse Engineering, Sniffer) über die Verifikation mit dem USB-Debugger bis zur C++-Klasse und den Host-Tests,
beschreibt das [MASTER_HOWTO.md](MASTER_HOWTO.md) am Beispiel des Dometic-Kühlschranks (Protokoll: [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md)). Das Howto wird beim Ausbau am echten Gerät **mitgepflegt**:
Wer einen Schritt am Gerät bestätigt oder eine Abweichung findet, trägt das dort (Deutsch und Englisch zusammen) und in der Protokolldatei des Geräts ein.
Das Gegenstück für Geräte, die der Adapter nur mitliest (Slave-Rolle, Beispiel: Alde-Heizung), ist das [SLAVE_HOWTO.md](SLAVE_HOWTO.md).

## Tests (ohne ESP32)

```bash
host_test/run_tests.sh            # Bridge, LIN-Slave, LIN-Master, RS485, Netz/RS485-Befehle, Konsole, Konfiguration, Master-Devices (Registry), Dometic-Kühlschrank, Pins/Start-Schutz, Uhr, MasterMqtt, Adapter-Kennung/OTA-Steuerung, GitHub-OTA, OTA
host_test/compile_core.sh 7       # LIN-Kern bei Log-Level 7 übersetzen (auch 0, 3, 5, 6)
host_test/syntax_check_main.sh    # Übersetzungscheck der ESP-IDF-Dateien gegen API-Stubs, je Sprache, mit -O2 und -Werror=format-truncation wie der IDF-Build (kein echter Build!)
tools/check_texts.sh             # Sprachtabellen: gleiche Texte und printf-Platzhalter in allen Sprachen (läuft auch in run_tests.sh), siehe LANGUAGE.md
tools/check_doc_language.sh      # Anleitungen: Konsolenmeldungen in der Sprache der Anleitung (läuft auch in run_tests.sh)
```

Der Host-Test der Bridge verwendet die **echte** `TrumaiNetBoxApp` und speist Heater-/Timer-/Aircon-Statusframes ein (Mapping der Topics,
Discovery-Inhalte, Befehle → Truma-Actions inkl. Timer-Staging, Uhr-Befehle, Fehlerpfade, Reconnect-Abgleich, HA-Neustart). Der LIN-Test schiebt
Break/Sync/PID-Bytefolgen durch den Kern und prüft die Antwort auf dem TX-Pfad inkl. Prüfsumme sowie das Verwerfen defekter Frames.

## Beitragen

Siehe [CONTRIBUTING.md](../CONTRIBUTING.md). Alle Dokumente liegen in Deutsch und Englisch vor und werden **gemeinsam** geändert.
