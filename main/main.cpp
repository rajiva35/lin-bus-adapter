// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

// lin_bus_adapter: LIN-Bus-Adapter auf ESP32 (ESP-IDF, kein ESPHome) mit wählbarer Rolle.
//
//   Rolle SLAVE   Truma iNet-Box-Emulation (LIN-Slave) mit MQTT-Bridge zum CP Plus
//   Rolle MASTER  LIN-Master mit Debugger (USB-Konsole), später Geräte mit eigenen MQTT-Topics
//
// Die Rolle wird beim Start gewählt (NVS "lba_role"/"role", Standard aus Kconfig) und über IO27 an die LIN-Hardware gemeldet
// (High = Master, hochohmig = Slave). Ein Wechsel erfordert einen Neustart. Rollenunabhängig laufen WLAN, MQTT, OTA,
// die USB-Konsole (UART0) und die RS485-Schnittstelle (UART1).
//
// Aufbau (siehe README.md, docs/LIN_BUS_ADAPTER.md):
//   LIN-Kern + Truma-Anwendungsschicht  components/truma_inetbox  (unverändert aus dem ESPHome-Projekt)
//   ESPHome-Shims                       components/esphome_compat
//   LIN-Master                          components/lin_master
//   MQTT-Bridge (Slave)                 main/truma_bridge*.cpp      MQTT (Master): main/master_mqtt.*
//   WLAN/SNTP/esp-mqtt                  main/wifi.cpp, main/mqtt_esp.cpp, Ein/Aus zur Laufzeit: main/net_control.*
//   Konsole/Debugger, RS485             main/console*.cpp, main/debug_commands.cpp, main/rs485*.cpp (Befehle: rs485_commands.*)
#include <atomic>
#include <cstdlib>
#include <functional>
#include <mutex>
#include <ctime>
#include <string>
#include <vector>

#include "esp_app_format.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_idf_version.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include <sys/time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#include "TrumaiNetBoxApp.h"
#include "esphome/components/time/real_time_clock.h"
#include "esphome/components/uart/uart_component_esp_idf.h"
#include "esphome/core/hal.h"
#include "adapter_commands.h"
#include "adapter_identity.h"
#include "boot_guard.h"
#include "boot_store_nvs.h"
#include "clock_ctl.h"
#include "config.h"
#include "freshjet.h"
#include "config_apply.h"
#include "config_commands.h"
#include "config_nvs.h"
#include "console_port.h"
#include "debug_commands.h"
#include "discovery_memory_nvs.h"
#include "heap_mark.h"
#include "log_persist.h"
#include "lin_master.h"
#include "lin_scheduled.h"
#include "master_commands.h"
#include "master_devices.h"
#include "lin_frame_parser.h"
#include "lin_edge_port.h"
#include "lin_observer.h"
#include "lin_observer_port.h"
#include "lin_responder.h"
#include "alde_bus_mqtt.h"
#include "alde_tap.h"
#include "alde_ci.h"
#include "master_mqtt.h"
#include "slave_commands.h"
#include "bt_commands.h"
#include "bt_devices.h"
#include "bt_host.h"
#include "bt_nimble.h"
#include "mqtt_fanout.h"
#include "slave_devices.h"
#include "mqtt_esp.h"
#include "github_asset.h"
#include "github_resolve.h"
#include "net_control.h"
#include "ota_control.h"
#include "ota_update.h"
#include "update_mode.h"
#include "pin_control.h"
#include "pin_hw.h"
#include "role.h"
#include "status_info.h"
#include "rs485_commands.h"
#include "rs485_port.h"
#include "truma_bridge.h"
#include "lba_version.h"
#include "wifi.h"
#include "lba_text.h"

using namespace esphome;
using namespace esphome::truma_inetbox;
using namespace lin_bus_adapter;

static const char *const TAG = "lba_main";

// Objekte leben für die gesamte Laufzeit. App und UART werden wie unter ESPHome erst in app_main angelegt
// (ihre Konstruktoren erzeugen FreeRTOS-Queues).
// --- Slave
static uart::IDFUARTComponent *s_uart = nullptr;
static EspGpioPin s_tx_pin(CONFIG_LBA_LIN_TX_PIN, EspGpioPin::OUTPUT);
static EspGpioPin s_rx_pin(CONFIG_LBA_LIN_RX_PIN, EspGpioPin::INPUT_PULLUP);
static time::RealTimeClock s_rtc;
static TrumaiNetBoxApp *s_app = nullptr;
static TrumaBridge *s_bridge = nullptr;
static LinObserver s_obs;                  // Observer (slave.observer): liest den Bus mit, Zeilen als INFO (lin_observer.h)
static bool s_obs_on = false;              // Observer läuft (neben einem Slave-Gerät oder allein)
static const char *const OBS_TAG = "lin_observer";
static ClockControl *s_clock = nullptr;  // nur im Slave-Betrieb (siehe clock_ctl.h)
// --- Master
static lin::LinMaster *s_master = nullptr;
static MasterMqtt *s_master_mqtt = nullptr;
static bool s_edge_on = false;               // Flanken-Eingang des Alde-Beobachters läuft (Master-Rolle, alde.tap_pin)
static int s_tap_pin = -1;                   // GPIO dieses Eingangs
static std::string s_tap_id;                 // Kennung des Alde-Geräts, für das er läuft
static AldeBusDevice *s_alde_bus = nullptr;  // Alde-Beobachter (interner Bus): Slave-Device der Art RX_ONLY (Slave-Rolle) oder Pin-Eingang (Master-Rolle)
static bool s_alde_fault_on = false;         // der Beobachter läuft und seine Frist zählt (zum globalen Busfehler, <base>/slave/<id>/lin/bus_fault)
struct MqttDev {
  std::string id;
  MqttDevice *mqtt;
  lin::MasterDevice *dev;  // für den Busfehler des Geräts (<base>/master/<id>/lin/bus_fault)
};
static std::vector<MqttDev> s_mqtt_devices;  // aktive Master-Geräte mit MQTT
struct Rs485Dev {
  uint8_t id;  // feste Adresse für #:CM (MasterDeviceDesc::rs485_id)
  Rs485Device *dev;
};
static std::vector<Rs485Dev> s_rs485_slaves;       // aktive Slave-Geräte mit RS485-Schnittstelle (#:CS), gefüllt wie s_rs485_devices; höchstens eines
static std::vector<Rs485Dev> s_rs485_devices;  // aktive Master-Geräte mit RS485-Schnittstelle (vor dem Start des RS485-Ports gefüllt, danach nur gelesen)
// Feste RS485-Adresse (#:CS) des Slave-Geräts mit dieser Kennung, 0 = keine (SlaveDeviceDesc::rs485_id)
static uint8_t slave_rs485_id(const std::string &id) {
  for (const SlaveDeviceDesc *d : slave_device_table())
    if (d != nullptr && id == d->id)
      return d->rs485_id;
  return 0;
}
static MasterSelection s_master_boot_sel;          // Auswahl der Master-Geräte beim Start (master_registry.h)
static MasterCommandContext s_master_cmd;          // Befehl "master"
static lin::LinResponder s_responder;               // Debug-Slave (dbg_slave): Tabelle der festen Antworten
static bool s_responder_on = false;                 // der Debug-Slave läuft (Lese-Task gestartet)
static SlaveSelection s_slave_boot_sel;            // Auswahl der Slave-Geräte beim Start (slave_registry.h)
static SlaveCommandContext s_slave_cmd;            // Befehl "slave"
static bool s_slave_inetbox = false;                 // Slave-Gerät inetbox läuft (LIN-Stack, TrumaBridge); sonst ist die Slave-Rolle passiv
// --- BT-Devices (dritte Gerätekategorie, bt_registry.h): unabhängig von der LIN-Rolle, in jeder Rolle und neben einem Slave-Gerät
struct BtRun {
  const BtDeviceDesc *desc;
  std::unique_ptr<BtDevice> dev;
  Rs485Device *rs485;  // nullptr = keine RS485-Schnittstelle
};
static BtTable s_bt_table;                     // Geräte dieser Firmware; leer, wenn Bluetooth nicht zum Build gehört
static BtSelection s_bt_boot_sel;              // Auswahl beim Start
static std::vector<BtRun> s_bt_devs;           // aktive BT-Devices (vor dem Start der Tasks gefüllt, danach nur gelesen)
static BtHost *s_bt_host = nullptr;            // nullptr = Bluetooth nicht im Build
static size_t s_bt_max_conn = 0;               // gleichzeitige Verbindungen (LBA_BT_MAX_CONN, begrenzt vom Stack)
static BtCommandContext s_bt_cmd;              // Befehl "bt"
static MasterMqtt *s_bt_mqtt_only = nullptr;   // Slave mit iNet Box: eigene MQTT-Instanz nur für BT-Devices (set_devices_only); sonst nullptr
static std::vector<Rs485Dev> s_rs485_bt_rw;    // BT-Devices mit Kommandos (#:CA)
static std::vector<Rs485Dev> s_rs485_bt_ro;    // BT-Devices nur mit Daten (#:Ca)
static std::vector<CfgKey> s_cfg_keys;             // Schlüsseltabelle: feste Schlüssel + dev.<id> je Master-Gerät
#if CONFIG_LIN_MASTER_BREAK_TESTER
static lin::ScheduledFrame *s_hdr = nullptr;  // Break-Test ("lin hdr"), läuft im Master-Task
static lin::ScheduledFrame *s_rep[DebugContext::kRepeatSlots] = {};  // "lin repeat": wiederholte Aufträge, laufen im Master-Task
#endif
// --- gemeinsam
static NvsConfigStore s_cfg_store;
static Config *s_cfg = nullptr;  // Laufzeit-Konfiguration (NVS), siehe config.h
static EspMqttTransport s_transport;
// Die Sender veröffentlichen über s_mqtt: es lässt Discovery-Löschungen nur für früher Veröffentlichtes durch.
static NvsDiscoveryStore s_disc_store;
static DiscoveryMemory s_mqtt(&s_transport, &s_disc_store, CONFIG_LBA_HA_DISCOVERY_PREFIX);
static NetControl *s_net = nullptr;          // WLAN/MQTT zur Laufzeit ein/aus (wifi.enable), siehe net_control.h
static MqttListener *s_mqtt_listener = nullptr;
static std::string s_mqtt_base_topic;
static AdapterIdentity s_identity;      // Topics, Node-ID, Client-ID, Hostname (Standard aus der Kconfig + id.suffix), siehe adapter_identity.h
static AdapterCommands s_adapter_cmds;  // Befehle an den Adapter selbst über MQTT (OTA), nur mit ota.mqtt
static bool s_ota_mqtt_poll = false;    // ota.mqtt an: OTA-Zustand in der Main-Loop auf MQTT melden
static void ota_mqtt_poll();
static NvsBootStore s_boot_store;       // Zähler der Fehlstarts (Start-Schutz), siehe boot_guard.h
static BootGuard *s_boot_guard = nullptr;
static bool s_safe_mode = false;        // dieser Start ignoriert die gespeicherte Konfiguration und Rolle
static PinControl *s_pins = nullptr;    // Debugger: freie GPIO-Pins ändern (Konsole "pin", RS485 "CP"), siehe pin_control.h
static LinRole s_requested = LinRole::SLAVE;
static LinRole s_active = LinRole::SLAVE;
static std::atomic<uint32_t> s_loop_alive_ms{0};  // Lebenszeichen der Main-Loop für den OTA-Gesundheitscheck
static std::function<void(const std::string &, const std::string &)> s_set_info;  // Info-Topics (rollenabhängig)
#if CONFIG_LBA_ENABLE_CONSOLE
static Console *s_console = nullptr;
static DebugContext s_debug;
#endif
#if CONFIG_LBA_ENABLE_RS485
static Rs485Dispatcher s_rs485_dispatcher;
static Rs485Port *s_rs485 = nullptr;
#endif

// Laufzeit-Log-Level: eine Skala, die von ESP-IDF (esp_log_level_t): 0 none, 1 error, 2 warn, 3 info, 4 debug, 5 verbose.
// Die Konsole (log level …) und der Standard (LBA_LOG_DEFAULT_LEVEL) verwenden dieselben Zahlen.
// Davon getrennt ist LBA_LIN_CORE_LOG_LEVEL (ESPHome-Skala, Übersetzungszeit): welche Meldungen der LIN-Kern überhaupt enthält.
// tag leer = alle Komponenten, der Netzwerk-Stack bleibt bei INFO. Sonst nur dieser Tag.
// IDF-Komponenten, die bei debug/verbose das Log fluten und nichts zur Fehlersuche beitragen (phy_comm meldet alle 100 ms „not implemented“, nvs und
// event jede Einstellung/jeden Handler). Sie bleiben bei INFO, solange niemand einen Tag ausdrücklich setzt (log level debug <tag>).
static const char *const kQuietTags[] = {"wifi", "wifi_init", "esp_netif_handlers", "mqtt_client", "transport_base", "esp-tls", "mbedtls", "phy_init",
                                         "esp_netif_lwip", "phy_comm", "nvs", "event", "esp_netif_objects", "wifi_init_default", "efuse"};
// Bei info (Normalbetrieb) sieht man nur die Meldungen des Adapters; fremde Komponenten melden nur Warnungen und Fehler.
static const char *const kForeignTags[] = {"NimBLE", "BTDM_INIT", "coexist", "wifi", "wifi_init", "wifi_init_default", "esp_netif_handlers", "esp_netif_lwip",
                                           "esp_netif_objects", "phy_init", "phy_comm", "pp", "net80211", "mqtt_client", "transport_base", "esp-tls", "mbedtls",
                                           "nvs", "event", "efuse", "gpio", "intr_alloc", "outbox", "main_task"};
