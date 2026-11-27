# Portierungsnotizen

[🇩🇪 Deutsch](PORTIERUNG.md) | [🇬🇧 English](PORTIERUNG.en.md)

## 1. Was wurde geändert?

| Bereich | Original | Hier |
|---|---|---|
| Flash-Aufteilung | – | 4 MB, zwei OTA-Slots à 0x1F0000 (1984 KB), Rollback (`partitions.csv`, siehe [OTA.md](OTA.md)) |
| Ziel-Hardware | ESP32-S3 (Beispiele auch für `esp32dev`) | ESP32-WROOM-32 (`CONFIG_IDF_TARGET="esp32"`) |
| Framework | ESPHome (ESP-IDF darunter) | reines ESP-IDF ≥ 5.2, CMake-Projekt |
| Schnittstelle | ESPHome-Entities (sensor, climate, number, select, …), API, YAML | MQTT: ein Topic je Wert, Befehle auf `…/set`, HA-Discovery |
| WLAN/Zeit | ESPHome `wifi`, `time` | `esp_wifi` mit Reconnect (+ optionales Zweitnetz), SNTP, POSIX-Zeitzone |
| LIN-Kern, Truma-App-Schicht | – | übernommen, nur der Observer-Log ist gepatcht (Abschnitt 3) |

## 2. Übernommen aus Upstream (belegt)

