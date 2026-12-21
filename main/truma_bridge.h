// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Brücke zwischen der Truma-Anwendungsschicht (TrumaiNetBoxApp) und MQTT.
//
// Threading: Alles in dieser Klasse läuft im Main-Loop-Task (loop()), mit Ausnahme der drei
// on_mqtt_*-Methoden, die aus dem MQTT-Task kommen und nur Flags/Queues setzen. Damit gelten
// für die Truma-Actions dieselben Annahmen wie unter ESPHome ("Main loop only").
#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>

#include "clock_ctl.h"
#include <vector>

#include "TrumaiNetBoxApp.h"
#include "adapter_commands.h"
#include "adapter_discovery.h"
#include "json.h"
#include "mqtt_transport.h"
#include "truma_rs485.h"

namespace lin_bus_adapter {

// Topic-Aufbau (siehe docs/MQTT_SCHNITTSTELLE.md):
//   <base_topic>/status, <base_topic>/info/...        Adapter (rollenunabhängig, Verfügbarkeit/LWT)
//   <base_topic>/<truma_topic>/...                    Werte und Befehle der Truma-Anwendung (Standard <base>/slave/truma/...)
// Home Assistant: ein Gerät für den Adapter (node_id) und ein Gerät für die Truma (node_id + "_truma", via_device = Adapter).
struct BridgeConfig {
  std::string base_topic = "lin_bus_adapter";  // Wurzel aller Topics (Adapter)
  std::string truma_topic = "slave/truma";     // Unterthema der Truma-Werte (Rolle Slave, Gegenstück: master/<id> der Master-Geräte)
  std::string discovery_prefix = "homeassistant";
  std::string node_id = "lin_bus_adapter";     // Gerätekennung des Adapters in HA (unique_id-Präfix)
  std::string device_name = "LIN-Bus-Adapter"; // Gerätename des Adapters in HA
  std::string truma_device_name = "Truma";     // Gerätename der Truma in HA
  bool discovery_enabled = true;
  bool ota_mqtt = false;  // OTA-Entitäten des Adapters (Buttons, Sensoren), siehe adapter_discovery.h
  bool bt_bus_fault = false;  // es laufen BT-Devices: Entität "BT bus fault" (<base>/bt/bus_fault) anlegen, sonst entfernen
};

class TrumaBridge : public MqttListener {
 public:
  TrumaBridge(esphome::truma_inetbox::TrumaiNetBoxApp *app, MqttTransport *transport, const BridgeConfig &cfg);

  // Registriert die Status-Callbacks an der App. Einmal vor dem ersten loop() aufrufen.
  void setup();
  // Main-Loop, ca. alle 10 ms. now_ms = millis().
  void loop(uint32_t now_ms);

  // --- Thread-sicher, aus dem MQTT-Task ---
  void on_mqtt_connected() override { this->connected_event_ = true; }
  void on_mqtt_disconnected() override { this->disconnected_event_ = true; }
  void on_mqtt_message(const std::string &topic, const std::string &payload, bool retained) override;

  // Busfehler des Slaves (<base>/slave/truma/lin/bus_fault, in `lin status`/RS485 CL/LED der globale Wert). Fehler, wenn
  //  1. sich die Truma nicht meldet (kein CP-Plus-Verkehr: nach dem Start bis zur ersten Anfrage, danach 90 s ohne Anfrage, wie lin/cp_plus_connected;
  //     entspricht dem Timeout eines Master-Geräts) oder
  //  2. der LIN-Stack einen Setup-Fehler hat (UART-Treiber oder LIN-Tasks, set_stack_failed).
  // Thread-sicher lesbar; der Wert wird alle 500 ms in loop() aktualisiert.
  bool bus_fault() const { return this->stack_failed_ || !this->cp_plus_connected_; }
  void set_stack_failed(bool failed) { this->stack_failed_ = failed; }

  // Diagnosewerte des Adapters von außen (WLAN/System/Version), Main-Loop. Topic: <base>/info/<key>.
  // Schlüssel mit "/" (z. B. "lin/bus_fault") liegen direkt unter <base>/<key>.
  void set_info(const std::string &key, const std::string &value) {
    this->pub_adapter_(key.find('/') != std::string::npos ? key : "info/" + key, value);
  }

  // Uhr-Steuerung (clock/set_time/set, clock/from_cp/set). Optional, vor setup() setzen.
  void set_clock_control(ClockControl *c) { this->clock_ = c; }
  // Befehle an den Adapter selbst (z. B. OTA, <base>/ota/start): vor dem Start des Netzwerks setzen, die Bridge abonniert die Topics und führt die Befehle aus.
  void set_adapter_commands(AdapterCommands *c) { this->adapter_commands_ = c; }