static void set_tag_levels(esp_log_level_t lvl) {
  if (lvl == ESP_LOG_INFO) {
    for (const char *t : kForeignTags)
      esp_log_level_set(t, ESP_LOG_WARN);
  } else if (lvl > ESP_LOG_INFO) {
    esp_log_level_set("NimBLE", ESP_LOG_INFO);
    for (const char *t : kQuietTags)
      esp_log_level_set(t, ESP_LOG_INFO);
    if (lvl == ESP_LOG_DEBUG)
      esp_log_level_set("outbox", ESP_LOG_INFO);  // erst bei verbose
  }
}

static void apply_log_level(int l, const std::string &tag) {
  const esp_log_level_t lvl = (esp_log_level_t) (l < 0 ? 0 : (l > 5 ? 5 : l));
  if (!tag.empty()) {
    esp_log_level_set(tag.c_str(), lvl);
    return;
  }
  esp_log_level_set("*", lvl);
  set_tag_levels(lvl);
}

// ---------------------------------------------------------------- Master
#if CONFIG_LBA_LIN_CS_PIN >= 0
// CS-/SLP-Pin des LIN-Treibers (z. B. SLP_N des TJA1021), gilt für Master und Slave (gleiche Kconfig-Werte).
static EspGpioPin s_cs_pin(CONFIG_LBA_LIN_CS_PIN, EspGpioPin::OUTPUT,
#ifdef CONFIG_LBA_LIN_CS_PIN_INVERTED
                           true
#else
                           false
#endif
);
#endif

#if CONFIG_LBA_LIN_FAULT_PIN >= 0
// Fault-Pin (beide Rollen): Ausgang, der den globalen Busfehler anzeigt (Master: ein Gerät meldet TIMEOUT, CHECKSUM, ECHO_ERROR oder UART_ERROR;
// Slave: Truma meldet sich nicht oder Setup-Fehler des LIN-Stacks, TrumaBridge::bus_fault()). Invertiert: High = Fehler (die LED an GPIO 2 leuchtet), nicht invertiert: Low = Fehler.
// EspGpioPin::digital_write(true) legt "kein Fehler" an den Pin, false "Fehler".
static EspGpioPin s_fault_out(CONFIG_LBA_LIN_FAULT_PIN, EspGpioPin::OUTPUT,
#ifdef CONFIG_LBA_LIN_FAULT_PIN_INVERTED
                              true
#else
                              false
#endif
);
#endif

// LED/Fault-Pin einrichten (Ausgang, Ruhezustand = kein Fehler). Ohne Fault-Pin (-1) tut das nichts.
static void init_fault_led() {
#if CONFIG_LBA_LIN_FAULT_PIN >= 0
  s_fault_out.setup();
  s_fault_out.digital_write(true);  // kein Fehler
#endif
}

// Globalen Busfehler am Pin anzeigen.
static void show_bus_fault_led(bool fault) {
#if CONFIG_LBA_LIN_FAULT_PIN >= 0
  s_fault_out.digital_write(!fault);
#else
  (void) fault;
#endif
}

// Transceiver aktivieren (Master). Muss vor der Bus-Prüfung passieren: ein schlafender Treiber hört keinen Verkehr.
static void master_cs_enable() {
#if CONFIG_LBA_LIN_CS_PIN >= 0
  s_cs_pin.setup();
  s_cs_pin.digital_write(true);
  ESP_LOGI(TAG, LBA_T_MAIN_MASTER_CS, CONFIG_LBA_LIN_CS_PIN,
           CONFIG_LBA_LIN_CS_WAKE_MS);
  if (CONFIG_LBA_LIN_CS_WAKE_MS > 0)
    vTaskDelay(pdMS_TO_TICKS(CONFIG_LBA_LIN_CS_WAKE_MS));
#endif
}

// Master abgelehnt: Treiber wieder schlafen legen, der Slave setzt den Pin beim Start selbst.
static void master_cs_release() {
#if CONFIG_LBA_LIN_CS_PIN >= 0
  s_cs_pin.digital_write(false);
#endif
}

// RAM-Stand von dev.<id> (cfg).
static bool master_enabled(const std::string &id) { return s_cfg != nullptr && s_cfg->get_bool(master_enable_key(id)); }

// RAM-Stand von dev.<id> eines Slave-Geräts (cfg).
static bool slave_enabled(const std::string &id) { return s_cfg != nullptr && s_cfg->get_bool(slave_enable_key(id)); }

// Slave-Rolle ohne aktives Slave-Gerät: passiv. Kein LIN-Stack, IO27 bleibt hochohmig (role_pin_release), der Bustreiber schläft, nur die LED
// wird eingerichtet. Absichtlich ohne Log- und status-Hinweis. MQTT/RS485/Konsole laufen wie im Master-Betrieb ohne Geräte.
static lin::FrameChecksum frame_checksum_of(SlaveChecksum c) {
  switch (c) {
    case SlaveChecksum::CLASSIC: return lin::FrameChecksum::CLASSIC;
    case SlaveChecksum::ENHANCED: return lin::FrameChecksum::ENHANCED;
    case SlaveChecksum::ENHANCED_NP: return lin::FrameChecksum::ENHANCED_NP;
  }
  return lin::FrameChecksum::ENHANCED;
}

static void observer_sink_setup() {
  s_obs.set_line_sink([](const std::string &line) { ESP_LOGI(OBS_TAG, "%s", line.c_str()); });
}

// Pins, die der Debugger nicht ändern darf (UART0, LIN, Rollenpin, RS485); dieselbe Liste dient der Prüfung von alde.tap_pin.
static std::vector<ProtectedPin> protected_pin_list() {
  std::vector<ProtectedPin> prot = {{1, "UART0 TX (USB)"}, {3, "UART0 RX (USB)"}, {CONFIG_LBA_LIN_TX_PIN, "LIN TX"},
                                    {CONFIG_LBA_LIN_RX_PIN, "LIN RX"}, {CONFIG_LBA_ROLE_PIN, "role pin"}};
#if CONFIG_LBA_ENABLE_RS485
  prot.push_back({CONFIG_LBA_RS485_TX_PIN, "RS485 TX"});
  prot.push_back({CONFIG_LBA_RS485_RX_PIN, "RS485 RX"});
#endif
  return prot;
}

// Gemeinsamer Start für alles, was den Bus nur liest und dafür den UART selbst besitzt (Observer allein, Slave-Gerät der Art RX_ONLY):
// eigener UART mit der übergebenen Leitung, der Bustreiber bleibt wach, gesendet wird nichts. Die Bytes laufen über den Observer-Ring in den Parser.
static void start_rx_uart(lin::FrameChecksum cs, uint32_t baud, uint8_t stop, lin::LinResponder *responder = nullptr) {
  s_uart = new uart::IDFUARTComponent();
  s_uart->set_uart_num((uart_port_t) CONFIG_LBA_LIN_UART_NUM);
  s_uart->set_tx_pin(&s_tx_pin);
  s_uart->set_rx_pin(&s_rx_pin);
  s_uart->set_baud_rate(baud);
  s_uart->set_stop_bits(stop);
  s_uart->set_data_bits(8);
  s_uart->set_parity(uart::UART_CONFIG_PARITY_NONE);
  s_uart->set_rx_buffer_size(512);
  s_uart->set_event_queue_size(0);  // die Bytes kommen nur über uart_read_bytes(), niemand leert eine Event-Queue (sonst "UART event queue full", siehe uart_component_esp_idf.h)
  s_uart->setup();
#if CONFIG_LBA_LIN_CS_PIN >= 0
  s_cs_pin.digital_write(true);  // ein schlafender Bustreiber würde auch das Mitlesen stoppen
#endif
  s_obs.configure(cs, baud, stop);
  s_obs_on = !s_uart->is_failed() && (responder != nullptr ? lin_responder_rx_start(CONFIG_LBA_LIN_UART_NUM, LinObserver::tap, &s_obs, responder)
                                                           : lin_observer_rx_start(CONFIG_LBA_LIN_UART_NUM, LinObserver::tap, &s_obs));
  if (!s_obs_on)
    ESP_LOGE(TAG, LBA_T_MAIN_OBSERVER_RX_FAIL);
}

// Observer ohne Slave-Gerät: Leitung aus slave.baud/slave.stop/slave.checksum.
static void start_observer_alone() {
  lin::FrameChecksum cs = lin::FrameChecksum::ENHANCED_NP;
  if (!lin::parse_frame_checksum(s_cfg->get("slave.checksum"), &cs))
    cs = lin::FrameChecksum::ENHANCED_NP;
  const uint32_t baud = (uint32_t) s_cfg->get_int("slave.baud");
  const uint8_t stop = (uint8_t) s_cfg->get_int("slave.stop");
  ESP_LOGW(TAG, LBA_T_MAIN_OBSERVER_ALONE, CONFIG_LBA_LIN_UART_NUM, (unsigned) baud, (unsigned) stop, lin::frame_checksum_name(cs));
  ESP_LOGW(TAG, LBA_T_MAIN_OBSERVER_NOTE);
  observer_sink_setup();
  start_rx_uart(cs, baud, stop);
}

// Slave-Rolle ohne Slave-Stack: Bustreiber schlafen legen (IO27 ist schon hochohmig), Fehler-LED einrichten.
static void slave_idle_hw() {
#if CONFIG_LBA_LIN_CS_PIN >= 0
  s_cs_pin.setup();
  s_cs_pin.digital_write(false);
#endif
  init_fault_led();
}

static void start_slave_passive() {
  slave_idle_hw();
  if (s_cfg->get_bool("slave.observer"))
    start_observer_alone();
}

// Slave-Gerät der Art RX_ONLY: die Leitung gibt der Descriptor vor (slave.baud/stop/checksum gelten nicht). Der Observer (Ring, Parser) läuft
// immer, das Log nur mit slave.observer. Ein Dekoder hängt sich über LinObserver::set_frame_sink an und bekommt nur gültige Frames.
static void start_slave_rx_only(const SlaveDeviceDesc &sd) {
  const SlaveProfile &pf = sd.profile;
  slave_idle_hw();
  if (s_cfg->get_bool("slave.observer")) {
    ESP_LOGW(TAG, LBA_T_MAIN_OBSERVER_WITH_SLAVE, sd.id, (unsigned) pf.baud, (unsigned) pf.stop_bits, slave_checksum_name(pf.checksum));
    ESP_LOGW(TAG, LBA_T_MAIN_OBSERVER_NOTE);
    observer_sink_setup();
  }
  start_rx_uart(frame_checksum_of(pf.checksum), pf.baud, pf.stop_bits);
}

// Slave-Gerät der Art RESPONDER (dbg_slave): Leitung aus slave.baud/stop/checksum, der Lese-Task antwortet auf die Frame-IDs aus "slave resp ...". Der Observer
// (Ring, Parser) läuft immer, das Log nur mit slave.observer; er sieht auch die eigene Antwort.
static void start_slave_responder(const SlaveDeviceDesc &sd) {
  lin::FrameChecksum cs = lin::FrameChecksum::ENHANCED;
  if (!lin::parse_frame_checksum(s_cfg->get("slave.checksum"), &cs))
    cs = lin::FrameChecksum::ENHANCED;
  const uint32_t baud = (uint32_t) s_cfg->get_int("slave.baud");
  const uint8_t stop = (uint8_t) s_cfg->get_int("slave.stop");
  slave_idle_hw();
  if (s_cfg->get_bool("slave.observer")) {
    ESP_LOGW(TAG, LBA_T_MAIN_OBSERVER_WITH_SLAVE, sd.id, (unsigned) baud, (unsigned) stop, lin::frame_checksum_name(cs));
    ESP_LOGW(TAG, LBA_T_MAIN_OBSERVER_NOTE);
    observer_sink_setup();
  }
  s_responder.configure(cs, baud, stop);
  start_rx_uart(cs, baud, stop, &s_responder);
  s_responder_on = s_obs_on;
}

// Kennungen der Master-Geräte, die seit dem Start laufen (leer ohne laufenden Master). Sie geben die Leitung vor (Debugger gesperrt).
static std::string master_line_owners() { return s_master != nullptr ? master_active_ids(s_master_boot_sel) : std::string(); }