„Original“ ist hier das ESPHome-Projekt [havanti/esphome-truma](https://github.com/havanti/esphome-truma) (Roland Zänger), ein Fork von
[Fabian Schmidts esphome-truma_inetbox](https://github.com/Fabian-Schmidt/esphome-truma_inetbox). Die Dateien in `components/truma_inetbox/` stammen von dort und lassen
sich mit `update-external.sh` aktuell halten (Herkunft und Stand: `components/truma_inetbox/UPSTREAM.md`).

Beim Portieren waren alle 28 Dateien **byteidentisch** zum Original (`cmp`-Vergleich). Seit dem Observer-Patch (Abschnitt 3) sind es **25 identische Dateien und drei
gepatchte** (`LinBusListener.cpp`, `LinBusListener.h`, `LinBusLog.h`). Damit sind LIN-Zustandsmaschine, Timeouts, Checksummen, Antwortlogik, UART-Konfiguration
(9600 8N2), Task-Prioritäten/-Kerne und Stackgrößen identisch zum Original.

Die ESPHome-Schnittstellen, die der Kern braucht, stellt `components/esphome_compat/` mit gleichem Verhalten
nach: `micros()`/`millis()` (32 Bit, überlaufend), `ESP_LOGVV/ESP_LOGV` (werden unterhalb des Log-Levels wie in
ESPHome komplett wegkompiliert — der Kern verlässt sich darauf), `CallbackManager`, `format_hex_pretty`,
Intervall-Scheduler (`set_interval`, `update()` alle 500 ms), `RealTimeClock::now()`.

## 3. Änderungen an übernommenem Code

### 3.1 Observer-Patch (`patches/truma_observer_log.patch`)

Ziel: Der Observer-Modus (Sniffer) soll mitgehörte LIN-Frames zur Laufzeit ausgeben. Im Original gibt es die Frame-Ausgabe nur, wenn der Kern mit Log-Level
VERBOSE übersetzt ist. Der Patch betrifft drei Dateien, jede Stelle ist mit `// LBA:` markiert:

| Datei | Änderung |
|---|---|
| `LinBusLog.h` | Die Felder von `QUEUE_LOG_MSG` (`current_data_valid`, `message_source_know`, `message_from_master`) sind immer vorhanden; Makro `LBA_LOG_FRAMES` |
| `LinBusListener.cpp` | Die zwei Stellen, die einen Frame in die Log-Queue legen, tun das zusätzlich bei `observer_mode_` zur Laufzeit. `process_log_queue` gibt im Observer Frames, Header ohne Antwort und unvollständige Frames als **INFO** aus |
| `LinBusListener.h` | Log-Queue von 6 auf 32 Plätze (der Sniffer braucht Reserve bei dichtem Verkehr) |

Ohne Observer ändert sich das Verhalten nicht (eine einzelne `bool`-Abfrage). Aktualisieren und Konflikte: Hinweise am Anfang von `update-external.sh`
(`--check` prüft nur, `--make-patch` erzeugt den Patch nach einem manuellen Zusammenführen neu). Der Kern übersetzt mit den Log-Level-Stufen 0, 3, 5, 6 und 7.

### 3.1a Vorschlag, nicht angewendet: Fehlerzähler im Kern (`vorschlag_truma_stats_errors.patch`)

Im Slave gibt es keine firmware-eigene Busfehler-Erkennung: Der Kern meldet Prüfsummen-/ID-Paritätsfehler nur als Eintrag in der privaten Log-Queue und verwirft UART-Fehlerereignisse
(`uartEventTask_` behandelt nur `UART_DATA` und `UART_BREAK`). Der Vorschlag ist ein zweiter, kleiner Patch (11 neue Zeilen in `LinBusListener.h`, `LinBusListener.cpp`,
`LinBusListener_esp_idf.cpp`), der nur **zählt** und das Verhalten nicht ändert: `get_crc_error_count()` (drei Stellen: ID-Parität, Prüfsumme Klassisch, Prüfsumme Erweitert) und
`get_uart_error_count()` (UART-Ereignisse `UART_PARITY_ERR`, `UART_FIFO_OVF`, `UART_BUFFER_FULL`). Er liegt **nicht** in `patches/`, weil `update-external.sh` dort alles anwendet.
Geprüft: Der Patch lässt sich mit `git apply -p1 -C1 --ignore-whitespace` auf den aktuellen Stand anwenden und zählt im Host-Test (`test_lin`) eine falsche Prüfsumme und eine falsche
ID-Parität, gültige Frames nicht. **Nicht geprüft:** das UART-Ereignis (der Host-Test kennt die Ereignisschlange nicht; der Host-Stub `uart_event_type_t` braucht die drei Werte), die
Anwendung nach `truma_observer_log.patch` auf dem Upstream-Stand (kein Netz) und ob der ESP-IDF-Treiber diese Ereignisse mit der Standardmaske tatsächlich meldet (nach meiner Erinnerung ist
die Frame-Fehler-Unterbrechung nicht aktiv; ein Break selbst ist ein Rahmenfehler, ein Zähler dafür wäre ohnehin wertlos). Die Firmware-Seite (nicht gebaut): ein Fehlerpin-Ersatz für
`set_fault_pin()`, dessen `digital_read()` bei mehr als N neuen Fehlern in T Sekunden Low liefert; der Kern setzt daraus `get_lin_bus_fault()` selbst.

### 3.2 UART-Komponente

`components/esphome_compat` enthält die UART-Komponente, kopiert aus `components/uart` des Originals:

| Datei | Änderung | Grund |
|---|---|---|
| `uart_component_esp_idf.h` | `set_uart_num(uart_port_t)` ergänzt | UART-Nummer wird explizit gewählt |
| `uart_component_esp_idf.cpp` | Logger-Abgleich und Auto-Nummerierung (`next_uart_num`, beginnt bei UART0) entfernt, Nummer kommt aus `set_uart_num` | UART0 ist hier die Konsole; ESPHome-Logger existiert nicht |

Treiberinstallation, Pins, Parameter und Eventqueue sind nicht berührt.

## 4. LIN-Kern: gefundene Fehler

**Ich habe keinen Fehler gefunden, der eine Änderung rechtfertigt**, deshalb wurde die zeitkritische Kommunikation
nicht angefasst (der Observer-Patch betrifft nur die Log-Ausgabe). Beim Durchlesen fielen zwei Punkte auf, die ich bewusst **nicht** geändert habe:

1. `uartEventTask_` behandelt nur `UART_DATA` und `UART_BREAK`. Ereignisse wie FIFO-Überlauf oder voller
   Treiberpuffer werden nicht behandelt (kein Flush). Bei 9600 Baud, 256-Byte-Puffer und Priorität 24 ist das
   unwahrscheinlich, aber nicht ausgeschlossen, wenn der Core 0 lange blockiert wird.
2. In `read_lin_frame_()` ist `uint8_t buf;` nicht initialisiert und wird bei fehlgeschlagenem `read_byte` nur in
   Log-Nachrichten gelesen. Ohne Auswirkung auf die Logik.

## 5. Beobachtungen zum Wechsel S3 → klassischer ESP32

* Das Original enthielt bereits ESP32-(`esp32dev`)-Beispiele mit denselben Pins (TX 17, RX 16) und derselben
  UART-Konfiguration; der UART-Treiberpfad ist nicht chipspezifisch.
* **Nicht verifizierbar ohne Hardware:** das Break-Verhalten des UART-Blocks des klassischen ESP32 (der Kern
  erwartet Break als 0x00-Byte im FIFO plus `UART_BREAK`-Event, siehe Kommentar im Kern). Das gilt gleichermaßen
  für die frühere ESPHome-Version auf `esp32dev`; hier ist es nur nicht neu geprüft.
* `CONFIG_FREERTOS_HZ=1000` ist in `sdkconfig.defaults` gesetzt. Der Kern wartet mit `pdMS_TO_TICKS(1)`; bei der
  IDF-Standardeinstellung 100 Hz wäre das 0 Ticks. ESPHome stellt ebenfalls auf 1000 Hz.
* Nicht gesetzt (bewusst, um das Zeitverhalten nicht zu verändern): `CONFIG_UART_ISR_IN_IRAM`. Falls LIN-Fehler
  beim Flash-Zugriff auftreten (z. B. bei NVS-Schreibzugriffen — diese gibt es hier zur Laufzeit nicht), wäre das
  eine Option.

## 6. Verhalten gegenüber der ESPHome-Version

| Thema | Unterschied |
|---|---|
| Timer-Parameter | ESPHome: Template-Entities mit `restore_value` (Flash). Hier: gestagt im RAM, beim ersten Status aus dem CP Plus geladen; bei aktivem Timer folgt die Anzeige dem CP Plus. Energiemix im Timer ist wählbar (Beispiel: fest Diesel). |
| Entities | Statt YAML-Konfiguration legt die Bridge Entities **automatisch** per HA-Discovery an; Heizung/Timer/Uhr erst nach der Geräteliste, Klimaanlage nur wenn gemeldet. |
| Select-Werte | Kleingeschrieben und ohne Leerzeichen: `eco`, `boost`, … statt `Eco`/`Boost`; `mix_1`, `electric_2`, … statt `Mix 1`, `Electric 2`. |
| Energiemix-Select | `gas`/`diesel` je nach Heizungstyp (`combi6d` = Diesel), `mix_1`, `mix_2`, `electric_1`, `electric_2`. |
| `unknown` | Nicht verfügbare Zahlen sind `unknown` (ESPHome: NaN). |
| Befehlsquittung | Neu: `command_result`. |
| Retained Befehle | Werden ignoriert (siehe Schnittstellen-Doku). |

### Zuordnung ESPHome-Entity → Topic

| ESPHome | Topic |
|---|---|
| Sensor `CURRENT_ROOM_TEMPERATURE` / `CURRENT_WATER_TEMPERATURE` | `heater/room/current_temperature` / `heater/water/current_temperature` |
| Sensor/Number `TARGET_ROOM_TEMPERATURE` / `TARGET_WATER_TEMPERATURE` | `heater/room/target_temperature` / `heater/water/target_temperature` (+`/set`) |
| Number `ELECTRIC_POWER_LEVEL` | `heater/electric_power_level` (+`/set`) |
| Select `HEATER_FAN_MODE` / `HEATER_ENERGY_MIX` | `heater/fan_mode` / `heater/energy_mix` (+`/set`) |
| Climate Room / Water | `heater/room/{mode,fan_mode,target_temperature}`, `heater/water/{mode,target_temperature}` (+`/set`) |
| Binary Sensor `HEATER_ROOM`, `HEATER_WATER`, `HEATER_GAS`, `HEATER_DIESEL`, `HEATER_MIX_1/2`, `HEATER_ELECTRICITY`, `HEATER_HAS_ERROR` | `heater/room_active`, `water_active`, `energy_gas`, `energy_diesel`, `energy_mix_1/2`, `energy_electric`, `has_error` |
| Binary Sensor `TIMER_ACTIVE`, `TIMER_ROOM`, `TIMER_WATER` | `timer/active`, `timer/room_active`, `timer/water_active` |
| Binary Sensor `CP_PLUS_CONNECTED` (gleiche 90-s-Logik) | `lin/cp_plus_connected` |
| Sensor `HEATING_MODE`, `ENERGY_MIX`, `OPERATING_STATUS`, `HEATER_ERROR_CODE` | `heater/heating_mode_raw`, `energy_mix_raw`, `operating_status(_text)`, `error_code` |
| Aircon Number/Select/Climate | `aircon/…` |
| Aircon-Auto Number/Climate/Binary Sensor | `aircon_auto/…` |
| Action `timer.activate` + Template-Entities + Skript | `timer/…/set`, `timer/active/set` |
| Action `clock.write_time` / Button | `clock/sync/set` (neu: `clock/set_time/set`, `clock/from_cp/set`) |
| Text Sensor Version | `info/version` |

## 7. Nicht portiert

* `components/truma_cooler` (separate Komponente für den Kühlschrank/Cooler).
* `time`-Plattform `TrumaTime` (stellt die ESP-Uhr nach der CP-Plus-Uhr): als Plattform nicht portiert, die Funktion gibt es aber als Einstellung
  `clock.from_cp` (CP Plus stellt die ESP-Uhr, SNTP wird dann nicht benutzt). Standard ist die Gegenrichtung: SNTP stellt die ESP-Uhr, die Bridge
  stellt die CP-Plus-Uhr. Die Uhr lässt sich außerdem ohne NTP per MQTT setzen, und ohne WLAN per RS485.
* ESPHome-Automationen/Trigger (`on_heater_message`) und alles, was nur in den Beispiel-YAMLs steht
  (Skripte, `api`, `ota`, `logger`, Webserver, Status-LED, …).
* **OTA-Auslöser:** Der OTA-Updater (siehe [OTA.md](OTA.md), Abschnitt 3.1) lässt sich per RS485 (`#:CO>#`), USB-Konsole (`ota start`) und per MQTT-Button (nur mit `ota.mqtt`) auslösen. Offen: eine `update`-Entity in Home Assistant mit „neue Version verfügbar“ (der Adapter müsste dafür die neueste Version abfragen).
* TLS-Client-Zertifikate (nur Server-Prüfung über das CA-Bündel).

## 8. Teststatus

| Prüfung | Ergebnis |
|---|---|
| LIN-Kern + Shims übersetzen (Log-Level 0, 3, 5, 6, 7) | ok (eine Warnung `unused-but-set`, im Original identisch) |
| Bridge-Host-Test (echte `TrumaiNetBoxApp`) | ok (`host_test/run_tests.sh`) |
| LIN-Bytestrom-Test (Break/Sync/PID, Heartbeat, Antwort + CRC, defekter Frame, falsche Parität) | ok (`host_test/run_tests.sh`), inklusive Observer-Frame-Ausgabe |
| OTA-Logik (`ota_update.cpp`, nur Pull) gegen Fakes der IDF-API | ok (Mutationstests bestanden) |
| Syntaxcheck `main.cpp`, `wifi.cpp`, `mqtt_esp.cpp`, `ota_update.cpp` gegen **eigene** API-Stubs | ok — prüft Tippfehler/Typen, **nicht** die tatsächliche ESP-IDF-API |
| Build mit echtem ESP-IDF | lokal vom Autor durchgeführt (zuletzt gemeldet: Image 1.291.537 Byte), hier nicht möglich |
| Test an ESP32 / CP Plus / Heizung, echtes OTA, echter Rollback | **nicht durchgeführt** |
| Test gegen echte Home-Assistant-Instanz | **nicht durchgeführt** (Discovery-JSON ist strukturell geprüft: Wohlgeformtheit, eindeutige `unique_id`, größte Nachricht 990 Byte) |

Am ehesten bei einem echten Build anzupassen: Signaturen der `esp-mqtt`-/`esp_netif_sntp`-Aufrufe in `mqtt_esp.cpp`
und `wifi.cpp` sowie der `esp_https_ota`-/`esp_ota_*`-Aufrufe in `ota_update.cpp`, falls eine IDF-Version abweicht.
(Der lokale Build des Autors lief zuletzt mit OTA, MQTT-Button und ID-Suffix durch; damit sind auch diese Dateien gegen eine echte IDF übersetzt, getestet ist am Gerät noch nichts davon.)