  const std::string &base() const { return this->cfg_.base_topic; }

  // Fehlersuche (Heap): Aufruf aus loop(), sobald die ganze Discovery an den Sender übergeben ist. Vor setup() setzen.
  void set_discovery_hook(std::function<void()> h) { this->disc_hook_ = std::move(h); }

  // RS485 (Befehl CS, Adresse 1): Schnittstelle der iNet-Box-Emulation. Der Zeiger gilt für die Laufzeit der Bridge. Die Werte kommen aus den Status-Callbacks,
  // die Wünsche führt loop() in der Main-Loop aus (wie MQTT-Befehle).
  Rs485Device *rs485() { return &this->rs485_; }

 protected:
  struct Msg {
    enum Kind { PUBLISH, SUBSCRIBE, DISCOVERY } kind = PUBLISH;  // DISCOVERY: Platzhalter in tx_, "ab hier alle Nachrichten aus discovery_ senden" (ohne Kopie)
    std::string topic;
    std::string payload;
    int qos = 0;
    bool retain = false;
  };
  using Handler = std::function<std::string(const std::string &)>;  // "" = OK, sonst Fehlertext

  // --- Publish ---
  // t_: Truma-Topics (<base>/<truma_topic>/rel), ta_: Adapter-Topics (<base>/rel).
  std::string t_(const std::string &rel) const { return this->cfg_.base_topic + "/" + this->cfg_.truma_topic + "/" + rel; }
  std::string ta_(const std::string &rel) const { return this->cfg_.base_topic + "/" + rel; }
  void pub_(const std::string &rel, const std::string &value);
  void pub_adapter_(const std::string &rel, const std::string &value);
  void pub_(const std::string &rel, const char *value) { this->pub_(rel, std::string(value)); }
  void pub_bool_(const std::string &rel, bool v) { this->pub_(rel, v ? "ON" : "OFF"); }
  void pub_num_(const std::string &rel, float v);
  void queue_(const Msg &m) { this->tx_.push_back(m); }
  void resync_();
  void drain_tx_();

  // --- Befehle ---
  void cmd_(const std::string &rel, Handler h);
  void register_commands_();
  void process_command_(const std::string &full_topic, const std::string &payload);
  void result_(const std::string &rel, const std::string &err);

  // --- Status-Callbacks ---
  void on_heater_(const esphome::truma_inetbox::StatusFrameHeater *s);
  void on_timer_(const esphome::truma_inetbox::StatusFrameTimer *s);
  void on_clock_(const esphome::truma_inetbox::StatusFrameClock *s);
  void on_aircon_manual_(const esphome::truma_inetbox::StatusFrameAirconManual *s);
  void on_aircon_auto_(const esphome::truma_inetbox::StatusFrameAirconAuto *s);
  void publish_lin_status_();
  void check_devices_();

  // --- Heater-Helfer ---
  bool is_vario_() const;
  bool set_fan_index_(int idx);  // 0 off, 1 low/eco/night, 2 medium/high/auto, 3 boost
  bool set_energy_mix_(int idx);
  std::string fan_label_(int idx) const;
  static int mix_index_(esphome::truma_inetbox::EnergyMix mix, esphome::truma_inetbox::ElectricPowerLevel el);
  std::string mix_label_(int idx) const;
  bool is_diesel_() const;

  // --- RS485 (CS) ---
  bool apply_rs485_(uint8_t fn, uint16_t value);  // führt einen Wunsch aus (Main-Loop), true = von der Truma-Anwendung angenommen
  bool rs485_timer_edit_(uint8_t fn, uint16_t value);  // Timer-Wunsch: gestagten Wert ändern bzw. Timer ein-/ausschalten (wie der MQTT-Weg timer/*/set)
  void rs485_timer_();  // gestagte Timer-Werte als Schnappschuss an die RS485-Schnittstelle
  void rs485_heater_(const esphome::truma_inetbox::StatusFrameHeater *s);
  void rs485_aircon_(const esphome::truma_inetbox::StatusFrameAirconManual *s);
  TrumaRs485 rs485_;