static bool start_master() {
  lin::MasterConfig mc = lin::MasterConfig::from_kconfig();
  mc.uart_num = CONFIG_LBA_LIN_UART_NUM;
  mc.tx_pin = CONFIG_LBA_LIN_TX_PIN;
  mc.rx_pin = CONFIG_LBA_LIN_RX_PIN;
  apply_master_config(*s_cfg, mc);  // Baud, Stoppbits, Prüfsumme, Break usw. aus der Konfiguration (Standard = Kconfig)
  // Master-Geräte: Auswahl aus den eingeschalteten (Konflikte lösen nach Tabellenreihenfolge, nichts wird im NVS gelöscht). Aktive Geräte
  // geben die Leitung vor; sie überschreibt die Debugger-Einstellung (master.*), die gespeicherte bleibt unverändert.
  s_master_boot_sel = resolve_master_devices(master_device_table(), master_enabled, true);
  for (const auto &p : s_master_boot_sel.picks)
    if (p.reason == MasterReason::CONFLICT)
      ESP_LOGW(TAG, LBA_T_MAIN_MASTER_DEV_CONFLICT, p.desc->id, p.conflict_with.c_str());
  {
    const auto active = s_master_boot_sel.active_devices();
    if (!active.empty()) {
      lin::apply_profile(active.front()->profile, mc);
      ESP_LOGI(TAG, LBA_T_MAIN_MASTER_LINE_FROM_DEV, master_active_ids(s_master_boot_sel).c_str(),
               master_line_text(active.front()->profile).c_str());
    }
  }
  s_master = new lin::LinMaster(mc);
  if (s_master->setup() != ESP_OK) {
    ESP_LOGE(TAG, LBA_T_MAIN_MASTER_UART_FAIL);
    delete s_master;
    s_master = nullptr;
    return false;
  }
  // Schutz vor einem zweiten Master: IO27 ist noch hochohmig (Hardware im Slave-Modus). Hört der Adapter jetzt Verkehr auf
  // dem Bus, ist bereits ein Master (z. B. der CP Plus) aktiv.
  master_cs_enable();
  const uint32_t seen = s_master->probe_bus(CONFIG_LBA_MASTER_PROBE_MS);
#ifndef CONFIG_LBA_MASTER_FORCE
  if (seen > 0) {
    ESP_LOGE(TAG, LBA_T_MAIN_MASTER_REJECTED,
             (unsigned) seen, CONFIG_LBA_MASTER_PROBE_MS);
    s_master->teardown();
    delete s_master;
    s_master = nullptr;
    master_cs_release();
    return false;
  }
#else
  if (seen > 0)
    ESP_LOGW(TAG, LBA_T_MAIN_BUS_NOT_QUIET, (unsigned) seen);
#endif
  role_pin_master(CONFIG_LBA_ROLE_PIN);
#if CONFIG_LIN_MASTER_BREAK_TESTER
  s_hdr = new lin::ScheduledFrame("hdr");
  s_master->add_device(s_hdr);  // vor start_task(): die Geräteliste wird im Master-Task ohne Sperre gelesen
#endif
  for (size_t i = 0; i < DebugContext::kRepeatSlots; i++) {  // "lin repeat" (Konsole): Plätze für wiederholte Aufträge, ebenfalls vor start_task()
    char nm[8];
    snprintf(nm, sizeof(nm), "rep%u", (unsigned) (i + 1));
    s_rep[i] = new lin::ScheduledFrame(nm);
    s_master->add_device(s_rep[i]);
  }
  for (const MasterDeviceDesc *d : s_master_boot_sel.active_devices()) {  // ebenfalls vor start_task()
    lin::MasterDevice *dev = d->create();  // Instanzen leben bis zum Neustart
    s_master->add_device(dev);
    if (d->mqtt_of != nullptr && d->mqtt_of(dev) != nullptr)
      s_mqtt_devices.push_back({d->id, d->mqtt_of(dev), dev});
    if (d->rs485_id != 0 && d->rs485_of != nullptr && d->rs485_of(dev) != nullptr)
      s_rs485_devices.push_back({d->rs485_id, d->rs485_of(dev)});
    ESP_LOGI(TAG, LBA_T_MAIN_MASTER_DEV_STARTED, d->id, d->version);
  }
  init_fault_led();
  s_master->start_task(0, 24);
  ESP_LOGI(TAG, LBA_T_MAIN_ROLE_MASTER, CONFIG_LBA_ROLE_PIN);
  return true;
}

// ---------------------------------------------------------------- Slave (Truma iNet-Box-Emulation, Code wie zuvor)
static void start_slave(const SlaveDeviceDesc &sd) {
  s_slave_inetbox = true;
  s_uart = new uart::IDFUARTComponent();
  s_app = new TrumaiNetBoxApp();

  // ---- LIN-Stack zuerst: der CP Plus fragt sofort nach dem Einschalten ----
  s_uart->set_uart_num((uart_port_t) CONFIG_LBA_LIN_UART_NUM);
  s_uart->set_tx_pin(&s_tx_pin);
  s_uart->set_rx_pin(&s_rx_pin);
  // Die Leitung gibt das Slave-Gerät vor (Descriptor, Truma: 9600 8N2); slave.baud/stop/checksum gelten nur für einen Observer ohne Gerät.
  const SlaveProfile &pf = sd.profile;
  s_uart->set_baud_rate(pf.baud);
  s_uart->set_stop_bits(pf.stop_bits);
  s_uart->set_data_bits(pf.data_bits);
  s_uart->set_parity(uart::UART_CONFIG_PARITY_NONE);
  s_uart->set_rx_buffer_size(256);
  s_uart->setup();

  s_app->set_uart_parent(s_uart);
  s_app->set_update_interval(500);
  s_app->set_lin_checksum(pf.checksum == SlaveChecksum::CLASSIC ? LIN_CHECKSUM::LIN_CHECKSUM_VERSION_1
                                                                : LIN_CHECKSUM::LIN_CHECKSUM_VERSION_2);
  s_app->set_time(&s_rtc);
  if (s_cfg->get_bool("slave.observer")) {  // Observer neben dem Gerät: liest die Bytes des Slaves mit, ändert nichts an dessen Betrieb
    ESP_LOGW(TAG, LBA_T_MAIN_OBSERVER_WITH_SLAVE, sd.id, (unsigned) pf.baud, (unsigned) pf.stop_bits, slave_checksum_name(pf.checksum));
    ESP_LOGW(TAG, LBA_T_MAIN_OBSERVER_NOTE);
    observer_sink_setup();
    s_obs.configure(frame_checksum_of(pf.checksum), pf.baud, pf.stop_bits);
    s_uart->set_rx_tap(LinObserver::tap, &s_obs);
    s_obs_on = true;
  }

#if CONFIG_LBA_LIN_CS_PIN >= 0
  s_app->set_cs_pin(&s_cs_pin);
#endif
  // Kein set_fault_pin(): GPIO 2 ist hier die LED (Ausgang, siehe init_fault_led). Den Busfehler des Slaves bestimmt TrumaBridge::bus_fault()
  // (Truma meldet sich nicht, LIN-Stack-Setup-Fehler), nicht der Kern (Prüfsummen-/UART-Fehler sind ohne Kernänderung nicht erreichbar).
  init_fault_led();

  // ---- Uhr: Zeit setzen (MQTT/RS485) und Richtung CP Plus -> ESP (clock.from_cp) ----
  {
    ClockControl::Hooks h;
    h.set_system = [](time_t t) {
      struct timeval tv = {t, 0};
      settimeofday(&tv, nullptr);
      ESP_LOGI(TAG, LBA_T_MAIN_CLOCK_SET);
    };
    h.write_cp = []() { return s_app->get_clock()->action_write_time(); };
    h.sntp_enable = [](bool allowed) { wifi_sntp_enable(allowed); };
    h.persist_from_cp = [](bool on) {
      std::string err;
      if (!s_cfg->set("clock.from_cp", on ? "on" : "off", &err) || !s_cfg->save_key("clock.from_cp", &err)) {
        ESP_LOGE(TAG, LBA_T_MAIN_CLOCK_CP_NOT_SAVED, err.c_str());
        return false;
      }
      return true;
    };
    s_clock = new ClockControl(h, clock_build_time());
    s_clock->set_available(true);
    s_clock->apply_from_cp(s_cfg->get_bool("clock.from_cp"));
    s_app->get_clock()->add_on_message_callback([](const StatusFrameClock *f) {
      s_clock->on_cp_time(f->clock_hour, f->clock_minute, f->clock_second);
    });
    if (s_clock->effective())
      ESP_LOGI(TAG, LBA_T_MAIN_CLOCK_FROM_CP);
  }

  s_app->setup();  // startet die beiden LIN-Tasks (Core 0)
  ESP_LOGI(TAG, LBA_T_MAIN_ROLE_SLAVE, CONFIG_LBA_LIN_UART_NUM, CONFIG_LBA_LIN_TX_PIN,
           CONFIG_LBA_LIN_RX_PIN);
}

// Main-Loop (entspricht ESPHome's Application::loop(), ebenfalls auf Core 1).
// ---- Netzwerk-Worker ----------------------------------------------------------------------------------------------------
// WLAN/MQTT ein- und ausschalten (esp_wifi_init, esp_wifi_start, esp_mqtt_client_*) braucht deutlich mehr Stack, als die
// aufrufenden Tasks haben: "cfg set wifi.enable" läuft im Konsolen-Task (4 KB), "#:CW>#" im RS485-Task (3 KB). Beim ersten
// Hardwaretest endete das im Stack-Overflow des Konsolen-Tasks. Deshalb führt ein eigener Task mit großem Stack diese Aufrufe aus;
// der Aufrufer wartet, bis die Aktion fertig ist (Verhalten für NetControl unverändert: synchron).
static constexpr uint32_t NET_WORKER_STACK = kTaskNetWorker.stack;  // status_info.h
static SemaphoreHandle_t s_net_job_sem = nullptr;   // Aufrufer -> Worker: Auftrag liegt bereit
static SemaphoreHandle_t s_net_done_sem = nullptr;  // Worker -> Aufrufer: Auftrag erledigt
static const std::function<void()> *s_net_job = nullptr;
static std::mutex s_net_job_mu;  // immer nur ein Auftrag gleichzeitig
static TaskHandle_t s_net_worker = nullptr;

static void net_worker_task(void *) {
  for (;;) {
    xSemaphoreTake(s_net_job_sem, portMAX_DELAY);
    (*s_net_job)();
    // Nur im kritischen Bereich melden (unter kStackLowBytes); die Übersicht aller Tasks steht in "status".
    static uint32_t reported = NET_WORKER_STACK;
    const uint32_t free_now = (uint32_t) uxTaskGetStackHighWaterMark(nullptr);
    if (stack_report_due(free_now, reported))
      ESP_LOGW("lba_net", LBA_T_MAIN_NETW_STACK, (unsigned) free_now, (unsigned) NET_WORKER_STACK);
    xSemaphoreGive(s_net_done_sem);
  }
}

static void net_worker_start() {
  s_net_job_sem = xSemaphoreCreateBinary();
  s_net_done_sem = xSemaphoreCreateBinary();
  if (s_net_job_sem == nullptr || s_net_done_sem == nullptr ||
      xTaskCreatePinnedToCore(net_worker_task, kTaskNetWorker.name, NET_WORKER_STACK, nullptr, 4, &s_net_worker, 1) != pdPASS) {
    s_net_worker = nullptr;
    ESP_LOGE("lba_net", LBA_T_MAIN_NETW_START_FAIL);
  }
}

// Führt fn im Worker aus und wartet. Ohne Worker (Start fehlgeschlagen) und im Worker selbst läuft fn direkt.
static void run_on_net_worker(const std::function<void()> &fn) {
  if (s_net_worker == nullptr || xTaskGetCurrentTaskHandle() == s_net_worker) {
    fn();
    return;
  }
  std::lock_guard<std::mutex> lock(s_net_job_mu);
  s_net_job = &fn;
  xSemaphoreGive(s_net_job_sem);
  xSemaphoreTake(s_net_done_sem, portMAX_DELAY);
  s_net_job = nullptr;
}

// ---- BT-Devices ----------------------------------------------------------------------------------------------------------
static uint32_t bt_now_ms() { return (uint32_t) (esp_timer_get_time() / 1000); }

// Eine BT-Verbindung nur aufbauen, wenn danach noch Luft ist. Die Warnung höchstens einmal je Minute.
static bool bt_heap_allows_connect() {
  if (bt_now_ms() < BtHost::kConnectHoldoffMs)
    return false;
  const unsigned free_b = (unsigned) esp_get_free_heap_size();
  const unsigned block = (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT);
  if (free_b >= BtHost::kConnectMinFreeHeap && block >= BtHost::kConnectMinBlock)
    return true;
  static uint32_t last_ms = 0;
  const uint32_t now = bt_now_ms();
  if (last_ms == 0 || now - last_ms >= 60000) {
    last_ms = now;
    ESP_LOGW(TAG, LBA_T_BT_HEAP_WAIT, free_b, block);
  }
  return false;
}


static BtCfgView bt_cfg_view() {  // aktueller (RAM-)Stand der Konfiguration
  BtCfgView v;
  v.enabled = [](const std::string &id) { return s_cfg != nullptr && s_cfg->get_bool(bt_enable_key(id)); };
  v.raw = [](const std::string &id) { return s_cfg != nullptr ? s_cfg->get(bt_mac_key(id)) : std::string(); };
  v.macs = [](const std::string &id) {
    const std::string raw = s_cfg != nullptr ? s_cfg->get(bt_mac_key(id)) : std::string();
    for (const BtDeviceDesc *d : s_bt_table)
      if (d->custom != nullptr && id == d->id)
        return d->custom->mac_list(raw);
    return raw;
  };
  v.number = [](const std::string &key) { return s_cfg != nullptr ? s_cfg->get_int(key) : 0L; };
  return v;
}

// Tabelle und Grenzen (vor dem Aufbau der Schlüsselliste): ohne Bluetooth im Build bleibt die Tabelle leer, es gibt dann keine BT-Schlüssel.
static void init_bt_table() {
  BtLink *link = bt_nimble_link();
  s_bt_table = link != nullptr ? bt_device_table() : BtTable();
  s_bt_max_conn = 0;
  if (link != nullptr) {
    s_bt_max_conn = CONFIG_LBA_BT_MAX_CONN;
    if (link->max_connections() < s_bt_max_conn)
      s_bt_max_conn = link->max_connections();
  }
}

