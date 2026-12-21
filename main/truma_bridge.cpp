// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "truma_bridge.h"

#include <cctype>
#include <cmath>
#include <cstdlib>

#include "esphome/core/log.h"
#include "version.h"
#include "helpers.h"  // Truma-Helfer (temp_code_to_decimal, ...) aus components/truma_inetbox
#include "lba_text.h"

namespace lin_bus_adapter {

using namespace esphome::truma_inetbox;

static const char *const TAG = "lba_truma";
static constexpr size_t RX_QUEUE_MAX = 32;
static constexpr int TX_PER_LOOP = 6;
static constexpr uint32_t CP_PLUS_TIMEOUT_US = 90 * 1000 * 1000;  // wie ESPHome: 90 s ohne CP-Plus-Anfrage = getrennt
static constexpr uint32_t STAGE_HOLD_MS = 5000;                   // Timer: nach Nutzeränderung Status-Frames kurz ignorieren

static const char *const NOT_ACCEPTED = "not accepted (no CP Plus data / device not ready)";

// ---------------------------------------------------------------- Hilfsfunktionen
static std::string lower(const std::string &in) {
  size_t b = 0, e = in.size();
  while (b < e && isspace((unsigned char) in[b]))
    b++;
  while (e > b && isspace((unsigned char) in[e - 1]))
    e--;
  std::string out = in.substr(b, e - b);
  for (auto &c : out)
    c = (char) tolower((unsigned char) c);
  return out;
}

static bool parse_float(const std::string &s, float *out) {
  if (s.empty())
    return false;
  char *end = nullptr;
  float v = strtof(s.c_str(), &end);
  if (end == s.c_str() || *end != '\0' || !std::isfinite(v))
    return false;
  *out = v;
  return true;
}

static uint8_t to_u8(float v) {
  if (v < 0)
    return 0;
  if (v > 255)
    return 255;
  return static_cast<uint8_t>(v);  // wie ESPHome: Nachkommastellen werden abgeschnitten
}

static bool parse_hhmm(const std::string &s, uint16_t *minutes) {
  int h = -1, m = -1;
  char extra = 0;
  if (sscanf(s.c_str(), "%d:%d%c", &h, &m, &extra) != 2 || h < 0 || h > 23 || m < 0 || m > 59)
    return false;
  *minutes = (uint16_t) (h * 60 + m);
  return true;
}

static std::string fmt_hhmm(uint16_t minutes) {
  char b[8];
  snprintf(b, sizeof(b), "%02u:%02u", minutes / 60 % 24, minutes % 60);
  return b;
}

static const char *heating_label(HeatingMode m) {
  switch (m) {
    case HeatingMode::HEATING_MODE_ECO: return "eco";
    case HeatingMode::HEATING_MODE_VARIO_HEAT_NIGHT: return "night";
    case HeatingMode::HEATING_MODE_HIGH: return "high";
    case HeatingMode::HEATING_MODE_VARIO_HEAT_AUTO: return "auto";
    case HeatingMode::HEATING_MODE_BOOST: return "boost";
    default: return "off";
  }
}

// Fan-Index wie in der ESPHome-Version: 0 off, 1 eco/night, 2 high/auto, 3 boost.
static int fan_index(HeatingMode m) {
  switch (m) {
    case HeatingMode::HEATING_MODE_ECO:
    case HeatingMode::HEATING_MODE_VARIO_HEAT_NIGHT: return 1;
    case HeatingMode::HEATING_MODE_HIGH:
    case HeatingMode::HEATING_MODE_VARIO_HEAT_AUTO: return 2;
    case HeatingMode::HEATING_MODE_BOOST: return 3;
    default: return 0;
  }
}

static const char *const CLIMATE_FAN[4] = {"off", "low", "medium", "high"};

static void mix_pair(int idx, EnergyMix *em, ElectricPowerLevel *el) {
  switch (idx) {
    case 1: *em = EnergyMix::ENERGY_MIX_MIX; *el = ElectricPowerLevel::ELECTRIC_POWER_LEVEL_900; break;
    case 2: *em = EnergyMix::ENERGY_MIX_MIX; *el = ElectricPowerLevel::ELECTRIC_POWER_LEVEL_1800; break;
    case 3: *em = EnergyMix::ENERGY_MIX_ELECTRICITY; *el = ElectricPowerLevel::ELECTRIC_POWER_LEVEL_900; break;
    case 4: *em = EnergyMix::ENERGY_MIX_ELECTRICITY; *el = ElectricPowerLevel::ELECTRIC_POWER_LEVEL_1800; break;
    default: *em = EnergyMix::ENERGY_MIX_GAS; *el = ElectricPowerLevel::ELECTRIC_POWER_LEVEL_0; break;
  }
}

// ---------------------------------------------------------------- Konstruktion / Setup
TrumaBridge::TrumaBridge(TrumaiNetBoxApp *app, MqttTransport *transport, const BridgeConfig &cfg)
    : app_(app), transport_(transport), cfg_(cfg) {}

void TrumaBridge::setup() {
  if (this->setup_done_)
    return;
  this->setup_done_ = true;

  this->app_->get_heater()->add_on_message_callback([this](const StatusFrameHeater *s) { this->on_heater_(s); });
  this->app_->get_timer()->add_on_message_callback([this](const StatusFrameTimer *s) { this->on_timer_(s); });
  this->app_->get_clock()->add_on_message_callback([this](const StatusFrameClock *s) { this->on_clock_(s); });
  this->app_->get_aircon_manual()->add_on_message_callback(
      [this](const StatusFrameAirconManual *s) { this->on_aircon_manual_(s); });
  this->app_->get_aircon_auto()->add_on_message_callback(
      [this](const StatusFrameAirconAuto *s) { this->on_aircon_auto_(s); });
  // Experimentelle Diagnosewerte (PID 0x22 / 0x16 / Vent-Mode), wie in der ESPHome-Version.
  this->app_->add_on_status_2_callback([this](uint8_t b0, uint8_t b1) {
    this->pub_num_("heater/pid22_byte0", b0);
    this->pub_num_("heater/pid22_byte1", b1);
    this->pub_bool_("heater/heating_demand", (b1 & 0x80) != 0);
  });
  this->app_->add_on_vent_mode_callback([this](uint8_t v) { this->pub_num_("heater/vent_mode", v); });
  this->app_->add_on_heater_flags_callback(
      [this](uint8_t flags) { this->pub_bool_("heater/mains_power", (flags & 0x02) != 0); });

  this->register_commands_();
  this->build_adapter_discovery_();
  this->build_common_discovery_();
  this->pub_("info/version", TRUMA_INETBOX_VERSION);
  this->publish_lin_status_();
}

// ---------------------------------------------------------------- Publish-Pfad
void TrumaBridge::pub_(const std::string &rel, const std::string &value) {
  auto it = this->state_.find(rel);
  if (it != this->state_.end() && it->second == value)
    return;
  this->state_[rel] = value;
  if (this->synced_)
    this->queue_(Msg{Msg::PUBLISH, this->t_(rel), value, 0, true});
}

void TrumaBridge::pub_adapter_(const std::string &rel, const std::string &value) {
  auto it = this->adapter_state_.find(rel);
  if (it != this->adapter_state_.end() && it->second == value)
    return;
  this->adapter_state_[rel] = value;
  if (this->synced_)
    this->queue_(Msg{Msg::PUBLISH, this->ta_(rel), value, 0, true});
}

void TrumaBridge::pub_num_(const std::string &rel, float v) {
  if (std::isnan(v)) {
    this->pub_(rel, "unknown");
    return;
  }
  char b[24];
  if (v == std::floor(v))
    snprintf(b, sizeof(b), "%.0f", v);
  else
    snprintf(b, sizeof(b), "%.1f", v);
  this->pub_(rel, b);
}

void TrumaBridge::resync_() {
  this->tx_.clear();
  this->disc_marker_ = false;
  this->disc_cursor_ = 0;
  this->synced_ = true;
  for (auto &c : this->commands_)
    this->queue_(Msg{Msg::SUBSCRIBE, c.first, "", 1, false});
  if (this->adapter_commands_ != nullptr)
    for (const auto &t : this->adapter_commands_->topics())
      this->queue_(Msg{Msg::SUBSCRIBE, t, "", 1, false});
  if (this->cfg_.discovery_enabled)
    this->queue_(Msg{Msg::SUBSCRIBE, this->cfg_.discovery_prefix + "/status", "", 1, false});
  this->queue_(Msg{Msg::PUBLISH, this->ta_("status"), "online", 1, true});
  if (this->cfg_.discovery_enabled)
    this->queue_discovery_();
  for (auto &s : this->adapter_state_)
    this->queue_(Msg{Msg::PUBLISH, this->ta_(s.first), s.second, 0, true});
  for (auto &s : this->state_)
    this->queue_(Msg{Msg::PUBLISH, this->t_(s.first), s.second, 0, true});
}

void TrumaBridge::queue_discovery_() {
  this->disc_cursor_ = 0;  // von vorn; läuft schon ein Platzhalter, beginnt er neu
  if (!this->disc_marker_) {
    this->disc_marker_ = true;
    this->queue_(Msg{Msg::DISCOVERY, "", "", 0, false});
  }
}

void TrumaBridge::drain_tx_() {
  for (int i = 0; i < TX_PER_LOOP && !this->tx_.empty() && this->transport_->connected(); i++) {
    const Msg &m = this->tx_.front();
    if (m.kind == Msg::DISCOVERY) {
      if (this->disc_cursor_ >= this->discovery_.size()) {  // alle gesendet
        this->tx_.pop_front();
        this->disc_marker_ = false;
        this->disc_cursor_ = 0;
        if (this->disc_hook_)
          this->disc_hook_();
        continue;
      }
      const Msg &d = this->discovery_[this->disc_cursor_];
      const bool ok = d.kind == Msg::PUBLISH ? this->transport_->publish(d.topic, d.payload, d.qos, d.retain) : this->transport_->subscribe(d.topic, d.qos);
      if (!ok)
        break;  // später erneut (der Zähler bleibt stehen)
      this->disc_cursor_++;
      continue;
    }
    bool ok = m.kind == Msg::PUBLISH ? this->transport_->publish(m.topic, m.payload, m.qos, m.retain)
                                     : this->transport_->subscribe(m.topic, m.qos);
    if (!ok)
      break;  // später erneut
    this->tx_.pop_front();
  }
}

void TrumaBridge::loop(uint32_t now_ms) {
  if (this->disconnected_event_.exchange(false)) {
    this->synced_ = false;
    this->tx_.clear();
    this->disc_marker_ = false;
    this->disc_cursor_ = 0;
  }
  if (this->connected_event_.exchange(false))
    this->resync_();

  {
    std::lock_guard<std::mutex> lock(this->rx_mutex_);
    this->rx_work_.swap(this->rx_);
  }
  for (auto &m : this->rx_work_)
    this->process_command_(m.first, m.second);
  this->rx_work_.clear();
  this->rs485_.process([this](uint8_t fn, uint16_t value) { return this->apply_rs485_(fn, value); });  // Wünsche über RS485 (CS)
  if (this->adapter_commands_ != nullptr)
    this->adapter_commands_->dispatch();

  if (this->clock_) {  // Zustand von clock/from_cp bei Änderung veröffentlichen (auch durch RS485/cfg), nur im Slave-Betrieb
    const int cur = this->clock_->available() ? (this->clock_->from_cp() ? 1 : 0) : -1;
    if (cur != this->clock_from_cp_pub_) {
      this->clock_from_cp_pub_ = cur;
      if (cur >= 0) this->pub_bool_("clock/from_cp", cur == 1);
    }
  }
  if ((now_ms - this->last_status_ms_) >= 500) {
    this->last_status_ms_ = now_ms;
    this->publish_lin_status_();
    this->check_devices_();
  }
  this->drain_tx_();
}

void TrumaBridge::on_mqtt_message(const std::string &topic, const std::string &payload, bool retained) {
  if (this->adapter_commands_ != nullptr && this->adapter_commands_->handles(topic)) {
    this->adapter_commands_->on_message(topic, payload, retained);  // ignoriert retained Nachrichten selbst
    return;
  }
  if (retained)
    return;  // retained Befehle würden bei jedem Reconnect erneut ausgeführt -> ignorieren
  std::lock_guard<std::mutex> lock(this->rx_mutex_);
  if (this->rx_.size() < RX_QUEUE_MAX)
    this->rx_.emplace_back(topic, payload);
  else
    ESP_LOGW(TAG, LBA_T_TB_RX_QUEUE_FULL, topic.c_str());
}

// ---------------------------------------------------------------- Befehle
void TrumaBridge::cmd_(const std::string &rel, Handler h) { this->commands_[this->t_(rel)] = std::move(h); }

void TrumaBridge::result_(const std::string &rel, const std::string &err) {
  if (!this->synced_)
    return;
  std::string text = err.empty() ? "OK " + rel : "ERROR " + rel + ": " + err;
  this->queue_(Msg{Msg::PUBLISH, this->t_("command_result"), text, 0, false});
}

void TrumaBridge::process_command_(const std::string &full_topic, const std::string &payload) {
  if (this->cfg_.discovery_enabled && full_topic == this->cfg_.discovery_prefix + "/status") {
    // Home Assistant ist (neu) gestartet: Discovery erneut senden.
    if (lower(payload) == "online" && this->synced_)
      this->queue_discovery_();
    return;
  }
  auto it = this->commands_.find(full_topic);
  if (it == this->commands_.end())
    return;
  std::string rel = full_topic.substr(this->t_("").size());
  std::string err = it->second(payload);
  ESP_LOGI(TAG, LBA_T_TB_CMD, rel.c_str(), payload.c_str(), err.empty() ? "OK" : err.c_str());
  this->result_(rel, err);
}

bool TrumaBridge::is_vario_() const {
  return this->app_->get_heater_device() == TRUMA_DEVICE::HEATER_VARIO;
}
bool TrumaBridge::is_diesel_() const { return this->app_->get_heater_device() == TRUMA_DEVICE::HEATER_COMBI6D; }

std::string TrumaBridge::fan_label_(int idx) const {
  static const char *combi[4] = {"off", "eco", "high", "boost"};
  static const char *vario[4] = {"off", "night", "auto", "boost"};
  return (this->is_vario_() ? vario : combi)[idx & 3];
}

std::string TrumaBridge::mix_label_(int idx) const {
  static const char *names[5] = {"gas", "mix_1", "mix_2", "electric_1", "electric_2"};
  if (idx == 0 && this->is_diesel_())
    return "diesel";
  return names[idx % 5];
}

int TrumaBridge::mix_index_(EnergyMix mix, ElectricPowerLevel el) {
  switch (mix) {
    case EnergyMix::ENERGY_MIX_MIX:
      if (el == ElectricPowerLevel::ELECTRIC_POWER_LEVEL_900) return 1;
      if (el == ElectricPowerLevel::ELECTRIC_POWER_LEVEL_1800) return 2;
      return 0;
    case EnergyMix::ENERGY_MIX_ELECTRICITY:
      if (el == ElectricPowerLevel::ELECTRIC_POWER_LEVEL_900) return 3;
      if (el == ElectricPowerLevel::ELECTRIC_POWER_LEVEL_1800) return 4;
      return 0;
    default: return 0;  // GAS/DIESEL und alles Unbekannte
  }
}

static std::string ok(bool accepted) { return accepted ? std::string() : std::string(NOT_ACCEPTED); }
static std::string bad(const char *what, const std::string &v) { return std::string("invalid ") + what + " '" + v + "'"; }
static std::string clock_result(ClockResult r) {
  switch (r) {
    case ClockResult::OK: return std::string();
    case ClockResult::NOT_AVAILABLE: return "clock function only available as LIN slave (not in master or observer mode)";
    case ClockResult::CP_NOT_READY: return NOT_ACCEPTED;
    case ClockResult::BAD_TIME: return "invalid time";
    default: return "internal error (could not save setting)";
  }
}

static int parse_mix(const std::string &v) {
  if (v == "gas" || v == "diesel") return 0;
  if (v == "mix_1") return 1;
  if (v == "mix_2") return 2;
  if (v == "electric_1") return 3;
  if (v == "electric_2") return 4;
  return -1;
}

static int parse_fan(const std::string &v) {  // Select-Semantik (eco/high/boost bzw. night/auto/boost)
  if (v == "off") return 0;
  if (v == "eco" || v == "night") return 1;
  if (v == "high" || v == "auto") return 2;
  if (v == "boost") return 3;
  return -1;
}

static int parse_climate_fan(const std::string &v) {
  if (v == "off") return 0;
  if (v == "low") return 1;
  if (v == "medium") return 2;
  if (v == "high") return 3;
  return -1;
}

bool TrumaBridge::set_fan_index_(int idx) {
  auto h = this->app_->get_heater();
  float temp = temp_code_to_decimal(h->pending_target_temp_room(), 0);
  if (idx > 0 && temp < ROOM_SWITCH_ON_TEMPERATURE)
    temp = ROOM_SWITCH_ON_TEMPERATURE;
  switch (idx) {
    case 1: return h->action_heater_room(to_u8(temp), h->fan_mode_heating_mode(false));
    case 2: return h->action_heater_room(to_u8(temp), h->fan_mode_heating_mode(true));
    case 3: return h->action_heater_room(to_u8(temp), HeatingMode::HEATING_MODE_BOOST);
    default: return h->action_heater_room(0, HeatingMode::HEATING_MODE_OFF);
  }
}

bool TrumaBridge::set_energy_mix_(int idx) {
  EnergyMix em;
  ElectricPowerLevel el;
  mix_pair(idx, &em, &el);
  return this->app_->get_heater()->action_heater_energy_mix(em, el);
}

void TrumaBridge::register_commands_() {
  // ---- Heater: Raum
  this->cmd_("heater/room/target_temperature/set", [this](const std::string &p) -> std::string {
    float v;
    if (!parse_float(lower(p), &v)) return bad("number", p);
    return ok(this->app_->get_heater()->action_heater_room(to_u8(v)));
  });
  this->cmd_("heater/room/mode/set", [this](const std::string &p) -> std::string {
    auto v = lower(p);
    auto h = this->app_->get_heater();
    if (v == "heat") {
      if (h->pending_target_temp_room() == TargetTemp::TARGET_TEMP_OFF)
        return ok(h->action_heater_room(ROOM_SWITCH_ON_TEMPERATURE));
      return "";  // läuft bereits
    }
    if (v == "off") return ok(h->action_heater_room(0));
    return bad("mode (heat|off)", p);
  });
  this->cmd_("heater/room/fan_mode/set", [this](const std::string &p) -> std::string {
    int idx = parse_climate_fan(lower(p));
    if (idx < 0) return bad("fan_mode (off|low|medium|high)", p);
    return ok(this->set_fan_index_(idx));
  });
  this->cmd_("heater/fan_mode/set", [this](const std::string &p) -> std::string {
    int idx = parse_fan(lower(p));
    if (idx < 0) return bad("fan_mode (off|eco|high|boost bzw. off|night|auto|boost)", p);
    return ok(this->set_fan_index_(idx));
  });
  // ---- Heater: Wasser
  this->cmd_("heater/water/target_temperature/set", [this](const std::string &p) -> std::string {
    float v;
    if (!parse_float(lower(p), &v)) return bad("number", p);
    return ok(this->app_->get_heater()->action_heater_water(to_u8(v)));
  });
  this->cmd_("heater/water/mode/set", [this](const std::string &p) -> std::string {
    auto v = lower(p);
    auto h = this->app_->get_heater();
    if (v == "heat") {
      if (h->pending_target_temp_water() == TargetTemp::TARGET_TEMP_OFF)
        return ok(h->action_heater_water(WATER_SWITCH_ON_TEMPERATURE));
      return "";
    }
    if (v == "off") return ok(h->action_heater_water((uint8_t) 0));
    return bad("mode (heat|off)", p);
  });
  // ---- Heater: Energie
  this->cmd_("heater/energy_mix/set", [this](const std::string &p) -> std::string {
    int idx = parse_mix(lower(p));
    if (idx < 0) return bad("energy_mix (gas|diesel|mix_1|mix_2|electric_1|electric_2)", p);
    return ok(this->set_energy_mix_(idx));
  });
  this->cmd_("heater/electric_power_level/set", [this](const std::string &p) -> std::string {
    float v;
    if (!parse_float(lower(p), &v) || v < 0 || v > 1800) return bad("power level (0|900|1800)", p);
    return ok(this->app_->get_heater()->action_heater_electric_power_level((uint16_t) v));
  });

  // ---- Timer (gestagte Parameter)
  this->cmd_("timer/start/set", [this](const std::string &p) -> std::string {
    uint16_t m;
    if (!parse_hhmm(lower(p), &m)) return bad("time (HH:MM)", p);
    return this->stage_edit_([&]() { this->stage_.start = m; return std::string(); });
  });
  this->cmd_("timer/stop/set", [this](const std::string &p) -> std::string {
    uint16_t m;
    if (!parse_hhmm(lower(p), &m)) return bad("time (HH:MM)", p);
    return this->stage_edit_([&]() { this->stage_.stop = m; return std::string(); });
  });
  this->cmd_("timer/room_temperature/set", [this](const std::string &p) -> std::string {
    float v;
    if (!parse_float(lower(p), &v) || v < 0 || v > 30) return bad("temperature (0=off, 5..30)", p);
    return this->stage_edit_([&]() { this->stage_.room = to_u8(v); return std::string(); });
  });
  this->cmd_("timer/heating_mode/set", [this](const std::string &p) -> std::string {
    auto v = lower(p);
    HeatingMode m;
    if (v == "eco") m = HeatingMode::HEATING_MODE_ECO;
    else if (v == "high") m = HeatingMode::HEATING_MODE_HIGH;
    else if (v == "night") m = HeatingMode::HEATING_MODE_VARIO_HEAT_NIGHT;
    else if (v == "auto") m = HeatingMode::HEATING_MODE_VARIO_HEAT_AUTO;
    else if (v == "boost") m = HeatingMode::HEATING_MODE_BOOST;
    else return bad("heating_mode (eco|high|boost bzw. night|auto|boost)", p);
    return this->stage_edit_([&]() { this->stage_.mode = m; return std::string(); });
  });
  this->cmd_("timer/water_temperature/set", [this](const std::string &p) -> std::string {
    auto v = lower(p);
    int w;
    if (v == "off" || v == "0") w = 0;
    else if (v == "eco" || v == "40") w = 40;
    else if (v == "high" || v == "60") w = 60;
    else if (v == "boost" || v == "80") w = 80;
    else return bad("water temperature (off|eco|high|boost)", p);
    return this->stage_edit_([&]() { this->stage_.water = (uint8_t) w; return std::string(); });
  });
  this->cmd_("timer/energy_mix/set", [this](const std::string &p) -> std::string {
    int idx = parse_mix(lower(p));
    if (idx < 0) return bad("energy_mix (gas|diesel|mix_1|mix_2|electric_1|electric_2)", p);
    return this->stage_edit_([&]() { this->stage_.mix = idx; return std::string(); });
  });
  this->cmd_("timer/active/set", [this](const std::string &p) -> std::string {
    auto v = lower(p);
    if (v == "on") {
      if (!this->stage_.loaded) return "timer status not received yet";
      bool r = this->timer_send_();
      if (r) this->timer_active_ = true;
      this->rs485_timer_();
      return ok(r);
    }
    if (v == "off") {
      bool r = this->app_->get_timer()->action_timer_disable();
      if (r) this->timer_active_ = false;
      this->rs485_timer_();
      return ok(r);
    }
    return bad("state (ON|OFF)", p);
  });

  // ---- Uhr
  this->cmd_("clock/sync/set", [this](const std::string &) -> std::string {
    if (this->clock_)
      return clock_result(this->clock_->sync_to_cp());
    return ok(this->app_->get_clock()->action_write_time());
  });
  // Uhrzeit setzen: HH:MM:SS (Home-Assistant-Textfeld), auch HH:MM oder HHMMSS. Stellt die ESP-Uhr und schreibt sie in den CP Plus.
  this->cmd_("clock/set_time/set", [this](const std::string &p) -> std::string {
    ClockHms t;
    if (!clock_parse_time(p, &t)) return bad("time (HH:MM:SS)", p);
    if (!this->clock_) return "clock control not available";
    const std::string r = clock_result(this->clock_->set_time(t));
    if (r.empty()) this->pub_("clock/set_time", clock_format(t));
    return r;
  });
  // Richtung: ON = der CP Plus stellt die ESP-Uhr (SNTP aus), OFF = die ESP-Uhr stellt den CP Plus (Standard). Dauerhaft gespeichert.
  this->cmd_("clock/from_cp/set", [this](const std::string &p) -> std::string {
    auto v = lower(p);
    bool on;
    if (v == "on" || v == "1") on = true;
    else if (v == "off" || v == "0") on = false;
    else return bad("state (ON|OFF)", p);
    if (!this->clock_) return "clock control not available";
    return clock_result(this->clock_->set_from_cp(on));
  });

  // ---- Klimaanlage manuell (Aventa)
  this->cmd_("aircon/mode/set", [this](const std::string &p) -> std::string {
    auto v = lower(p);
    AirconMode m;
    if (v == "off") m = AirconMode::AIRCON_MODE_OFF;
    else if (v == "ventilation") m = AirconMode::AIRCON_MODE_VENTILATION;
    else if (v == "cooling") m = AirconMode::AIRCON_MODE_COOLING;
    else if (v == "heating") m = AirconMode::AIRCON_MODE_HEATING;
    else if (v == "auto") m = AirconMode::AIRCON_MODE_AUTO;
    else return bad("mode (off|ventilation|cooling|heating|auto)", p);
    return ok(this->app_->get_aircon_manual()->action_set_mode(m));
  });
  this->cmd_("aircon/vent_mode/set", [this](const std::string &p) -> std::string {
    auto v = lower(p);
    AirconVentMode m;
    if (v == "low") m = AirconVentMode::AIRCON_VENT_LOW;
    else if (v == "mid") m = AirconVentMode::AIRCON_VENT_MID;
    else if (v == "high") m = AirconVentMode::AIRCON_VENT_HIGH;
    else if (v == "night") m = AirconVentMode::AIRCON_VENT_NIGHT;
    else if (v == "auto") m = AirconVentMode::AIRCON_VENT_AUTO;
    else return bad("vent_mode (low|mid|high|night|auto)", p);
    return ok(this->app_->get_aircon_manual()->action_set_vent_mode(m));
  });
  this->cmd_("aircon/target_temperature/set", [this](const std::string &p) -> std::string {
    float v;
    if (!parse_float(lower(p), &v)) return bad("number", p);
    return ok(this->app_->get_aircon_manual()->action_set_temp(v));
  });
  this->cmd_("aircon/light/set", [this](const std::string &p) -> std::string {
    float v;
    if (!parse_float(lower(p), &v) || v < 0 || v > 5) return bad("light level (0..5)", p);
    return ok(this->app_->get_aircon_manual()->action_set_light(to_u8(v)));
  });
  this->cmd_("aircon/climate_mode/set", [this](const std::string &p) -> std::string {
    auto v = lower(p);
    AirconMode m;
    if (v == "off") m = AirconMode::AIRCON_MODE_OFF;
    else if (v == "cool") m = AirconMode::AIRCON_MODE_COOLING;
    else if (v == "heat") m = AirconMode::AIRCON_MODE_HEATING;
    else if (v == "heat_cool" || v == "auto") m = AirconMode::AIRCON_MODE_AUTO;
    else if (v == "fan_only") m = AirconMode::AIRCON_MODE_VENTILATION;
    else return bad("mode (off|cool|heat|heat_cool|fan_only)", p);
    return ok(this->app_->get_aircon_manual()->action_set_mode(m));
  });
  this->cmd_("aircon/climate_fan_mode/set", [this](const std::string &p) -> std::string {
    auto v = lower(p);
    AirconVentMode m;
    if (v == "auto") m = AirconVentMode::AIRCON_VENT_AUTO;
    else if (v == "low") m = AirconVentMode::AIRCON_VENT_LOW;
    else if (v == "medium") m = AirconVentMode::AIRCON_VENT_MID;
    else if (v == "high") m = AirconVentMode::AIRCON_VENT_HIGH;
    else return bad("fan_mode (auto|low|medium|high)", p);
    return ok(this->app_->get_aircon_manual()->action_set_vent_mode(m));
  });

  // ---- Klimaautomatik (experimentell)
  this->cmd_("aircon_auto/target_temperature/set", [this](const std::string &p) -> std::string {
    float v;
    if (!parse_float(lower(p), &v)) return bad("number", p);
    return ok(this->app_->get_aircon_auto()->action_set_temp(v));
  });
  this->cmd_("aircon_auto/mode/set", [this](const std::string &p) -> std::string {
    auto v = lower(p);
    auto a = this->app_->get_aircon_auto();
    if (v == "off") return ok(a->action_set_temp(0));
    if (v == "auto")
      return ok(a->action_set_temp(temp_code_to_decimal(a->pending_target_temp(), AIRCON_AUTO_TEMPERATURE_DEFAULT)));
    return bad("mode (off|auto)", p);
  });
}

// ---------------------------------------------------------------- Timer
std::string TrumaBridge::stage_edit_(const std::function<std::string()> &apply) {
  if (!this->stage_.loaded)
    return "timer status not received yet";
  std::string err = apply();
  if (!err.empty())
    return err;
  this->stage_user_ms_ = esphome::millis();
  this->stage_user_touched_ = true;
  this->publish_stage_();
  if (this->timer_active_)
    return ok(this->timer_send_());  // Timer läuft: geänderte Parameter sofort ans CP Plus
  return "";
}

bool TrumaBridge::timer_send_() {
  EnergyMix em;
  ElectricPowerLevel el;
  mix_pair(this->stage_.mix, &em, &el);
  return this->app_->get_timer()->action_timer_activate(this->stage_.start, this->stage_.stop, this->stage_.room,
                                                        this->stage_.mode, this->stage_.water, em, el);
}

void TrumaBridge::publish_stage_() {
  this->pub_("timer/start", fmt_hhmm(this->stage_.start));
  this->pub_("timer/stop", fmt_hhmm(this->stage_.stop));
  this->pub_num_("timer/room_temperature", this->stage_.room);
  this->pub_("timer/heating_mode", heating_label(this->stage_.mode));
  const char *w = this->stage_.water >= 80 ? "boost" : this->stage_.water >= 60 ? "high" : this->stage_.water >= 40 ? "eco" : "off";
  this->pub_("timer/water_temperature", w);
  this->pub_("timer/energy_mix", this->mix_label_(this->stage_.mix));
  this->rs485_timer_();
}

// ---------------------------------------------------------------- Status-Callbacks
void TrumaBridge::on_heater_(const StatusFrameHeater *s) {
  this->pub_num_("heater/room/current_temperature", temp_code_to_decimal(s->current_temp_room));
  this->pub_num_("heater/water/current_temperature", temp_code_to_decimal(s->current_temp_water));
  this->pub_num_("heater/room/target_temperature", temp_code_to_decimal(s->target_temp_room, 0));
  this->pub_num_("heater/water/target_temperature", water_temp_200_fix(temp_code_to_decimal(s->target_temp_water, 0)));
  const bool room_on = s->target_temp_room != TargetTemp::TARGET_TEMP_OFF;
  const bool water_on = s->target_temp_water != TargetTemp::TARGET_TEMP_OFF;
  this->pub_("heater/room/mode", room_on ? "heat" : "off");
  this->pub_("heater/water/mode", water_on ? "heat" : "off");
  this->pub_bool_("heater/room_active", room_on);
  this->pub_bool_("heater/water_active", water_on);

  const int fan = fan_index(s->heating_mode);
  this->pub_("heater/room/fan_mode", CLIMATE_FAN[fan]);
  this->pub_("heater/fan_mode", this->fan_label_(fan));
  this->pub_num_("heater/heating_mode_raw", (float) static_cast<uint16_t>(s->heating_mode));

  this->pub_("heater/energy_mix", this->mix_label_(mix_index_(s->energy_mix_a, s->el_power_level_a)));
  this->pub_num_("heater/electric_power_level", (float) static_cast<uint16_t>(s->el_power_level_a));
  this->pub_num_("heater/energy_mix_raw", (float) static_cast<uint8_t>(s->energy_mix_a));
  this->pub_bool_("heater/energy_gas", s->energy_mix_a == EnergyMix::ENERGY_MIX_GAS);
  this->pub_bool_("heater/energy_diesel", s->energy_mix_a == EnergyMix::ENERGY_MIX_DIESEL);
  this->pub_bool_("heater/energy_mix_1", s->energy_mix_a == EnergyMix::ENERGY_MIX_MIX &&
                                             s->el_power_level_a == ElectricPowerLevel::ELECTRIC_POWER_LEVEL_900);
  this->pub_bool_("heater/energy_mix_2", s->energy_mix_a == EnergyMix::ENERGY_MIX_MIX &&
                                             s->el_power_level_a == ElectricPowerLevel::ELECTRIC_POWER_LEVEL_1800);
  this->pub_bool_("heater/energy_electric", s->energy_mix_a == EnergyMix::ENERGY_MIX_ELECTRICITY);

  this->pub_num_("heater/operating_status", (float) static_cast<uint8_t>(s->operating_status));
  this->pub_("heater/operating_status_text", operating_status_to_str(s->operating_status));
  this->pub_num_("heater/error_code", (float) (s->error_code_high * 100 + s->error_code_low));
  this->pub_bool_("heater/has_error", this->app_->get_heater()->has_error());
  this->rs485_heater_(s);
}

void TrumaBridge::on_timer_(const StatusFrameTimer *s) {
  this->timer_active_ = s->timer_active == TimerActive::TIMER_ACTIVE_ON;
  this->pub_bool_("timer/active", this->timer_active_);
  this->pub_bool_("timer/room_active", s->timer_target_temp_room != TargetTemp::TARGET_TEMP_OFF);
  this->pub_bool_("timer/water_active", s->timer_target_temp_water != TargetTemp::TARGET_TEMP_OFF);

  // Parameter-Staging: Die gestagten Werte gehören dem Nutzer, solange der Timer nicht läuft.
  // Läuft er, ist das CP Plus maßgeblich (z.B. Änderung am Bedienpanel) - außer unmittelbar nach
  // einer eigenen Änderung (Status-Frame kann noch den alten Stand tragen).
  const bool hold = this->stage_user_touched_ && (esphome::millis() - this->stage_user_ms_) < STAGE_HOLD_MS;
  if (!this->stage_.loaded || (this->timer_active_ && !hold)) {
    this->stage_.loaded = true;
    this->stage_.start = (uint16_t) (s->timer_start_hours * 60 + s->timer_start_minutes);
    this->stage_.stop = (uint16_t) (s->timer_stop_hours * 60 + s->timer_stop_minutes);
    this->stage_.room = to_u8(std::round(temp_code_to_decimal(s->timer_target_temp_room, 0)));
    this->stage_.mode = s->timer_heating_mode == HeatingMode::HEATING_MODE_OFF ? HeatingMode::HEATING_MODE_ECO
                                                                              : s->timer_heating_mode;
    this->stage_.water = to_u8(std::round(water_temp_200_fix(temp_code_to_decimal(s->timer_target_temp_water, 0))));
    this->stage_.mix = mix_index_(s->timer_energy_mix_a, s->timer_el_power_level_a);
  }
  this->publish_stage_();
}

void TrumaBridge::on_clock_(const StatusFrameClock *s) {
  char b[12];
  snprintf(b, sizeof(b), "%02u:%02u:%02u", s->clock_hour, s->clock_minute, s->clock_second);
  this->pub_("clock/time", b);
}

void TrumaBridge::on_aircon_manual_(const StatusFrameAirconManual *s) {
  const char *mode = "off";
  const char *cmode = "off";
  switch (s->mode) {
    case AirconMode::AIRCON_MODE_VENTILATION: mode = "ventilation"; cmode = "fan_only"; break;
    case AirconMode::AIRCON_MODE_COOLING: mode = "cooling"; cmode = "cool"; break;
    case AirconMode::AIRCON_MODE_HEATING: mode = "heating"; cmode = "heat"; break;
    case AirconMode::AIRCON_MODE_AUTO: mode = "auto"; cmode = "heat_cool"; break;
    default: break;
  }
  const char *vent = "low";
  const char *cfan = "low";
  switch (s->vent_mode) {
    case AirconVentMode::AIRCON_VENT_MID: vent = "mid"; cfan = "medium"; break;
    case AirconVentMode::AIRCON_VENT_HIGH: vent = "high"; cfan = "high"; break;
    case AirconVentMode::AIRCON_VENT_NIGHT: vent = "night"; cfan = "low"; break;
    case AirconVentMode::AIRCON_VENT_AUTO: vent = "auto"; cfan = "auto"; break;
    default: break;
  }
  this->pub_("aircon/mode", mode);
  this->pub_("aircon/climate_mode", cmode);
  this->pub_("aircon/vent_mode", vent);
  this->pub_("aircon/climate_fan_mode", cfan);
  this->pub_num_("aircon/target_temperature", temp_code_to_decimal(s->target_temp_aircon, 15));
  this->pub_num_("aircon/current_temperature", temp_code_to_decimal(s->current_temp_aircon));
  this->pub_num_("aircon/light", (float) (s->light / AIRCON_LIGHT_STEP));
  this->rs485_aircon_(s);
}

void TrumaBridge::on_aircon_auto_(const StatusFrameAirconAuto *s) {
  const bool on = s->target_temp_aircon_auto != TargetTemp::TARGET_TEMP_OFF;
  this->pub_bool_("aircon_auto/active", on);
  this->pub_("aircon_auto/mode", on ? "auto" : "off");
  this->pub_num_("aircon_auto/target_temperature", temp_code_to_decimal(s->target_temp_aircon_auto, 0));
  this->pub_num_("aircon_auto/current_temperature", temp_code_to_decimal(s->current_temp_room));
}

// ---------------------------------------------------------------- RS485 (CS)
// Temperatur in 0,1 °C als int16 (Zweierkomplement in uint16); unbekannt (NAN) = 0xFFFF
static uint16_t rs485_temp_x10(float c) {
  if (!std::isfinite(c))
    return truma_rs485::kUnknown;
  const long v = std::lround(c * 10.0f);
  return static_cast<uint16_t>(static_cast<int16_t>(v < -32768 ? -32768 : (v > 32767 ? 32767 : v)));
}

void TrumaBridge::rs485_heater_(const StatusFrameHeater *s) {
  truma_rs485::Heater h;
  const float room = temp_code_to_decimal(s->target_temp_room, 0);
  h.room_target = to_u8(std::round(room));
  h.room_active = s->target_temp_room != TargetTemp::TARGET_TEMP_OFF;
  h.water_active = s->target_temp_water != TargetTemp::TARGET_TEMP_OFF;
  const float water = water_temp_200_fix(temp_code_to_decimal(s->target_temp_water, 0));  // 0 / 40 / 60 / 80
  h.water = water < 20 ? 0 : (water < 50 ? 1 : (water < 70 ? 2 : 3));
  h.fan = static_cast<uint8_t>(fan_index(s->heating_mode));
  h.mix = static_cast<uint8_t>(mix_index_(s->energy_mix_a, s->el_power_level_a));
  h.error_code = static_cast<uint16_t>(s->error_code_high * 100 + s->error_code_low);
  h.has_error = this->app_->get_heater()->has_error();
  h.room_temp = rs485_temp_x10(temp_code_to_decimal(s->current_temp_room));
  h.water_temp = rs485_temp_x10(temp_code_to_decimal(s->current_temp_water));
  h.power_w = static_cast<uint16_t>(s->el_power_level_a);
  this->rs485_.set_heater(h);
}

void TrumaBridge::rs485_aircon_(const StatusFrameAirconManual *s) {
  truma_rs485::Aircon a;
  switch (s->mode) {
    case AirconMode::AIRCON_MODE_VENTILATION: a.mode = 1; break;
    case AirconMode::AIRCON_MODE_COOLING: a.mode = 2; break;
    case AirconMode::AIRCON_MODE_HEATING: a.mode = 3; break;
    case AirconMode::AIRCON_MODE_AUTO: a.mode = 4; break;
    default: a.mode = 0; break;
  }
  switch (s->vent_mode) {
    case AirconVentMode::AIRCON_VENT_MID: a.vent = 1; break;
    case AirconVentMode::AIRCON_VENT_HIGH: a.vent = 2; break;
    case AirconVentMode::AIRCON_VENT_NIGHT: a.vent = 3; break;
    case AirconVentMode::AIRCON_VENT_AUTO: a.vent = 4; break;
    default: a.vent = 0; break;
  }
  const float t = temp_code_to_decimal(s->target_temp_aircon, 15);  // 15 = aus/nicht gesetzt (wie aircon/target_temperature)
  a.target = t < 16 ? 0 : (t > 31 ? 31 : to_u8(std::round(t)));
  a.temp = rs485_temp_x10(temp_code_to_decimal(s->current_temp_aircon));
  const unsigned light = s->light / AIRCON_LIGHT_STEP;
  a.light = light > 5 ? 5 : static_cast<uint8_t>(light);
  this->rs485_.set_aircon(a);
}

// Dieselben Wege wie die MQTT-Befehle (Kopplungen wie "Gebläse hebt das Soll auf 5 °C" gelten damit auch hier).
bool TrumaBridge::apply_rs485_(uint8_t fn, uint16_t v) {
  switch (fn) {
    case truma_rs485::FN_ROOM_TARGET: return this->app_->get_heater()->action_heater_room(v);
    case truma_rs485::FN_FAN: return this->set_fan_index_(v);
    case truma_rs485::FN_WATER: {
      static const uint8_t kWaterC[4] = {0, 40, 60, 80};
      return this->app_->get_heater()->action_heater_water(kWaterC[v & 3]);
    }
    case truma_rs485::FN_MIX: return this->set_energy_mix_(v);
    case truma_rs485::FN_AC_MODE: {
      static const AirconMode kModes[5] = {AirconMode::AIRCON_MODE_OFF, AirconMode::AIRCON_MODE_VENTILATION, AirconMode::AIRCON_MODE_COOLING,
                                           AirconMode::AIRCON_MODE_HEATING, AirconMode::AIRCON_MODE_AUTO};
      return v < 5 && this->app_->get_aircon_manual()->action_set_mode(kModes[v]);
    }
    case truma_rs485::FN_AC_VENT: {
      static const AirconVentMode kVents[5] = {AirconVentMode::AIRCON_VENT_LOW, AirconVentMode::AIRCON_VENT_MID, AirconVentMode::AIRCON_VENT_HIGH,
                                               AirconVentMode::AIRCON_VENT_NIGHT, AirconVentMode::AIRCON_VENT_AUTO};
      return v < 5 && this->app_->get_aircon_manual()->action_set_vent_mode(kVents[v]);
    }
    case truma_rs485::FN_AC_TARGET: return this->app_->get_aircon_manual()->action_set_temp(static_cast<float>(v));
    case truma_rs485::FN_AC_LIGHT: return this->app_->get_aircon_manual()->action_set_light(v);
    case truma_rs485::FN_TIMER_START:
    case truma_rs485::FN_TIMER_STOP:
    case truma_rs485::FN_TIMER_ROOM:
    case truma_rs485::FN_TIMER_FAN:
    case truma_rs485::FN_TIMER_WATER:
    case truma_rs485::FN_TIMER_MIX:
    case truma_rs485::FN_TIMER_ACTIVE: return this->rs485_timer_edit_(fn, v);
    default: return false;
  }
}

// Wasser-Stufe (RS485-Code 0..3) <-> Solltemperatur der gestagten Werte (0 / 40 / 60 / 80 °C), dieselben Schwellen wie publish_stage_
static const uint8_t kStageWaterC[4] = {0, 40, 60, 80};

bool TrumaBridge::rs485_timer_edit_(uint8_t fn, uint16_t v) {
  if (!this->stage_.loaded)
    return false;  // Timer-Status noch nicht empfangen (wie MQTT)
  if (fn == truma_rs485::FN_TIMER_ACTIVE) {
    bool r;
    if (v == 1) {
      r = this->timer_send_();
      if (r)
        this->timer_active_ = true;
    } else {
      r = this->app_->get_timer()->action_timer_disable();
      if (r)
        this->timer_active_ = false;
    }
    this->rs485_timer_();
    return r;
  }
  auto h = this->app_->get_heater();
  switch (fn) {
    case truma_rs485::FN_TIMER_START: this->stage_.start = v; break;
    case truma_rs485::FN_TIMER_STOP: this->stage_.stop = v; break;
    case truma_rs485::FN_TIMER_ROOM: this->stage_.room = (uint8_t) v; break;
    case truma_rs485::FN_TIMER_FAN:
      this->stage_.mode = v == 1 ? h->fan_mode_heating_mode(false) : v == 2 ? h->fan_mode_heating_mode(true) : HeatingMode::HEATING_MODE_BOOST;
      break;
    case truma_rs485::FN_TIMER_WATER: this->stage_.water = kStageWaterC[v & 3]; break;
    case truma_rs485::FN_TIMER_MIX: this->stage_.mix = (int) v; break;
    default: return false;
  }
  this->stage_user_ms_ = esphome::millis();
  this->stage_user_touched_ = true;
  this->publish_stage_();
  return this->timer_active_ ? this->timer_send_() : true;  // läuft der Timer, geht die Änderung sofort an den CP Plus (wie stage_edit_)
}

void TrumaBridge::rs485_timer_() {
  if (!this->stage_.loaded)
    return;
  truma_rs485::Timer t;
  t.active = this->timer_active_;
  t.start = this->stage_.start;
  t.stop = this->stage_.stop;
  t.room = this->stage_.room;
  const int fan = fan_index(this->stage_.mode);
  t.fan = fan < 1 ? 1 : (uint8_t) fan;  // die gestagte Betriebsart ist nie "aus" (siehe on_timer_)
  t.water = this->stage_.water >= 80 ? 3 : this->stage_.water >= 60 ? 2 : this->stage_.water >= 40 ? 1 : 0;
  t.mix = (uint8_t) this->stage_.mix;
  this->rs485_.set_timer(t);
}

// ---------------------------------------------------------------- Bus-/Geräte-Status
void TrumaBridge::publish_lin_status_() {
  // 1:1 die Logik des ESPHome-Binärsensors "CP Plus connected".
  bool connected;
  const uint32_t last_request = this->app_->get_last_cp_plus_request();
  if (this->app_->get_lin_bus_fault() || last_request == 0 || last_request == this->timed_out_request_) {
    connected = false;
  } else {
    const uint32_t since = esphome::micros() - last_request;
    if (since >= CP_PLUS_TIMEOUT_US)
      this->timed_out_request_ = last_request;
    connected = since < CP_PLUS_TIMEOUT_US;
  }
  this->cp_plus_connected_ = connected;
  this->rs485_.set_online(connected);
  this->rs485_.set_bus_fault(this->bus_fault());
  this->rs485_.set_aircon_present(this->app_->get_aircon_device() != TRUMA_DEVICE::UNKNOWN);
  this->pub_bool_("lin/cp_plus_connected", connected);
  this->pub_bool_("lin/bus_fault", this->bus_fault());

  const char *dev = "none";
  switch (this->app_->get_heater_device()) {
    case TRUMA_DEVICE::HEATER_COMBI4: dev = "combi4"; break;
    case TRUMA_DEVICE::HEATER_VARIO: dev = "vario"; break;
    case TRUMA_DEVICE::HEATER_COMBI6D: dev = "combi6d"; break;
    case TRUMA_DEVICE::CPPLUS_COMBI:
    case TRUMA_DEVICE::CPPLUS_VARIO: dev = "other"; break;
    default: break;
  }
  this->pub_("info/heater_device", dev);
  this->pub_bool_("info/aircon_present", this->app_->get_aircon_device() != TRUMA_DEVICE::UNKNOWN);
}

void TrumaBridge::check_devices_() {
  if (!this->heater_disc_done_ && this->app_->get_heater_device() != TRUMA_DEVICE::UNKNOWN) {
    this->heater_disc_done_ = true;
    this->build_heater_discovery_();
  }
  if (!this->aircon_disc_done_ && this->app_->get_aircon_device() != TRUMA_DEVICE::UNKNOWN) {
    this->aircon_disc_done_ = true;
    this->build_aircon_discovery_();
  }
}

}  // namespace lin_bus_adapter