  // --- Timer (gestagte Werte, siehe docs/MQTT_SCHNITTSTELLE.md) ---
  struct TimerStage {
    bool loaded = false;
    uint16_t start = 0, stop = 0;  // Minuten seit 00:00
    uint8_t room = 0;
    esphome::truma_inetbox::HeatingMode mode = esphome::truma_inetbox::HeatingMode::HEATING_MODE_ECO;
    uint8_t water = 0;  // 0 / 40 / 60 / 80
    int mix = 0;
  };
  std::string stage_edit_(const std::function<std::string()> &apply);
  void publish_stage_();
  bool timer_send_();
  bool timer_active_{false};
  TimerStage stage_;
  uint32_t stage_user_ms_{0};
  bool stage_user_touched_{false};

  // --- Home Assistant Discovery ---
  void disc_base_(Json &j, const std::string &key, const std::string &name, bool has_state, bool has_cmd,
                  bool diagnostic, bool disabled);
  void disc_sensor_(const std::string &key, const std::string &name, const char *unit, const char *dev_class,
                    bool diag = false, bool disabled = false, bool maybe_unknown = false);
  void disc_binary_(const std::string &key, const std::string &name, const char *dev_class, bool diag = false,
                    bool disabled = false);
  void disc_number_(const std::string &key, const std::string &name, float min, float max, float step,
                    const char *unit, bool disabled = false);
  void disc_select_(const std::string &key, const std::string &name, const std::vector<std::string> &options,
                    bool disabled = false);
  void disc_text_(const std::string &key, const std::string &name, const char *pattern, int min_len = 5, int max_len = 5);
  void disc_switch_(const std::string &key, const std::string &name);
  void disc_button_(const std::string &key, const std::string &name);
  struct ClimateDef {
    std::string key, name, mode_key, fan_key, target_key, current_key;
    std::vector<std::string> modes, fan_modes;
    float min, max, step, off_below;
    bool disabled = false;
  };
  void disc_climate_(const ClimateDef &c);
  void disc_push_(const std::string &component, const std::string &key, const std::string &json);
  void build_adapter_discovery_();
 public:
  // Für "status" (Debug): Anzahl und Bytes (Topic + Nutzlast) der dauerhaft gehaltenen Nachrichten (Discovery und Befehls-Topics).
  void discovery_stats(size_t *count, size_t *bytes) const {
    for (const Msg &m : this->discovery_) {
      ++*count;
      *bytes += m.topic.size() + m.payload.size();
    }
  }
 private:
  void build_common_discovery_();
  std::string disc_node_() const { return this->cfg_.node_id + "_truma"; }  // Truma-Gerät; das Adapter-Gerät steht in adapter_discovery.cpp
  void build_heater_discovery_();
  void build_aircon_discovery_();

  esphome::truma_inetbox::TrumaiNetBoxApp *app_;
  MqttTransport *transport_;
  BridgeConfig cfg_;

  std::map<std::string, std::string> state_;          // letzter bekannter Wert je Truma-Topic (für Resync)
  std::map<std::string, std::string> adapter_state_;  // dito für Adapter-Topics (<base>/...)
  std::deque<Msg> tx_;
  // Discovery wird nicht mehr nach jedem Verbinden noch einmal in tx_ kopiert (bis zu 38 KB zusätzlich), sondern über einen Zähler direkt aus discovery_ gesendet:
  // ein Platzhalter (Msg::DISCOVERY) in tx_ hält die Reihenfolge zu den übrigen Nachrichten.
  size_t disc_cursor_{0};
  bool disc_marker_{false};  // ein Platzhalter steht in tx_
  std::function<void()> disc_hook_;
  void queue_discovery_();
  std::vector<Msg> discovery_;
  std::map<std::string, Handler> commands_;  // Schlüssel: kompletter Topic

  std::atomic<bool> connected_event_{false};
  std::atomic<bool> disconnected_event_{false};
  std::atomic<bool> ha_online_event_{false};
  bool synced_{false};  // seit dem letzten Connect abgeglichen

  std::mutex rx_mutex_;
  std::deque<std::pair<std::string, std::string>> rx_;
  std::deque<std::pair<std::string, std::string>> rx_work_;  // Arbeitspuffer von loop(): Tauschen statt jedes Mal ein neues deque (spart Heap-Zugriffe)

  ClockControl *clock_{nullptr};
  AdapterCommands *adapter_commands_{nullptr};
  int clock_from_cp_pub_{-1};  // zuletzt veröffentlichter Zustand von clock/from_cp (-1 = noch nicht)
  bool heater_disc_done_{false};
  bool aircon_disc_done_{false};
  uint32_t last_status_ms_{0};
  uint32_t timed_out_request_{0};
  std::atomic<bool> cp_plus_connected_{false};
  std::atomic<bool> stack_failed_{false};
  bool setup_done_{false};
};

}  // namespace lin_bus_adapter