// BT-Devices anlegen (vor MQTT und dem RS485-Port, in jeder Rolle): MACs aus der Konfiguration, Host, RS485-Adressen. Den Stack startet der Host erst, wenn ein
// Gerät aktiv ist (oder bt scan es verlangt).
static void setup_bt_devices() {
  BtLink *link = bt_nimble_link();
  s_bt_boot_sel = resolve_bt_devices(s_bt_table, bt_cfg_view(), s_bt_max_conn);
  if (link == nullptr)
    return;
  s_bt_host = new BtHost(link, bt_now_ms, s_bt_max_conn);
  s_bt_host->set_connect_gate(bt_heap_allows_connect);
  for (const BtPick &p : s_bt_boot_sel.picks) {
    if (!p.enabled)
      continue;
    if (!p.active) {
      ESP_LOGW(TAG, LBA_T_MAIN_BT_NOT_STARTED, p.desc->id, bt_state_text(bt_state(*p.desc, s_bt_boot_sel, s_bt_boot_sel), *p.desc, s_bt_max_conn).c_str());
      continue;
    }
    std::unique_ptr<BtDevice> dev(p.desc->create());
    dev->configure(p.macs, bt_now_ms);
    for (size_t i = 0; i < p.desc->n_settings; i++) {  // Einstellungen des Geräts (z. B. ruuvi.interval)
      const BtSetting &st = p.desc->settings[i];
      st.apply(dev.get(), s_cfg != nullptr ? s_cfg->get_int(bt_setting_key(p.desc->id, st.suffix)) : st.def);
    }
    if (p.desc->custom != nullptr)
      p.desc->custom->setup(dev.get(), p.raw);
    s_bt_host->add(dev.get(), p.desc, p.macs);
    Rs485Device *r = p.desc->rs485_of != nullptr ? p.desc->rs485_of(dev.get()) : nullptr;
    if (r != nullptr && p.desc->rs485_id != 0)
      (p.desc->writable ? s_rs485_bt_rw : s_rs485_bt_ro).push_back({p.desc->rs485_id, r});  // #:CA bzw. #:Ca, vor dem Start des RS485-Ports
    ESP_LOGI(TAG, LBA_T_MAIN_BT_START, p.desc->id, (unsigned) p.macs.size());
    s_bt_devs.push_back({p.desc, std::move(dev), r});
  }
  if (!s_bt_devs.empty() && !s_bt_host->start())
    ESP_LOGE(TAG, LBA_T_MAIN_BT_STACK_FAIL);
}

// Heap-Marke je gesendeter Discovery-Gruppe (Debug): zeigt, wo das Heap-Minimum nach dem Verbinden entsteht.
static void log_discovery_step(unsigned step, unsigned steps) { LBA_HEAP_MARK_STEP(TAG, LBA_T_HEAP_DISCOVERY, step, steps); }

// MQTT der BT-Devices (Wurzel <base>/bt/<id>, Busfehler <base>/bt/<id>/bus_fault) und ihre Discovery (inaktive Geräte werden in Home Assistant entfernt).
static void register_bt_mqtt(MasterMqtt *mq, const AdapterDiscoveryConfig &ac) {
  // aktive BT-Devices: Nachrichten erst beim Senden erzeugen; inaktive: nur die Entfernen-Nachrichten bleiben gespeichert
  if (ac.enabled)
    for_each_bt_discovery_group(s_bt_table, s_bt_boot_sel, [mq](bool active, DiscoveryGen g) { mq->add_discovery_group(active, std::move(g)); });
  for (const BtRun &r : s_bt_devs) {
    if (r.desc->mqtt_of == nullptr)
      continue;
    BtDevice *d = r.dev.get();
    if (r.desc->custom != nullptr)
      r.desc->custom->set_discovery(d, ac);
    if (r.desc->set_discovery != nullptr)
      r.desc->set_discovery(d, ac);
    mq->add_device(r.desc->id, r.desc->mqtt_of(d), [d]() { return d->bus_fault(); }, "bt");
  }
}

// Quellen des Busfehlers. LIN: Bit 0 Master-Gerät, Bit 1 Slave (inetbox / LIN-Stack), Bit 2 Alde-Beobachter; have = es gibt mindestens einen Teilnehmer.
static uint8_t lin_fault_bits(bool *have) {
  const bool have_alde = s_alde_fault_on && s_alde_bus != nullptr;
  bool h = have_alde;
  uint8_t b = (have_alde && s_alde_bus->bus_fault()) ? 4 : 0;
  if (s_active == LinRole::MASTER) {
    if (s_master != nullptr) {
      h = true;
      b |= s_master->bus_fault() ? 1 : 0;
    }
  } else if (s_bridge != nullptr) {
    h = true;
    b |= s_bridge->bus_fault() ? 2 : 0;
  }
  *have = h;
  return b;
}

// BT: Bit 0 ein Gerät mit Kommandos (CA) hat einen Fehler, Bit 1 ein Gerät nur mit Daten (Ca); have = es läuft ein BT-Device.
static uint8_t bt_fault_bits(bool *have) {
  uint8_t b = 0;
  for (const BtRun &r : s_bt_devs)
    if (r.dev->bus_fault())
      b |= r.desc->writable ? 1 : 2;
  *have = !s_bt_devs.empty();
  return b;
}

static void main_loop_task(void *) {
  uint32_t last_info_ms = 0;
  int last_bus_fault = -1;  // zuletzt angezeigter Busfehler der LED (LIN oder BT; -1 = noch nichts)
  int last_lin_fault = -1;  // zuletzt gemeldetes <base>/lin/bus_fault
  int last_bt_fault = -1;   // zuletzt gemeldetes <base>/bt/bus_fault
  uint32_t last_net_ms = 0;
  uint32_t last_ota_ms = 0;
  bool boot_confirmed = false;
  std::string last_ip;
  for (;;) {
    const uint32_t now = millis();
    if (!boot_confirmed && now >= CONFIG_LBA_BOOT_STABLE_S * 1000u) {  // Start gelungen: Zähler der Fehlstarts zurücksetzen
      boot_confirmed = true;
      if (s_boot_guard != nullptr) {
        const int n = s_boot_guard->count();
        s_boot_guard->stable();
        if (n > 0 && !s_safe_mode)
          ESP_LOGI(TAG, LBA_T_BOOT_STABLE);
      }
    }
    if (s_net != nullptr && now - last_net_ms >= 500) {  // MQTT starten, sobald das WLAN verbunden ist
      last_net_ms = now;
      s_net->poll();
    }
    s_loop_alive_ms = now;
    if (s_slave_inetbox) {
      s_app->scheduler_tick(now);  // Intervalle (Log-Queue alle 50 ms) + update() alle 500 ms
      s_bridge->loop(now);
    } else {
      s_master_mqtt->loop();  // Master-Betrieb und passive Slave-Rolle
    }

    if (s_bt_host != nullptr)
      s_bt_host->loop();  // BT-Devices: Ereignisse des Stacks verteilen, Verbindungen, Geräte-tick (in jeder Rolle)
    if (s_bt_mqtt_only != nullptr)
      s_bt_mqtt_only->loop();  // Slave mit iNet Box: MQTT der BT-Devices (die TrumaBridge macht den Rest)

    s_mqtt.tick(now);

    if (s_obs_on)
      s_obs.loop((uint32_t) esp_timer_get_time());  // Observer: Bytes auswerten, Frame-Zeilen ausgeben (Zeitbasis wie der Abgriff)

    // OTA-Zustand für MQTT (nur mit ota.mqtt): während eines Updates alle 100 ms, damit auch die kurzen Schlusszustände (Prüfen, Neustart) ankommen
    if (s_ota_mqtt_poll && now - last_ota_ms >= (ota_busy() ? 100u : 500u)) {
      last_ota_ms = now;
      ota_mqtt_poll();
    }

    if (now - last_info_ms >= 10000) {
      last_info_ms = now;
      const std::string ip = wifi_ip();
      if (ip != last_ip) {
        last_ip = ip;
        s_set_info("ip", ip.empty() ? "unknown" : ip);
      }
      const int rssi = wifi_rssi();
      s_set_info("wifi_rssi", rssi == 0 ? "unknown" : std::to_string(rssi));
      s_set_info("uptime", std::to_string((long) (esp_timer_get_time() / 1000000)));
    }
    // Busfehler (beide Rollen). LIN: Master-Gerät (<base>/master/<id>/lin/bus_fault), Slave (<base>/slave/truma/lin/bus_fault) und Alde-Beobachter
    // (<base>/slave/<id>/lin/bus_fault) ergeben <base>/lin/bus_fault. BT: jedes BT-Device (<base>/bt/<id>/bus_fault) ergibt <base>/bt/bus_fault. Die LED/der
    // Fault-Pin und RS485 CL zeigen beides (LIN oder BT); welche Quelle, sagt RS485 CL1.
    {
      if (s_active == LinRole::SLAVE && s_bridge != nullptr)  // Setup-Fehler des UART-Treibers oder der LIN-Tasks gelten als Busfehler des Slaves
        s_bridge->set_stack_failed(s_uart == nullptr || s_uart->is_failed() || s_app == nullptr || s_app->is_failed());
      bool lin_have = false, bt_have = false;
      const bool lf = lin_fault_bits(&lin_have) != 0;
      const bool bf = bt_fault_bits(&bt_have) != 0;
      if ((lf ? 1 : 0) != last_lin_fault) {
        last_lin_fault = lf ? 1 : 0;
        if (s_set_info)
          s_set_info("lin/bus_fault", lf ? "ON" : "OFF");
      }
      if (bt_have && (bf ? 1 : 0) != last_bt_fault) {
        last_bt_fault = bf ? 1 : 0;
        if (s_set_info)
          s_set_info("bt/bus_fault", bf ? "ON" : "OFF");
      }
      const bool any = lf || bf;
      if ((any ? 1 : 0) != last_bus_fault) {
        last_bus_fault = any ? 1 : 0;
        show_bus_fault_led(any);
      }
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// ---- Angaben für den Konsolenbefehl "status" ------------------------------------------------------------------------------
// Freier Stack eines Tasks über seinen FreeRTOS-Namen (xTaskGetHandle). Nicht vorhanden = läuft nicht (z. B. OTA-Task zwischen den Updates).
// ANNAHME (nicht am Gerät geprüft): xTaskGetHandle ist in ESP-IDF eingeschaltet (INCLUDE_xTaskGetHandle); bei Link-/Compilefehler hier anpassen.
static TaskStackInfo stack_of(const char *name, uint32_t total) {
  TaskStackInfo t;
  t.name = name;
  t.total = total;
  const TaskHandle_t h = xTaskGetHandle(name);
  t.running = h != nullptr;
  t.free_min = h != nullptr ? (int64_t) uxTaskGetStackHighWaterMark(h) : -1;
  return t;
}

static std::vector<TaskStackInfo> collect_task_stacks() {
  std::vector<TaskStackInfo> v;
  v.push_back(stack_of(kTaskMain.name, kTaskMain.stack));
#if CONFIG_LBA_ENABLE_CONSOLE
  v.push_back(stack_of(kTaskConsole.name, kTaskConsole.stack));
#endif
#if CONFIG_LBA_ENABLE_RS485
  v.push_back(stack_of(kTaskRs485.name, kTaskRs485.stack));
#endif
  v.push_back(stack_of(kTaskNetWorker.name, kTaskNetWorker.stack));
  {
    // Der OTA-Task beendet sich selbst; sein Messwert wird in ota_update.cpp nachgeführt und bleibt nach dem Ende erhalten.
    TaskStackInfo t;
    t.name = kTaskOta.name;
    t.total = kTaskOta.stack;
    t.running = ota_busy();
    t.free_min = ota_stack_free_min();
    v.push_back(t);
  }
  if (s_edge_on) {
    TaskStackInfo t;  // Flanken-Task des Alde-Beobachters (Master-Rolle)
    t.name = kTaskLinEdgeRx.name;
    t.total = kTaskLinEdgeRx.stack;
    t.free_min = lin_edge_rx_stack_free_min();
    t.running = t.free_min >= 0;
    v.push_back(t);
  }
  if (s_active == LinRole::MASTER) {
    v.push_back(stack_of(lin::LinMaster::kTaskName, lin::LinMaster::kTaskStack));
  } else if (!s_slave_inetbox && s_obs_on) {
    TaskStackInfo t;  // Observer ohne Slave-Gerät: Lese-Task, Stack direkt über sein Handle (ohne Suche nach dem Namen)
    t.name = kTaskLinObsRx.name;
    t.total = kTaskLinObsRx.stack;
    t.free_min = lin_observer_rx_stack_free_min();
    t.running = t.free_min >= 0;
    v.push_back(t);
  } else if (s_slave_inetbox) {
    // Die beiden LIN-Tasks des Slave-Kerns (components/truma_inetbox/LinBusListener_esp_idf.cpp, dort LIN_TASK_STACK_SIZE = 4096, Core 0).
    // Der Kern bleibt unverändert, deshalb Name und Größe hier als Kopie: bei Änderung im Kern nachziehen.
    v.push_back(stack_of("uart_event_task", 4096));
    v.push_back(stack_of("lin_event_task", 4096));
  }
  return v;
}

static std::string reset_reason_text() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return LBA_T_RST_POWERON;
    case ESP_RST_EXT: return LBA_T_RST_EXT;
    case ESP_RST_SW: return LBA_T_RST_SW;
    case ESP_RST_PANIC: return LBA_T_RST_PANIC;
    case ESP_RST_INT_WDT: return LBA_T_RST_INT_WDT;
    case ESP_RST_TASK_WDT: return LBA_T_RST_TASK_WDT;
    case ESP_RST_WDT: return LBA_T_RST_WDT;
    case ESP_RST_DEEPSLEEP: return LBA_T_RST_DEEPSLEEP;
    case ESP_RST_BROWNOUT: return LBA_T_RST_BROWNOUT;
    case ESP_RST_SDIO: return "SDIO-Reset";
    default: return LBA_T_RST_UNKNOWN;
  }
}

// Neustart durch einen Absturz zählt für den Start-Schutz als Fehlstart. Geplante Neustarts (reboot, RS485 CR, OTA: ESP_RST_SW),
// Einschalten (POWERON) und die EN-Taste (EXT) zählen nicht.
static bool is_crash_reset() {
  switch (esp_reset_reason()) {
    case ESP_RST_PANIC:
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
    case ESP_RST_BROWNOUT: return true;
    default: return false;
  }
}

static esp_timer_handle_t s_reboot_timer = nullptr;

// Neustart nach delay_ms (RS485 #:CR>#): Die Antwort muss vorher noch gesendet werden, der RS485-Task blockiert dafür bis zum Ende der Übertragung.
static void schedule_reboot(uint32_t delay_ms) {
  esp_timer_handle_t &timer = s_reboot_timer;
  if (timer == nullptr) {
    esp_timer_create_args_t a = {};
    a.callback = [](void *) { esp_restart(); };
    a.name = "lba_reboot";
    if (esp_timer_create(&a, &timer) != ESP_OK) {
      timer = nullptr;
      esp_restart();  // ohne Timer sofort (die Antwort geht dann eventuell nicht mehr raus)
      return;
    }
  }
  esp_timer_start_once(timer, static_cast<uint64_t>(delay_ms) * 1000ULL);  // läuft er schon, ist der Neustart ohnehin unterwegs
}

static std::string firmware_info_text() {
  std::string s = std::string("Adapter ") + LBA_ADAPTER_VERSION;
  const esp_partition_t *run = esp_ota_get_running_partition();
  esp_app_desc_t d;
  if (run != nullptr && esp_ota_get_partition_description(run, &d) == ESP_OK)
    s += std::string(" | Image ") + d.version + " (IDF " +
         format_idf_version(ESP_IDF_VERSION_MAJOR, ESP_IDF_VERSION_MINOR, ESP_IDF_VERSION_PATCH, d.idf_ver) + ")";
  if (run != nullptr) {
    s += std::string(" | Slot ") + run->label;
    esp_ota_img_states_t st;
    if (esp_ota_get_state_partition(run, &st) == ESP_OK) {
      switch (st) {
        case ESP_OTA_IMG_NEW: s += LBA_T_IMG_NEW; break;
        case ESP_OTA_IMG_PENDING_VERIFY: s += LBA_T_IMG_PENDING; break;
        case ESP_OTA_IMG_VALID: s += LBA_T_IMG_VALID; break;
        case ESP_OTA_IMG_INVALID: s += LBA_T_IMG_INVALID; break;
        case ESP_OTA_IMG_ABORTED: s += LBA_T_IMG_ABORTED; break;
        default: break;  // UNDEFINED: Image ohne Rollback-Verwaltung (z. B. per USB geflasht), nichts anzeigen
      }
    }
  }
  s += std::string(LBA_T_FW_LANGUAGE) + CONFIG_LBA_LANGUAGE_CODE;
  return s;
}

static std::string ota_text() {
  const OtaStatus o = ota_status();
  switch (o.state) {
    case OtaState::IDLE: return o.message.empty() ? LBA_T_OTAT_READY : LBA_T_OTAT_READY_PAREN + o.message + ")";
    case OtaState::RECEIVING:
      return o.bytes_total > 0 ? "Download " + std::to_string((unsigned) (o.bytes_done * 100ull / o.bytes_total)) + " %" : LBA_T_OTAT_DOWNLOAD_RUNNING;
    case OtaState::FINISHING: return LBA_T_OTAT_VERIFYING;
    case OtaState::REBOOTING: return LBA_T_OTAT_RESTART_FOLLOWS;
    case OtaState::FAILED: return LBA_T_OTAT_LAST_FAILED + o.message + ")";
  }
  return "";
}

// Release-Asset dieser Firmware: <Präfix>-<Sprachcode>.bin, das Gerät bleibt beim OTA in seiner Sprache.
static std::string ota_asset() { return ota_asset_name(CONFIG_LBA_GITHUB_ASSET_PREFIX, CONFIG_LBA_LANGUAGE_CODE); }

// OTA starten (RS485 #:CO>#, Konsole "ota start", MQTT-Button). Quelle: Token gesetzt -> GitHub-API (privates Repository), sonst direkter
// Link (siehe github_asset.h). Token: cfg ota.token (optional im NVS, überlebt OTA) vor dem Standard aus menuconfig (nur im Image).
static RTC_NOINIT_ATTR UpdateRecord s_update;
static bool s_update_mode = false;

static bool start_ota() {
  if (ota_busy())
    return false;
  const OtaToken tok = pick_ota_token(s_cfg->get("ota.token"), CONFIG_LBA_GITHUB_OTA_TOKEN);
  const GithubOtaSource src = choose_ota_source(tok.value, CONFIG_LBA_OTA_URL, CONFIG_LBA_GITHUB_REPO, ota_asset());
  if (!src.error.empty()) {
    ESP_LOGE("lba_main", LBA_T_MAIN_OTA_NOT_POSSIBLE, src.error.c_str());
    return false;
  }
  if (!s_update_mode) {  // erst in den Update-Modus neu starten, der lädt dann mit derselben Funktion
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY) {
      ESP_LOGE("lba_main", LBA_T_UPD_NOT_CONFIRMED);  // ein Neustart würde jetzt auf das alte Image zurückfallen
      return false;
    }
    if (s_cfg->any_dirty())
      ESP_LOGW("lba_main", LBA_T_UPD_UNSAVED);
    update_store_request(&s_update, s_ota_mqtt_poll && s_transport.connected());
    ota_set_pending([]() {
      if (s_reboot_timer != nullptr)
        esp_timer_stop(s_reboot_timer);
      update_clear(&s_update);
      return true;
    });
    ESP_LOGI("lba_main", LBA_T_UPD_RESTARTING);
    schedule_reboot(1500);
    return true;
  }
  if (!src.github) {
    ESP_LOGI("lba_main", LBA_T_MAIN_OTA_SRC_DIRECT);
    return ota_start_url(src.url);
  }
  ESP_LOGI("lba_main", LBA_T_MAIN_OTA_SRC_GITHUB, CONFIG_LBA_GITHUB_REPO, tok.origin);
  return ota_start_resolver([token = tok.value](std::string *url, std::string *err) {  // Kopie: unabhängig von späteren cfg-Änderungen
    return github_resolve_asset_url(token, CONFIG_LBA_GITHUB_REPO, ota_asset(), url, err);
  });
}

