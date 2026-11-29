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
| LIN-Kern, Truma-App-Schicht | – | übernommen, unverändert (der Observer liegt außerhalb des Kerns, Abschnitt 3) |

## 2. Übernommen aus Upstream (belegt)

„Original“ ist hier das ESPHome-Projekt [havanti/esphome-truma](https://github.com/havanti/esphome-truma) (Roland Zänger), ein Fork von
[Fabian Schmidts esphome-truma_inetbox](https://github.com/Fabian-Schmidt/esphome-truma_inetbox). Die Dateien in `components/truma_inetbox/` stammen von dort und lassen
sich mit `update-external.sh` aktuell halten (Herkunft und Stand: `components/truma_inetbox/UPSTREAM.md`).

Alle 28 Dateien sind **byteidentisch** zum Original (`cmp`-Vergleich). Der frühere Observer-Patch am Kern (drei Dateien) wurde entfernt (Abschnitt 3). Damit sind LIN-Zustandsmaschine, Timeouts, Checksummen, Antwortlogik, UART-Konfiguration
(9600 8N2), Task-Prioritäten/-Kerne und Stackgrößen identisch zum Original.

Die ESPHome-Schnittstellen, die der Kern braucht, stellt `components/esphome_compat/` mit gleichem Verhalten
nach: `micros()`/`millis()` (32 Bit, überlaufend), `ESP_LOGVV/ESP_LOGV` (werden unterhalb des Log-Levels wie in
ESPHome komplett wegkompiliert — der Kern verlässt sich darauf), `CallbackManager`, `format_hex_pretty`,
Intervall-Scheduler (`set_interval`, `update()` alle 500 ms), `RealTimeClock::now()`.

## 3. Änderungen an übernommenem Code

### 3.1 Observer außerhalb des Kerns

Der Kern ist unverändert. Der Observer (mitgehörte LIN-Frames als INFO im Log) arbeitet daneben:

| Teil | Aufgabe |
|---|---|
| `components/esphome_compat` (UART-Shim) | Optionaler Abgriff `set_rx_tap`: jedes Byte, das der Kern aus dem UART-Treiber liest, wird zusätzlich samt Zeitstempel gemeldet (`read_array` und `peek_byte`, je Byte einmal). Ohne gesetzten Abgriff ist der Lesepfad wie im Original |
| `main/lin_observer.*` | legt die Bytes nicht blockierend in einen Ringpuffer (ist er voll, geht nur ein Beobachtungs-Byte verloren, nie ein Byte des Kerns), wertet ihn in der Main-Loop aus und gibt die Zeilen aus |
| `components/lin_slave` | Frame-Parser (Parität, Prüfsumme classic/enhanced/enhanced-np, Frame-Anfang `00 55 <PID>`), Ringpuffer und Zeilenformat; ohne Abhängigkeit zu ESP-IDF |
| `main/lin_observer_port.*` | ohne aktives Slave-Gerät: ein kleiner Lese-Task für den UART |

Aktualisieren und Konflikte: Hinweise am Anfang von `update-external.sh` (`--check` prüft nur; `--make-patch` ist nur nötig, wenn im Kern wieder eigene
Änderungen stehen). Der Kern übersetzt mit den Log-Level-Stufen 0, 3, 5, 6 und 7.

### 3.2 UART-Komponente

`components/esphome_compat` enthält die UART-Komponente, kopiert aus `components/uart` des Originals:

| Datei | Änderung | Grund |
|---|---|---|
| `uart_component_esp_idf.h` | `set_uart_num(uart_port_t)` ergänzt | UART-Nummer wird explizit gewählt |
| `uart_component_esp_idf.cpp` | Logger-Abgleich und Auto-Nummerierung (`next_uart_num`, beginnt bei UART0) entfernt, Nummer kommt aus `set_uart_num` | UART0 ist hier die Konsole; ESPHome-Logger existiert nicht |

Treiberinstallation, Pins, Parameter und Eventqueue sind nicht berührt.

## 4. LIN-Kern: gefundene Fehler

**Ich habe keinen Fehler gefunden, der eine Änderung rechtfertigt**, deshalb wurde die zeitkritische Kommunikation
nicht angefasst (der Kern ist unverändert). Beim Durchlesen fielen zwei Punkte auf, die ich bewusst **nicht** geändert habe:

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
| LIN-Bytestrom-Test (Break/Sync/PID, Heartbeat, Antwort + CRC, defekter Frame, falsche Parität) | ok (`host_test/run_tests.sh`), inklusive Byte-Abgriff für den Observer |
| OTA-Logik (`ota_update.cpp`, nur Pull) gegen Fakes der IDF-API | ok (Mutationstests bestanden) |
| Syntaxcheck `main.cpp`, `wifi.cpp`, `mqtt_esp.cpp`, `ota_update.cpp` gegen **eigene** API-Stubs | ok — prüft Tippfehler/Typen, **nicht** die tatsächliche ESP-IDF-API |
| Build mit echtem ESP-IDF | lokal vom Autor durchgeführt (zuletzt gemeldet: Image 1.291.537 Byte), hier nicht möglich |
| Test an ESP32 / CP Plus / Heizung, echtes OTA, echter Rollback | **nicht durchgeführt** |
| Test gegen echte Home-Assistant-Instanz | **nicht durchgeführt** (Discovery-JSON ist strukturell geprüft: Wohlgeformtheit, eindeutige `unique_id`, größte Nachricht 990 Byte) |

Am ehesten bei einem echten Build anzupassen: Signaturen der `esp-mqtt`-/`esp_netif_sntp`-Aufrufe in `mqtt_esp.cpp`
und `wifi.cpp` sowie der `esp_https_ota`-/`esp_ota_*`-Aufrufe in `ota_update.cpp`, falls eine IDF-Version abweicht.
(Der lokale Build des Autors lief zuletzt mit OTA, MQTT-Button und ID-Suffix durch; damit sind auch diese Dateien gegen eine echte IDF übersetzt, getestet ist am Gerät noch nichts davon.)