// Vorbedingungen und Abbruch für Konsole und MQTT (ota_control.h); RS485 hat dieselben Prüfungen mit eigenen Fehlercodes.
static OtaControlOps ota_control_ops() {
  OtaControlOps o;
  o.wifi_state = []() { return s_net->wifi_state(); };
  o.busy = []() { return ota_busy(); };
  o.start = []() { return start_ota(); };
  o.cancel = []() { return ota_cancel(); };
  return o;
}

// OTA-Zustand für MQTT (info/ota, info/ota_progress, info/ota_message): nur bei Änderung veröffentlichen. Aus der Main-Loop, nur mit ota.mqtt.
static void ota_mqtt_poll() {
  static bool first = true;
  static OtaState last_state = OtaState::IDLE;
  static int last_pct = -1;
  static std::string last_msg;
  const OtaStatus o = ota_status();
  const int pct = ota_progress_percent(o);
  if (first || o.state != last_state) {
    s_set_info("ota", ota_state_word(o.state));
    last_state = o.state;
  }
  if (first || pct != last_pct) {
    s_set_info("ota_progress", std::to_string(pct));
    last_pct = pct;
  }
  if (first || o.message != last_msg) {  // eine Ablehnung (s_adapter_cmds) bleibt stehen, bis sich die OTA-Meldung ändert
    s_set_info("ota_message", o.message);
    last_msg = o.message;
  }
  first = false;
}

// Gesicherter Log-Level (log level save): RTC-Speicher ohne Initialisierung, bleibt bei Softwareneustart, Absturz und Watchdog erhalten, nicht beim Einschalten.
static RTC_NOINIT_ATTR LogSave s_saved_log;

static bool restart_keeps_rtc() {
  switch (esp_reset_reason()) {
    case ESP_RST_SW:
    case ESP_RST_PANIC:
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
      return true;
    default:  // Einschalten, Brown-out, Reset-Taste/EN, Deep Sleep: Inhalt unbekannt
      return false;
  }
}

static AdapterIdentity configured_identity() {
  AdapterIdentity def;
  def.base_topic = CONFIG_LBA_MQTT_BASE_TOPIC;
  def.node_id = CONFIG_LBA_NODE_ID;
  def.device_name = CONFIG_LBA_DEVICE_NAME;
  def.client_id = CONFIG_LBA_MQTT_CLIENT_ID;
  def.hostname = CONFIG_LBA_HOSTNAME;
  return make_adapter_identity(def, s_cfg->get("id.suffix"));
}

// Update-Modus (update_mode.h): nur WLAN, auf Wunsch MQTT, Konsole, RS485 und der Download. Kehrt nicht zurück, der Modus endet immer mit einem Neustart.
static void run_update_mode(bool with_mqtt) {
  s_update_mode = true;
  s_active = LinRole::SLAVE;  // IO27 bleibt hochohmig, LIN wird nicht gestartet
  s_identity = configured_identity();
  ESP_LOGI(TAG, LBA_T_UPD_ACTIVE);
  const auto now = []() { return (uint32_t) (esp_timer_get_time() / 1000); };
  static UpdateRun run(with_mqtt, now());
  ota_init([]() -> bool { return true; });  // hierher kommt nur ein bestätigtes Image
  ota_set_pending([]() {
    if (!run.waiting())
      return false;
    run.fail((uint32_t) (esp_timer_get_time() / 1000), LBA_T_UPD_CANCELLED);
    return true;
  });

#if CONFIG_LBA_ENABLE_USB_CONSOLE
  s_console = new Console(console_stdout_write, CONFIG_LBA_CONSOLE_ECHO);
  s_console->add("ota", "ota [cancel]", [](const std::vector<std::string> &args) {
    if (!args.empty() && args.back() == "cancel")
      ota_cancel();
    return ota_state_text();
  });
  s_console->add("reboot", "reboot", [](const std::vector<std::string> &) {
    schedule_reboot(300);
    return std::string(LBA_T_UPD_REBOOT);
  });
  if (console_start_uart0(*s_console) != ESP_OK)
    ESP_LOGW(TAG, LBA_T_MAIN_USB_CONSOLE_FAIL);
#endif
#if CONFIG_LBA_ENABLE_RS485
  {
    Rs485Env env;
    env.wifi_state = []() -> uint8_t { return wifi_connected() ? 2 : 1; };
    env.wifi_set = [](bool) -> uint8_t { return RS485_R_OTA_BUSY; };
    env.ota_info = []() {
      Rs485OtaInfo i;
      i.busy = ota_busy();
      i.status = ota_status();
      return i;
    };
    env.ota_start = []() { return false; };
    env.ota_cancel = []() { return ota_cancel(); };
    env.reboot = []() { schedule_reboot(300); };
    register_rs485_commands(s_rs485_dispatcher, env);
    Rs485Config rc;
    rc.uart_num = CONFIG_LBA_RS485_UART_NUM;
    rc.tx_pin = CONFIG_LBA_RS485_TX_PIN;
    rc.rx_pin = CONFIG_LBA_RS485_RX_PIN;
    rc.baud = CONFIG_LBA_RS485_BAUD;
    rc.cmd_timeout_ms = CONFIG_LBA_RS485_CMD_TIMEOUT_MS;
    s_rs485 = new Rs485Port(s_rs485_dispatcher, rc);
    if (s_rs485->start() != ESP_OK)
      ESP_LOGW(TAG, LBA_T_MAIN_RS485_FAIL);
  }
#endif

  net_worker_start();
  {
    WifiCredentials wc;
    wc.ssid = s_cfg->get("wifi.ssid");
    wc.pass = s_cfg->get("wifi.pass");
    wc.ssid2 = s_cfg->get("wifi.ssid2");
    wc.pass2 = s_cfg->get("wifi.pass2");
    wc.hostname = s_identity.hostname;
    run_on_net_worker([wc]() { wifi_start(wc); });
  }
  static UpdateMqtt mqtt(&s_transport, s_identity.base_topic, &s_adapter_cmds);
  s_adapter_cmds.add(ota_cancel_topic(s_identity.base_topic), []() { ota_cancel(); });

  bool mqtt_started = false;
  std::string last_message;
  while (true) {
    vTaskDelay(pdMS_TO_TICKS(100));
    const bool wifi = wifi_connected();
    if (with_mqtt && wifi && !mqtt_started) {
      mqtt_started = true;
      MqttCredentials mq;
      mq.uri = s_cfg->get("mqtt.uri");
      mq.user = s_cfg->get("mqtt.user");
      mq.pass = s_cfg->get("mqtt.pass");
      mq.client_id = s_identity.client_id;
      run_on_net_worker([mq]() { s_transport.start(&mqtt, s_identity.base_topic, mq); });
    }
    const OtaStatus o = ota_status();
    switch (run.step(now(), wifi, s_transport.connected(), o, ota_busy())) {
      case UpdateRun::Action::START:
        ota_clear_pending();
        if (!start_ota())
          run.fail(now(), LBA_T_UPD_NOT_STARTED);
        break;
      case UpdateRun::Action::CANCEL: ota_cancel(); break;
      case UpdateRun::Action::RESTART:
        update_store_failure(&s_update, run.failure());
        esp_restart();
        break;
      case UpdateRun::Action::NONE: break;
    }
    if (o.state == OtaState::REBOOTING)
      update_clear(&s_update);  // Erfolg: nichts mehr zu melden
    const std::string message = run.failure().empty() ? o.message : run.failure();
    if (message != last_message && !run.failure().empty())
      ESP_LOGW(TAG, LBA_T_UPD_FAILED, run.failure().c_str());
    last_message = message;
    if (with_mqtt) {
      const OtaStatus cur = ota_status();
      mqtt.loop(ota_state_word(run.failure().empty() ? cur.state : OtaState::FAILED), ota_progress_percent(cur), message);
    }
  }
}

extern "C" void app_main(void) {
  int restored_level = -1;
  if (restart_keeps_rtc())
    restored_level = log_save_get(s_saved_log);
  else
    log_save_clear(&s_saved_log);
  apply_log_level(restored_level >= 0 ? restored_level : CONFIG_LBA_LOG_DEFAULT_LEVEL, "");

  if (restored_level >= 0)
    ESP_LOGI(TAG, LBA_T_MAIN_LOG_RESTORED, log_level_name(restored_level));

  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    err = nvs_flash_init();
  }
  ESP_ERROR_CHECK(err);
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());

  // Start-Schutz: nach mehreren Abstürzen in Folge ignoriert dieser Start die gespeicherte Konfiguration und Rolle (nichts wird gelöscht).
  s_boot_guard = new BootGuard(&s_boot_store, CONFIG_LBA_BOOT_FAIL_LIMIT);
  s_safe_mode = s_boot_guard->begin(is_crash_reset());
  if (s_safe_mode)
    ESP_LOGW(TAG, LBA_T_BOOT_SAFE_MODE, s_boot_guard->count());
  else if (s_boot_guard->count() > 0)
    ESP_LOGW(TAG, LBA_T_BOOT_COUNTING, s_boot_guard->count(), CONFIG_LBA_BOOT_FAIL_LIMIT);

  // Laufzeit-Konfiguration laden (ungültige Werte fallen einzeln auf den Standard zurück, der Start bricht nie ab).
  // Safe Mode: nicht laden, es gelten die Standardwerte (Konstruktor); "cfg load" holt die gespeicherten Werte zum Korrigieren.
  s_cfg_keys = config_keys();
  append_master_cfg_keys(&s_cfg_keys, master_device_table());  // dev.<id> je Master-Gerät
  append_slave_cfg_keys(&s_cfg_keys, slave_device_table());    // dev.<id> je Slave-Gerät
  init_bt_table();
  append_bt_cfg_keys(&s_cfg_keys, s_bt_table);                 // dev.<id> und <id>.mac je BT-Gerät
  s_cfg = new Config(s_cfg_keys, &s_cfg_store);
  // Höchstens ein Slave-Gerät: wird eines eingeschaltet, schaltet der Hook das bisherige aus.
  s_cfg->add_after_set([](const std::string &name, const std::string &value) {
    // Ausschließlichkeit nur in der Slave-Rolle: in der Master-Rolle ist ein Schalter mit gemeinsamer Kennung das Master-Gerät
    std::string n = slave_enable_after_set(slave_device_table(), *s_cfg, name, value, s_debug.requested == LinRole::SLAVE);
    const std::string l = slave_line_note(slave_device_table(), slave_enabled, name);  // Leitungswerte des Observers bei aktivem Slave-Gerät
    if (!l.empty())
      n += (n.empty() ? "" : "\n") + l;
    return n;
  });
  // FreshJet: eine geleerte MAC-Adresse setzt die Kopplung zurück
  s_cfg->add_after_set([](const std::string &name, const std::string &value) {
    freshjet_on_config(name, value, bt_nimble_link());
    return std::string();
  });
  s_cfg->add_after_reset([](const std::string &name) { freshjet_on_config(name, "", bt_nimble_link()); });
  // Einschalten eines Master-Geräts nur, wenn es zu den bereits eingeschalteten passt (gleiche Leitung, keine gemeinsamen Frame-IDs).
  s_cfg->add_guard([](const std::string &name, const std::string &value, std::string *err) {
    return check_master_enable(master_device_table(), name, value, master_enabled, err);
  });
  // BT-Devices: eine MAC je Gerät, gültige Liste vor dem Einschalten, Verbindungsplätze (kein Konflikt mit Master-/Slave-Geräten, auch nicht mit dem einen Slave-Gerät)
  s_cfg->add_guard([](const std::string &name, const std::string &value, std::string *err) {
    return check_bt_config(s_bt_table, name, value, bt_cfg_view(), s_bt_max_conn, err);
  });
  if (!s_safe_mode) {
    for (const auto &m : s_cfg->load().messages)
      ESP_LOGW(TAG, "%s", m.c_str());
  }

  setenv("TZ", s_cfg->get("tz").c_str(), 1);
  tzset();

  const UpdateBoot update = update_take(&s_update, restart_keeps_rtc(), esp_reset_reason() == ESP_RST_SW);
  if (update.run) {
    role_pin_release(CONFIG_LBA_ROLE_PIN);
    run_update_mode(update.mqtt);
  }
  if (!update.failure.empty())
    ota_set_last_failure(update.failure);

  // ---- Rolle wählen. IO27 sofort hochohmig: bis zur Entscheidung läuft die Hardware im Slave-Modus. ----
  role_pin_release(CONFIG_LBA_ROLE_PIN);
#ifdef CONFIG_LBA_DEFAULT_ROLE_MASTER
  s_requested = s_safe_mode ? LinRole::MASTER : role_load(LinRole::MASTER);  // Safe Mode: gespeicherte Rolle ignorieren (Kconfig-Standard)
#else
  s_requested = s_safe_mode ? LinRole::SLAVE : role_load(LinRole::SLAVE);
#endif
  s_active = LinRole::SLAVE;
  if (s_requested == LinRole::MASTER && start_master())
    s_active = LinRole::MASTER;
  if (s_active == LinRole::MASTER) {
    std::string on;  // eingeschaltete Slave-Geräte, die im Master-Betrieb nicht laufen
    for (const SlaveDeviceDesc *d : slave_device_table())
      if (slave_enabled(d->id) && !device_id_shared(d->id, master_device_table(), slave_device_table()))  // gemeinsame Kennung: läuft als Master-Gerät
        on += (on.empty() ? "" : ", ") + std::string(d->id);
    if (!on.empty())
      ESP_LOGW(TAG, LBA_T_MAIN_SLAVE_DEV_NO_SLAVE, on.c_str());
  }
  if (s_active == LinRole::SLAVE) {
    std::string on;  // eingeschaltete Master-Geräte, die ohne Master nicht laufen können
    for (const MasterDeviceDesc *d : master_device_table())
      if (master_enabled(d->id) && !device_id_shared(d->id, master_device_table(), slave_device_table()))  // gemeinsame Kennung: läuft als Slave-Gerät
        on += (on.empty() ? "" : ", ") + std::string(d->id);
    if (!on.empty())
      ESP_LOGW(TAG, LBA_T_MAIN_MASTER_DEV_NO_MASTER, on.c_str());
    s_slave_boot_sel = resolve_slave_devices(slave_device_table(), slave_enabled, true);
    const SlaveDeviceDesc *sd = s_slave_boot_sel.active_device();
    const std::string sup = slave_superseded_ids(s_slave_boot_sel);
    if (sd != nullptr) {
      if (!sup.empty())
        ESP_LOGW(TAG, LBA_T_MAIN_SLAVE_DEV_SUPERSEDED, sd->id, sup.c_str());
      if (sd->kind == SlaveKind::RX_ONLY)
        start_slave_rx_only(*sd);
      else if (sd->kind == SlaveKind::RESPONDER)
        start_slave_responder(*sd);
      else
        start_slave(*sd);  // TX_STACK: bisher nur inetbox (Kern unverändert)
      ESP_LOGI(TAG, LBA_T_MAIN_SLAVE_DEV_STARTED, sd->id, sd->version);
    } else {
      start_slave_passive();
    }
  }

  // ---- MQTT-Anbindung je nach aktiver Rolle ----
  // Kennung: Standard aus der Kconfig, mit id.suffix (NVS, überlebt OTA, gilt nach Neustart) für mehrere Adapter an einem Broker.
  s_identity = configured_identity();
  const bool ota_mqtt = s_cfg->get_bool("ota.mqtt");
  s_ota_mqtt_poll = ota_mqtt;  // gilt nach Neustart (cfg set + cfg save + reboot), siehe docs/OTA.md
  BridgeConfig cfg;
  cfg.base_topic = s_identity.base_topic;
  cfg.node_id = s_identity.node_id;
  cfg.device_name = s_identity.device_name;
  cfg.ota_mqtt = ota_mqtt;
#ifdef CONFIG_LBA_HA_DISCOVERY
  cfg.discovery_enabled = true;
  cfg.discovery_prefix = CONFIG_LBA_HA_DISCOVERY_PREFIX;
#else
  cfg.discovery_enabled = false;
#endif
  setup_bt_devices();  // BT-Devices in jeder Rolle (auch neben einem Slave-Gerät); füllt s_rs485_bt_rw/_ro vor dem Start des RS485-Ports
  cfg.bt_bus_fault = !s_bt_devs.empty();
  MqttListener *listener = nullptr;
  if (s_slave_inetbox) {
    static TrumaBridge bridge(s_app, &s_mqtt, cfg);
    s_bridge = &bridge;
    if (const SlaveDeviceDesc *sd = s_slave_boot_sel.active_device(); sd != nullptr && sd->rs485_id != 0)
      s_rs485_slaves.push_back({sd->rs485_id, bridge.rs485()});  // #:CS, vor dem Start des RS485-Ports
    bridge.set_clock_control(s_clock);
    bridge.set_adapter_commands(&s_adapter_cmds);
    bridge.set_discovery_hook([]() { log_discovery_step(1, 1); });
    bridge.setup();
    s_set_info = [](const std::string &k, const std::string &v) { s_bridge->set_info(k, v); };
    listener = &bridge;
    if (!s_bt_table.empty()) {  // BT-Devices neben der iNet Box: eigene MQTT-Instanz nur für Geräte, beide an derselben Verbindung
      AdapterDiscoveryConfig bac;
      bac.base_topic = cfg.base_topic;
      bac.discovery_prefix = cfg.discovery_prefix;
      bac.node_id = cfg.node_id;
      bac.device_name = cfg.device_name;
      bac.enabled = cfg.discovery_enabled;
      s_bt_mqtt_only = new MasterMqtt(&s_mqtt, bac);
      s_bt_mqtt_only->set_devices_only(true);
      s_bt_mqtt_only->set_discovery_hook(log_discovery_step);
      register_bt_mqtt(s_bt_mqtt_only, bac);
      static MqttFanout fanout;
      fanout.add(&bridge);
      fanout.add(s_bt_mqtt_only);
      listener = &fanout;
    }
  } else {
    AdapterDiscoveryConfig ac;  // Adapter-Gerät in Home Assistant, auch im Master-Betrieb und ohne Master-Geräte
    ac.base_topic = cfg.base_topic;
    ac.discovery_prefix = cfg.discovery_prefix;
    ac.node_id = cfg.node_id;
    ac.device_name = cfg.device_name;
    ac.enabled = cfg.discovery_enabled;
    ac.ota_mqtt = ota_mqtt;
    ac.bus_fault = true;  // globale Entität "LIN bus fault" (<base>/lin/bus_fault)
    ac.bt_bus_fault = !s_bt_devs.empty();  // globale Entität "BT bus fault" (<base>/bt/bus_fault), nur mit laufenden BT-Devices
    s_master_mqtt = new MasterMqtt(&s_mqtt, ac);
    s_master_mqtt->set_discovery_hook(log_discovery_step);
    // aktive Geräte: Nachrichten erst beim Senden erzeugen; inaktive: nur die Entfernen-Nachrichten bleiben gespeichert
    if (ac.enabled)
      for_each_master_discovery_group(master_device_table(), s_master_boot_sel, [](bool active, DiscoveryGen g) { s_master_mqtt->add_discovery_group(active, std::move(g)); });
    for (const auto &m : s_mqtt_devices) {
      lin::MasterDevice *md = m.dev;
      s_master_mqtt->add_device(m.id, m.mqtt, [md]() { return md->bus_fault(); });
    }
    if (s_active == LinRole::MASTER) {
      // Alde, Master-Rolle: dasselbe Gerät liest zusätzlich den internen Bus über einen Pin mit (alde.tap_pin), Topics <base>/slave/<id>/...
      const int tap_pin = (int) s_cfg->get_int("alde.tap_pin");
      const MasterDeviceDesc *ad = nullptr;
      for (const MasterDeviceDesc *m : s_master_boot_sel.active_devices())
        if (std::string(m->id) == AldeCi::kId3020 || std::string(m->id) == AldeCi::kId3030P)
          ad = m;
      if (tap_pin >= 0) {
        std::vector<ProtectedPin> taken = protected_pin_list();
#if CONFIG_LBA_LIN_CS_PIN >= 0
        taken.push_back({CONFIG_LBA_LIN_CS_PIN, "LIN CS"});
#endif
#if CONFIG_LBA_LIN_FAULT_PIN >= 0
        taken.push_back({CONFIG_LBA_LIN_FAULT_PIN, "fault LED"});
#endif
        const TapPinCheck chk = alde_tap_pin_check(tap_pin, taken);
        if (ad == nullptr) {
          ESP_LOGW(TAG, LBA_T_MAIN_ALDE_TAP_NO_DEVICE, tap_pin);
        } else if (chk.status == TapPinStatus::NOT_AVAILABLE) {
          ESP_LOGW(TAG, LBA_T_MAIN_ALDE_TAP_BAD_PIN, tap_pin);
        } else if (chk.status == TapPinStatus::IN_USE) {
          ESP_LOGW(TAG, LBA_T_MAIN_ALDE_TAP_IN_USE, tap_pin, chk.used_by.c_str());
        } else {
          const bool is3030 = std::string(ad->id) == AldeCi::kId3030P;
          const uint8_t stop = is3030 ? 1 : 2;  // 3020 HE: 8N2, 3030 Plus: 8N1 (beide enhanced, 9600 Baud)
          s_obs.configure(lin::FrameChecksum::ENHANCED, 9600, stop);
          s_alde_bus = new AldeBusDevice(ac, ad->id, ad->name, ad->version, is3030 ? alde::Variant::A3030P : alde::Variant::A3020,
                                         []() { return (uint32_t) (esp_timer_get_time() / 1000); });
          s_obs.set_frame_sink([](const lin::ObservedFrame &f) { s_alde_bus->on_frame(f); });
          s_edge_on = lin_edge_rx_start(tap_pin, 9600, LinObserver::tap, &s_obs);
          if (s_edge_on) {
            s_obs_on = true;  // die Main-Loop wertet den Observer aus
            s_tap_pin = tap_pin;
            s_tap_id = ad->id;
            s_alde_fault_on = true;
            if (const uint8_t rid = slave_rs485_id(ad->id); rid != 0)
              s_rs485_slaves.push_back({rid, s_alde_bus});  // #:CS (Beobachter am Pin in der Master-Rolle)
            s_master_mqtt->add_device(ad->id, s_alde_bus, []() { return s_alde_bus->bus_fault(); }, "slave");
            ESP_LOGI(TAG, LBA_T_MAIN_ALDE_TAP_START, ad->id, tap_pin, is3030 ? "8N1" : "8N2");
          } else {
            ESP_LOGE(TAG, LBA_T_MAIN_ALDE_TAP_FAIL, tap_pin);
          }
        }
      }
    }
    if (const SlaveDeviceDesc *rx = s_slave_boot_sel.active_device(); rx != nullptr && rx->kind == SlaveKind::RX_ONLY) {
      // Alde-Beobachter: gültige Frames des Observers -> Dekoder -> <base>/slave/<id>/... (der Observer läuft in start_slave_rx_only)
      const alde::Variant v = std::string(rx->id) == AldeCi::kId3030P ? alde::Variant::A3030P : alde::Variant::A3020;
      s_alde_bus = new AldeBusDevice(ac, rx->id, rx->name, rx->version, v, []() { return (uint32_t) (esp_timer_get_time() / 1000); });
      s_obs.set_frame_sink([](const lin::ObservedFrame &f) { s_alde_bus->on_frame(f); });
      s_alde_fault_on = true;
      if (rx->rs485_id != 0)
        s_rs485_slaves.push_back({rx->rs485_id, s_alde_bus});  // #:CS
      s_master_mqtt->add_device(rx->id, s_alde_bus, []() { return s_alde_bus->bus_fault(); }, "slave");
    }
    register_bt_mqtt(s_master_mqtt, ac);  // BT-Devices (<base>/bt/<id>/...)
    s_master_mqtt->set_adapter_commands(&s_adapter_cmds);
    s_set_info = [](const std::string &k, const std::string &v) { s_master_mqtt->set_info(k, v); };
    listener = s_master_mqtt;
  }
  s_mqtt_listener = listener;
  s_mqtt_base_topic = cfg.base_topic;
  s_adapter_cmds.add(restart_topic(cfg.base_topic), []() {
    if (ota_busy())
      ESP_LOGW(TAG, LBA_T_UPD_RESTART_BUSY);
    else
      schedule_reboot(500);
  });
  if (ota_mqtt) {  // MQTT-Befehle OTA: keine URL im Befehl, die Quelle steht fest in der Firmware (siehe docs/OTA.md)
    s_adapter_cmds.add(ota_start_topic(cfg.base_topic), []() {
      const OtaTrigger r = ota_trigger_start(ota_control_ops());
      ESP_LOGI(TAG, LBA_T_MAIN_OTA_MQTT_START, ota_trigger_text(r));
      if (r != OtaTrigger::STARTED)
        s_set_info("ota_message", ota_trigger_text(r));
    });
    s_adapter_cmds.add(ota_cancel_topic(cfg.base_topic), []() {
      const OtaCancel r = ota_trigger_cancel(ota_control_ops());
      ESP_LOGI(TAG, LBA_T_MAIN_OTA_MQTT_CANCEL, ota_cancel_text(r));
      if (r != OtaCancel::CANCELLED)
        s_set_info("ota_message", ota_cancel_text(r));
    });
  }

  // ---- WLAN/MQTT: Schalter wifi.enable (Konsole: cfg set wifi.enable, RS485: #:CW>#/#:CW<#), wirkt ohne Neustart ----
  {
    net_worker_start();
    NetOps ops;
    ops.wifi_start = []() {
      WifiCredentials wc;  // aktueller RAM-Stand der Konfiguration (auch ungespeichert); im Aufrufer gelesen, nicht im Worker
      wc.ssid = s_cfg->get("wifi.ssid");
      wc.pass = s_cfg->get("wifi.pass");
      wc.ssid2 = s_cfg->get("wifi.ssid2");
      wc.pass2 = s_cfg->get("wifi.pass2");
      wc.hostname = s_identity.hostname;
      run_on_net_worker([wc]() { wifi_start(wc); });
    };
    ops.wifi_stop = []() { run_on_net_worker([]() { wifi_stop(); }); };
    ops.wifi_connected = []() { return wifi_connected(); };
    ops.mqtt_start = []() {
      MqttCredentials mq;
      mq.uri = s_cfg->get("mqtt.uri");
      mq.user = s_cfg->get("mqtt.user");
      mq.pass = s_cfg->get("mqtt.pass");
      mq.client_id = s_identity.client_id;
      run_on_net_worker([mq]() { s_transport.start(s_mqtt_listener, s_mqtt_base_topic, mq); });
    };
    ops.mqtt_stop = []() { run_on_net_worker([]() { s_transport.stop(); }); };
    ops.ota_busy = []() { return ota_busy(); };
    s_net = new NetControl(*s_cfg, ops);
  }
  s_set_info("version", PROJECT_VER);
  s_set_info("role", role_name(s_active));
  s_set_info("role_requested", role_name(s_requested));

  // ---- Debugger: freie GPIO-Pins ändern (Konsole "pin", RS485 "CP"), nichts wird gespeichert ----
  {
    s_pins = new PinControl(make_gpio_pin_hw(), protected_pin_list());
    // Pins, die die Firmware selbst setzt (änderbar, stört dann die laufende Funktion bis zum Neustart): CS und Fault (LED) in beiden Rollen als Ausgang
#if CONFIG_LBA_LIN_CS_PIN >= 0
    s_pins->note(CONFIG_LBA_LIN_CS_PIN, PinMode::OUTPUT, PinPull::NONE);
#endif
#if CONFIG_LBA_LIN_FAULT_PIN >= 0
    s_pins->note(CONFIG_LBA_LIN_FAULT_PIN, PinMode::OUTPUT, PinPull::NONE);  // beide Rollen: Ausgang (LED)
#endif
  }

  // ---- USB-Konsole / Debugger (UART0) ----
#if CONFIG_LBA_ENABLE_CONSOLE
  s_console = new Console(console_stdout_write, CONFIG_LBA_CONSOLE_ECHO);
  s_debug.console = s_console;
  s_debug.master = s_master;  // nullptr im Slave-Betrieb
#if CONFIG_LIN_MASTER_BREAK_TESTER
  s_debug.hdr = s_hdr;
#endif
  for (size_t i = 0; i < DebugContext::kRepeatSlots; i++)
    s_debug.rep[i] = s_rep[i];
  s_debug.pins = s_pins;
  s_debug.safe_mode = s_safe_mode;
  s_debug.safe_mode_starts = s_boot_guard->count();
  s_debug.requested = s_requested;
  s_debug.active = s_active;
  s_debug.default_log_level = CONFIG_LBA_LOG_DEFAULT_LEVEL;
  s_debug.core_compile_level = CONFIG_LBA_LIN_CORE_LOG_LEVEL;
  s_debug.ops.reboot = []() { esp_restart(); };
  s_debug.ops.store_role = [](LinRole r) { return role_store(r); };
  s_debug.ops.factory_reset = []() {
    // Der Neustart folgt sofort; NVS vorher sauber schließen, dann komplett löschen (alle Namespaces: lba_cfg, Rolle, WLAN-Daten).
    nvs_flash_deinit();
    const esp_err_t e = nvs_flash_erase();
    if (e != ESP_OK) {
      ESP_LOGE(TAG, "nvs_flash_erase: %s", esp_err_to_name(e));
      nvs_flash_init();  // Konfiguration bleibt benutzbar
      return false;
    }
    return true;
  };
  s_debug.ops.set_log_level = [](int l, const std::string &tag) { apply_log_level(l, tag); };
  s_debug.ops.save_log_level = [](int l) { log_save_set(&s_saved_log, l); };  // -1 löscht
  s_debug.ops.bt_status = []() { return bt_status_text(s_bt_cmd); };
  s_debug.ops.saved_log_level = []() { return log_save_get(s_saved_log); };
  // Aktueller Laufzeit-Level für "status": ein Tag, den niemand einzeln setzt, liefert den allgemeinen Level ("log level" ohne Tag setzt ihn).
  s_debug.ops.get_log_level = []() { return (int) esp_log_level_get("lba_log_probe"); };
#ifdef CONFIG_LOG_MAXIMUM_LEVEL
  s_debug.max_log_level = CONFIG_LOG_MAXIMUM_LEVEL;  // höchster einkompilierter Level (CONFIG_LOG_MAXIMUM_LEVEL_*)
#endif
  s_debug.ops.free_heap = []() { return (uint32_t) esp_get_free_heap_size(); };
  s_debug.ops.uptime_s = []() { return (uint32_t) (esp_timer_get_time() / 1000000); };
  s_debug.ops.min_free_heap = []() { return (uint32_t) esp_get_minimum_free_heap_size(); };
  s_debug.ops.largest_free_block = []() { return (uint32_t) heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT); };
  s_debug.ops.reset_reason = []() { return reset_reason_text(); };
  s_debug.ops.firmware_info = []() { return firmware_info_text(); };
  s_debug.ops.net_status = [](NetStatus *n) {
    if (s_net == nullptr)
      return false;
    n->wifi_state = s_net->wifi_state();
    if (n->wifi_state == 2) {
      n->ssid = wifi_ssid();
      n->ip = wifi_ip();
      n->rssi = wifi_rssi();
    }
    n->mqtt_connected = s_transport.connected();
    n->mqtt_enabled = s_cfg->get_bool("mqtt.enable");
    n->mqtt_uri_set = !s_cfg->get("mqtt.uri").empty();
    n->ota = ota_text();
    return true;
  };
  s_debug.ops.ota_status = []() { return ota_text(); };
  s_debug.ops.ota_start = []() { return ota_trigger_start(ota_control_ops()); };
  s_debug.ops.ota_cancel = []() { return ota_trigger_cancel(ota_control_ops()); };
  s_debug.ops.config_dirty = []() { return s_cfg != nullptr && s_cfg->any_dirty(); };
  s_debug.ops.task_stacks = []() { return collect_task_stacks(); };
  s_debug.ops.debug_info = []() -> std::string {  // nur bei Log-Stufe debug: wie viel RAM die MQTT-Seite hält und wie voll die Outbox wurde
    size_t n = 0, bytes = 0, groups = 0;
    if (s_bridge != nullptr)
      s_bridge->discovery_stats(&n, &bytes);
    if (s_master_mqtt != nullptr)
      s_master_mqtt->discovery_stats(&n, &bytes, &groups);
    if (s_bt_mqtt_only != nullptr)
      s_bt_mqtt_only->discovery_stats(&n, &bytes, &groups);
    char b[260];
    snprintf(b, sizeof(b), LBA_T_ST_MQTT_DEBUG, s_transport.outbox_peak_bytes(), (unsigned) s_transport.outbox_deferred(), (unsigned) s_transport.heap_deferred(),
             (unsigned) n, (unsigned) bytes, (unsigned) groups);
    std::string out = b;
    char dm[120];
    snprintf(dm, sizeof(dm), LBA_T_ST_DISC_MEMORY, (unsigned) s_mqtt.size(), (unsigned) s_mqtt.skipped());
    out += '\n';
    out += dm;
    if (s_bt_host != nullptr) {  // Auslastung der NimBLE-Puffer (nur wenn der Stack läuft)
      const std::string pools = s_bt_host->link_debug_info();
      if (!pools.empty())
        out += "\n" + pools;
    }
    return out;
  };

  s_debug.line_owners = []() { return master_line_owners(); };
  s_debug.fault_pin = CONFIG_LBA_LIN_FAULT_PIN;
  s_debug.master_changed = []() {
    if (s_master != nullptr)  // "lin brk/cs/echo/baud": Stand als ungespeicherte Änderung übernehmen (die Leitung nicht, wenn Master-Geräte sie vorgeben)
      capture_master_config(*s_cfg, s_master->config(), !master_line_owners().empty());
  };
  register_debug_commands(s_debug);
  s_master_cmd.table = &master_device_table();
  s_master_cmd.enabled = master_enabled;
  s_master_cmd.requested_master = (s_requested == LinRole::MASTER);
  s_master_cmd.boot_master = (s_active == LinRole::MASTER);
  s_master_cmd.boot = s_master_boot_sel;
  s_master_cmd.stats = [](const std::string &id, lin::DeviceStats *st) { return s_master != nullptr && s_master->device_stats(id.c_str(), st, /*reset=*/true); };  // Anzeige = Zähler danach zurücksetzen
  register_master_commands(*s_console, s_master_cmd);
  s_slave_cmd.table = &slave_device_table();
  s_slave_cmd.enabled = slave_enabled;
  s_slave_cmd.requested_slave = (s_requested == LinRole::SLAVE);
  s_slave_cmd.boot_slave = (s_active == LinRole::SLAVE);
  s_slave_cmd.tap_pin_of = [](const std::string &id) { return (s_edge_on && id == s_tap_id) ? s_tap_pin : -1; };
  s_slave_cmd.boot = s_slave_boot_sel;
  s_slave_cmd.responder = s_responder_on ? &s_responder : nullptr;
  s_slave_cmd.cfg_line = []() {
    lin::FrameChecksum cs = lin::FrameChecksum::ENHANCED;
    if (!lin::parse_frame_checksum(s_cfg->get("slave.checksum"), &cs))
      cs = lin::FrameChecksum::ENHANCED;
    char b[64];
    snprintf(b, sizeof(b), LBA_T_SLAVE_LINE_FMT, (unsigned) s_cfg->get_int("slave.baud"), (unsigned) s_cfg->get_int("slave.stop"), lin::frame_checksum_name(cs));
    return std::string(b);
  };
  register_slave_commands(*s_console, s_slave_cmd);
  s_bt_cmd.table = &s_bt_table;
  s_bt_cmd.host = s_bt_host;
  s_bt_cmd.cfg = bt_cfg_view();
  s_bt_cmd.boot = &s_bt_boot_sel;
  s_bt_cmd.max_conn = s_bt_max_conn;
  s_bt_cmd.sleep_ms = [](uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); };  // die Konsole läuft in einem eigenen Task, die Main-Loop sammelt weiter
  register_bt_commands(*s_console, s_bt_cmd);
  register_config_commands(*s_console, *s_cfg, [](const std::string &key) -> std::string {
    // Nur ohne Neustart wirksame Schlüssel kommen hierher: wifi.enable und mqtt.* (sofort), master.* (sofort); wifi.ssid/pass(2)
    // gelten erst beim nächsten Einschalten von WLAN und brauchen hier nichts.
    if (key == "wifi.enable" || key.compare(0, 5, "mqtt.") == 0)  // mqtt.*: im Betrieb startet MQTT mit den neuen Daten neu
      return s_net->apply();
    if (key == "clock.from_cp") {
      if (s_clock == nullptr)
        return s_active == LinRole::MASTER ? LBA_T_MAIN_CLOCK_ONLY_SLAVE : LBA_T_MAIN_CLOCK_NO_INETBOX;
      s_clock->apply_from_cp(s_cfg->get_bool("clock.from_cp"));
      return "";
    }
    if (key.compare(0, 7, "master.") != 0)
      return "";
    if (s_master == nullptr)
      return LBA_T_MAIN_MASTER_INACTIVE;
    const std::string owners = master_line_owners();
    if (!owners.empty()) {  // Master-Geräte geben die Leitung vor: Wert gespeichert, wirkt nicht (Echo/Antwortfaktor/Frame-Abstand schon)
      apply_master_live(*s_cfg, *s_master, true);
      if (key == "master.baud" || key == "master.stop" || key == "master.checksum" || key == "master.brk_bits" || key == "master.delim") {
        char b[200];
        snprintf(b, sizeof(b), LBA_T_CFG_NOTE_MASTER_LOCKED, owners.c_str());
        return std::string(b);
      }
      return std::string();
    }
    return apply_master_live(*s_cfg, *s_master) == ESP_OK ? "" : LBA_T_MAIN_LINE_NOT_RECONFIGURED;
  }, []() { return s_safe_mode; });
  if (console_start_uart0(*s_console) != ESP_OK)
    ESP_LOGW(TAG, LBA_T_MAIN_USB_CONSOLE_FAIL);
#endif

  // ---- RS485 (UART1): eigenes Protokoll, nie Logging auf diesem Port. Befehle: rs485_commands.h (CW = WLAN, CO = OTA, Ct = Uhr, CR = Neustart, CP = Pins, CL = Busfehler, CM = Master-Geräte) ----
#if CONFIG_LBA_ENABLE_RS485
  {
    Rs485Env env;  // vor dem Start des Ports registrieren: der Dispatcher wird danach nur noch gelesen
    env.wifi_state = []() { return s_net->wifi_state(); };
    env.wifi_set = [](bool on) -> uint8_t {
      switch (s_net->set_wifi(on, true)) {  // true = dauerhaft speichern (nur wifi.enable)
        case NetControl::Result::OK: return 0;
        case NetControl::Result::NO_SSID: return RS485_R_NO_SSID;
        case NetControl::Result::OTA_BUSY: return RS485_R_OTA_BUSY;
        default: return RS485_R_INTERNAL;
      }
    };
    env.ota_info = []() {
      Rs485OtaInfo i;
      i.busy = ota_busy();
      i.status = ota_status();
      return i;
    };
    env.ota_start = []() { return start_ota(); };
    env.ota_cancel = []() { return ota_cancel(); };
    // Uhr (Ct): nur im Slave-Betrieb ohne Observer, sonst Fehler 0x09
    auto clock_reason = [](ClockResult r) -> uint8_t {
      switch (r) {
        case ClockResult::OK: return 0;
        case ClockResult::NOT_AVAILABLE: return RS485_R_NOT_AVAILABLE;
        case ClockResult::CP_NOT_READY: return RS485_R_CP_NOT_READY;
        case ClockResult::BAD_TIME: return RS485_R_BAD_PARAM;
        default: return RS485_R_INTERNAL;
      }
    };
    env.clock_mode = []() -> uint8_t { return (s_clock != nullptr && s_clock->available()) ? (s_clock->from_cp() ? 1 : 0) : 0xFF; };
    env.clock_mode_set = [clock_reason](bool from_cp) -> uint8_t {
      return s_clock == nullptr ? (uint8_t) RS485_R_NOT_AVAILABLE : clock_reason(s_clock->set_from_cp(from_cp));
    };
    env.clock_write = [clock_reason](int32_t hms) -> uint8_t {
      ClockHms t;
      if (s_clock == nullptr) return RS485_R_NOT_AVAILABLE;
      if (hms == 0) return clock_reason(s_clock->sync_to_cp());
      if (!clock_hms_from_int(hms, &t)) return RS485_R_BAD_PARAM;
      return clock_reason(s_clock->set_time(t));
    };
    // Busfehler (CL), beide Rollen: LIN (Slave = iNet-Box-Emulation, Master = Master-Geräte, Alde-Beobachter) und BT (BT-Devices). CL zeigt wie die LED beides.
    // 0xFF (nicht verfügbar) nur, wenn es keinen Teilnehmer mit Busfehler gibt (weder LIN noch BT).
    env.bus_fault = []() -> uint8_t {
      bool lh = false, bh = false;
      const uint8_t lb = lin_fault_bits(&lh), bb = bt_fault_bits(&bh);
      if (!lh && !bh)
        return 0xFF;
      return (lb != 0 || bb != 0) ? 1 : 0;
    };
    // CL1: Quellen, LIN-Byte Bit 0 Master-Gerät, Bit 1 Slave, Bit 2 Alde-Beobachter; BT-Byte Bit 0 Gerät der Gruppe CA, Bit 1 der Gruppe Ca
    env.bus_fault_sources = [](uint8_t *lin, uint8_t *bt) -> bool {
      bool lh = false, bh = false;
      *lin = lin_fault_bits(&lh);
      *bt = bt_fault_bits(&bh);
      return lh || bh;
    };
    // Master-Geräte (CM): nur im Master-Betrieb gibt es welche (s_rs485_devices wird in start_master() gefüllt, bevor der Port startet)
    env.master_find = [](uint8_t id) -> Rs485Device * {
      for (const auto &m : s_rs485_devices)
        if (m.id == id)
          return m.dev;
      return nullptr;
    };
    env.master_mask = []() -> uint16_t {
      uint16_t mask = 0;
      for (const auto &m : s_rs485_devices)
        mask = static_cast<uint16_t>(mask | (1u << m.id));
      return mask;
    };
    // Slave-Geräte (CS): inetbox oder Alde-Beobachter (s_rs485_slaves wird beim Aufbau der Geräte gefüllt, bevor der Port startet)
    env.slave_find = [](uint8_t id) -> Rs485Device * {
      for (const auto &m : s_rs485_slaves)
        if (m.id == id)
          return m.dev;
      return nullptr;
    };
    env.slave_mask = []() -> uint16_t {
      uint16_t mask = 0;
      for (const auto &m : s_rs485_slaves)
        mask = static_cast<uint16_t>(mask | (1u << m.id));
      return mask;
    };
    // BT-Devices (CA: Kommandos, Ca: nur Daten): s_rs485_bt_rw/_ro werden in setup_bt_devices() gefüllt, bevor der Port startet
    env.bt_rw_find = [](uint8_t id) -> Rs485Device * {
      for (const auto &m : s_rs485_bt_rw)
        if (m.id == id)
          return m.dev;
      return nullptr;
    };
    env.bt_ro_find = [](uint8_t id) -> Rs485Device * {
      for (const auto &m : s_rs485_bt_ro)
        if (m.id == id)
          return m.dev;
      return nullptr;
    };
    auto mask_of = [](const std::vector<Rs485Dev> &v, bool only_fault) {
      uint16_t mask = 0;
      for (const auto &m : v)
        if (!only_fault || m.dev->rs485_bus_fault())
          mask = static_cast<uint16_t>(mask | (1u << m.id));
      return mask;
    };
    env.bt_rw_mask = [mask_of]() { return mask_of(s_rs485_bt_rw, false); };
    env.bt_ro_mask = [mask_of]() { return mask_of(s_rs485_bt_ro, false); };
    env.bt_rw_fault_mask = [mask_of]() { return mask_of(s_rs485_bt_rw, true); };   // Adresse 0, Funktion 1
    env.bt_ro_fault_mask = [mask_of]() { return mask_of(s_rs485_bt_ro, true); };
    env.reboot = []() { schedule_reboot(300); };  // #:CR>#: Antwort zuerst senden, dann neu starten
    env.pins = s_pins;                             // #:CP...#
    register_rs485_commands(s_rs485_dispatcher, env);
  }
  Rs485Config rc;
  rc.uart_num = CONFIG_LBA_RS485_UART_NUM;
  rc.tx_pin = CONFIG_LBA_RS485_TX_PIN;
  rc.rx_pin = CONFIG_LBA_RS485_RX_PIN;
  rc.baud = CONFIG_LBA_RS485_BAUD;
  rc.cmd_timeout_ms = CONFIG_LBA_RS485_CMD_TIMEOUT_MS;
  s_rs485 = new Rs485Port(s_rs485_dispatcher, rc);
  if (s_rs485->start() != ESP_OK)
    ESP_LOGW(TAG, LBA_T_MAIN_RS485_FAIL);
#endif

  // WLAN, MQTT und OTA laufen nur, wenn wifi.enable gespeichert an ist (und eine SSID gesetzt ist).
  s_net->boot();

  xTaskCreatePinnedToCore(main_loop_task, kTaskMain.name, kTaskMain.stack, nullptr, 5, nullptr, 1);

  // OTA: Ein frisch per OTA eingespieltes Image wird erst bestätigt, wenn dieser Check besteht
  // (Main-Loop lebt, LIN-Stack der aktiven Rolle ohne Setup-Fehler). Sonst Rollback auf den vorherigen Slot.
  ota_init([]() -> bool {
    if ((millis() - s_loop_alive_ms.load()) >= 2000)
      return false;
    if (s_active == LinRole::MASTER)
      return s_master != nullptr && s_master->is_up();
    if (!s_slave_inetbox)
      return true;  // passive Slave-Rolle: kein LIN-Stack, die lebende Main-Loop genügt
    return s_uart != nullptr && !s_uart->is_failed() && s_app != nullptr && !s_app->is_failed();
  });
  ESP_LOGI(TAG, LBA_T_MAIN_STARTED, role_name(s_active), role_name(s_requested),
           cfg.base_topic.c_str());
}
