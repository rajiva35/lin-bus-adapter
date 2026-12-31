// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)


#include "freshjet.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "adapter_discovery.h"
#include "json.h"

#include "lba_text.h"

#ifdef ESP_PLATFORM
#include "esp_log.h"
#include "heap_mark.h"
#else
#define ESP_LOGD(tag, ...) ((void) (tag))
#define ESP_LOGI(tag, ...) ((void) (tag))
#define ESP_LOGW(tag, ...) ((void) (tag))
#define LBA_HEAP_MARK(tag, fmt) ((void) (tag))
#endif

namespace lin_bus_adapter {

namespace {
[[maybe_unused]] const char *TAG = "bt";
std::atomic<uint32_t> s_forget{0};  // zählt die Resets
bool due(uint32_t now, uint32_t at) { return static_cast<int32_t>(now - at) >= 0; }
int index_of(uint8_t param) {
  for (size_t i = 0; i < kFjParams.size(); i++)
    if (kFjParams[i] == param)
      return static_cast<int>(i);
  return -1;
}

// Texte in MQTT / Home Assistant, Reihenfolge = Rohwert bzw. Liste der Rohwerte
const char *const kModes[] = {"cool", "heat", "fan_only", "auto", "dry"};
struct Named {
  uint32_t value;
  const char *text;
};
const Named kFans[] = {{0, "low"}, {1, "medium"}, {2, "high"}, {3, "turbo"}, {5, "auto"}};
const Named kLimits[] = {{0, "4 A"}, {1, "5 A"}, {2, "6 A"}, {3, "7 A"}, {7, "unlimited"}};
template<size_t N> const char *text_of(const Named (&t)[N], uint32_t v) {
  for (const Named &n : t)
    if (n.value == v)
      return n.text;
  return nullptr;
}
template<size_t N> bool value_of(const Named (&t)[N], const std::string &s, uint32_t *v) {
  for (const Named &n : t)
    if (s == n.text) {
      *v = n.value;
      return true;
    }
  return false;
}

bool valid_value(uint8_t param, uint32_t v) {
  switch (param) {
    case FJ_POWER:
    case FJ_SLEEP:
    case FJ_LIGHT_IN:
    case FJ_LIGHT_OUT: return v <= 1;
    case FJ_MODE: return v < sizeof(kModes) / sizeof(kModes[0]);
    case FJ_FAN: return text_of(kFans, v) != nullptr;
    case FJ_LIMIT: return text_of(kLimits, v) != nullptr;
    case FJ_TARGET: return v >= FreshJet::kMinC * 1000u && v <= FreshJet::kMaxC * 1000u;
    default: return false;  // nur lesbar
  }
}
// Reihenfolge des Sendens: zuerst Ein/Aus, dann die Betriebsart (wie die Vorlage)
constexpr uint8_t kSendOrder[] = {FJ_POWER, FJ_MODE, FJ_TARGET, FJ_FAN, FJ_SLEEP, FJ_LIGHT_IN, FJ_LIGHT_OUT, FJ_LIMIT};
}  // namespace

void FreshJet::configure(const std::vector<BtAddr> &macs, std::function<uint32_t()> now_ms) {
  std::lock_guard<std::mutex> l(mu_);
  now_ = std::move(now_ms);
  mac_ = macs.empty() ? std::string() : bt_addr_str(macs.front());
  live_.start(now(), kStaleMs);
  generation_ = s_forget;
}

bool FreshJet::forgotten_locked() const { return generation_ != s_forget; }

void freshjet_on_config(const std::string &name, const std::string &value, BtLink *link) {
  if (!name.empty() && (name != "freshjet.mac" || !value.empty()))
    return;
  s_forget++;
  if (link != nullptr)
    link->forget_bonds();
  ESP_LOGI(TAG, "%s", LBA_T_FJ_LOG_FORGOTTEN);
}

bool FreshJet::online_locked() const {
  uint32_t v;
  return ready_ && get_locked(FJ_POWER, &v);
}

bool FreshJet::get_locked(uint8_t param, uint32_t *v) const {
  const int i = index_of(param);
  if (i < 0 || (have_ & (1u << i)) == 0)
    return false;
  *v = values_[i];
  return true;
}

bool FreshJet::shown_locked(uint8_t param, uint32_t *v) const {
  if (!get_locked(param, v))
    return false;
  const Wish &w = wish_[index_of(param)];
  if (w.active)
    *v = w.value;
  return true;
}

uint8_t FreshJet::request(uint8_t param, uint32_t value) {
  std::lock_guard<std::mutex> l(mu_);
  return request_locked(param, value);
}

uint8_t FreshJet::request_locked(uint8_t param, uint32_t value) {
  if (!online_locked())
    return rs485_dev::OFFLINE;
  uint32_t cur;
  if (param == FJ_LIMIT && !get_locked(FJ_LIMIT, &cur))
    return rs485_dev::UNKNOWN_FUNCTION;  // diese Anlage meldet keine Strombegrenzung (FJX)
  if (!valid_value(param, value))
    return rs485_dev::BAD_PARAM;
  bool any = false;
  for (const Wish &w : wish_)
    any = any || w.active;
  if (!any)
    failed_ = false;
  Wish &w = wish_[index_of(param)];
  w = Wish();
  w.active = true;
  w.value = value;
  write_state_ = RS485_WS_RUNNING;
  return rs485_dev::OK;
}

void FreshJet::drop_wish_locked(size_t i, bool ok) {
  wish_[i] = Wish();
  failed_ = failed_ || !ok;
  for (const Wish &w : wish_)
    if (w.active)
      return;
  write_state_ = failed_ ? RS485_WS_FAILED : RS485_WS_OK;
}

void FreshJet::on_connected(BtConn *c) {
  std::lock_guard<std::mutex> l(mu_);
  conn_ = c;
  ready_ = first_logged_ = dirty_ = wrote_ = false;
  have_ = 0;
  setup_deadline_ = now() + kSetupMs;
  if (forgotten_locked()) {
    conn_->close();
    return;
  }
  LBA_HEAP_MARK(TAG, LBA_T_HEAP_FJ_CONNECTED);
  if (!conn_->setup_secure(kFjWriteUuid, kFjNotifyUuid))
    conn_->close();
}

void FreshJet::on_setup(const BtAddr &, bool ok, uint16_t write_handle, uint16_t notify_handle) {
  std::lock_guard<std::mutex> l(mu_);
  if (conn_ == nullptr || ready_)
    return;
  if (!ok || forgotten_locked()) {
    ESP_LOGW(TAG, LBA_T_FJ_LOG_SETUP_FAIL, mac_.c_str());
    conn_->close();
    return;
  }
  ready_ = true;
  write_handle_ = write_handle;
  notify_handle_ = notify_handle;
  index_ = 0;
  next_subscribe_ = now();
  ESP_LOGI(TAG, LBA_T_FJ_LOG_READY, mac_.c_str());
  LBA_HEAP_MARK(TAG, LBA_T_HEAP_FJ_READY);
}

void FreshJet::on_disconnected(const BtAddr &) {
  std::lock_guard<std::mutex> l(mu_);
  conn_ = nullptr;
  ready_ = dirty_ = false;
  for (size_t i = 0; i < kFjParams.size(); i++)
    if (wish_[i].active)
      drop_wish_locked(i, false);
  have_ = 0;
}

void FreshJet::on_notify(const BtAddr &, uint16_t handle, const uint8_t *data, size_t len) {
  std::lock_guard<std::mutex> l(mu_);
  uint8_t param;
  uint32_t v;
  if (!ready_ || handle != notify_handle_ || !fj_decode(kFjReport, data, len, &param, &v))
    return;
  live_.seen(now());
  const int i = index_of(param);
  if (i < 0)
    return;
  if (wish_[i].active && wish_[i].sent && wish_[i].value == v)
    drop_wish_locked(static_cast<size_t>(i), true);
  if ((have_ & (1u << i)) == 0 || values_[i] != v) {
    values_[i] = v;
    have_ |= static_cast<uint16_t>(1u << i);
    dirty_ = true;
    change_ms_ = now();
  }
}

void FreshJet::tick(uint32_t t) {
  std::lock_guard<std::mutex> l(mu_);
  if (conn_ == nullptr)
    return;
  if (forgotten_locked()) {
    conn_->close();
    return;
  }
  if (!ready_) {
    if (due(t, setup_deadline_)) {
      ESP_LOGW(TAG, LBA_T_FJ_LOG_SETUP_FAIL, mac_.c_str());
      setup_deadline_ = t + kSetupMs;
      conn_->close();
    }
    return;
  }
  for (size_t i = 0; i < kFjParams.size(); i++) {  // nicht bestätigte Befehle aufgeben
    Wish &w = wish_[i];
    if (w.active && w.tried && static_cast<uint32_t>(t - w.tried_ms) >= kConfirmMs) {
      ESP_LOGW(TAG, LBA_T_FJ_LOG_CMD_FAIL, mac_.c_str(), kFjParams[i], static_cast<unsigned>(w.value));
      drop_wish_locked(i, false);
      republish_ = true;
    }
  }
  // Höchstens ein Schreiben je Abstand: erst Befehle, dann deren Nachfrage, dann die Abonnements
  if (!wrote_ || static_cast<uint32_t>(t - last_write_ms_) >= kSubscribeGapMs) {
    bool busy = false;
    for (uint8_t param : kSendOrder) {
      Wish &w = wish_[index_of(param)];
      if (!w.active || w.sent)
        continue;
      if (!w.tried) {
        w.tried = true;
        w.tried_ms = t;
      }
      const auto f = fj_value_frame(kFjSet, param, w.value);
      if (conn_->write(write_handle_, f.data(), f.size(), true)) {
        w.sent = w.refetch = true;
        w.sent_ms = t;
        last_write_ms_ = t;
        wrote_ = true;
      }
      busy = true;
      break;
    }
    for (size_t i = 0; i < kFjParams.size() && !busy; i++) {
      Wish &w = wish_[i];
      if (!w.active || !w.refetch || static_cast<uint32_t>(t - w.sent_ms) < kRefetchMs)
        continue;
      const auto f = fj_subscribe_frame(kFjParams[i]);
      if (conn_->write(write_handle_, f.data(), f.size(), true)) {
        w.refetch = false;
        last_write_ms_ = t;
        wrote_ = true;
      }
      busy = true;
    }
    if (!busy && due(t, next_subscribe_)) {
      const auto f = fj_subscribe_frame(kFjParams[index_]);
      if (conn_->write(write_handle_, f.data(), f.size(), true)) {  // sonst derselbe Parameter erneut
        index_++;
        last_write_ms_ = t;
        wrote_ = true;
      }
      next_subscribe_ = t + kSubscribeGapMs;
      if (index_ >= kFjParams.size()) {
        index_ = 0;
        next_subscribe_ = t + kRefreshMs;
      }
    }
  }
  if (dirty_ && static_cast<uint32_t>(t - change_ms_) >= kLogSettleMs) {
    dirty_ = false;
    ESP_LOGD(TAG, LBA_T_FJ_LOG_STATE, mac_.c_str(), state_locked().c_str());
    if (!first_logged_) {
      first_logged_ = true;
      LBA_HEAP_MARK(TAG, LBA_T_HEAP_FJ_DATA);
    }
  }
}

bool FreshJet::ready() const {
  std::lock_guard<std::mutex> l(mu_);
  return ready_;
}

bool FreshJet::value(uint8_t param, uint32_t *v) const {
  std::lock_guard<std::mutex> l(mu_);
  const int i = index_of(param);
  if (i < 0 || (have_ & (1u << i)) == 0)
    return false;
  *v = values_[i];
  return true;
}

std::string FreshJet::state_locked() const {
  static const char *const names[] = {"power", "fan", "mode", "set", "light_in", "fan_pct", "room", "light_out", "sleep", "limit"};
  static_assert(sizeof(names) / sizeof(names[0]) == kFjParams.size());
  std::string s;
  for (size_t i = 0; i < kFjParams.size(); i++) {
    if ((have_ & (1u << i)) == 0)
      continue;
    char b[32];
    if (kFjParams[i] == FJ_TARGET || kFjParams[i] == FJ_ROOM)
      snprintf(b, sizeof(b), "%s=%.1f", names[i], static_cast<int32_t>(values_[i]) / 1000.0);
    else
      snprintf(b, sizeof(b), "%s=%u", names[i], static_cast<unsigned>(values_[i]));
    s += (s.empty() ? "" : " ") + std::string(b);
  }
  return s;
}

std::string FreshJet::state_line() const {
  std::lock_guard<std::mutex> l(mu_);
  return state_locked();
}

void FreshJet::set_discovery(const AdapterDiscoveryConfig &cfg) {
  std::lock_guard<std::mutex> l(mu_);
  disc_enabled_ = cfg.enabled;
  const std::string root = cfg.base_topic + "/bt/freshjet", node = cfg.node_id + "_freshjet";
  disc_topic_ = cfg.discovery_prefix + "/select/" + node + "/current_limit/config";
  Json j;
  j.s("name", "Current limit").s("unique_id", node + "_current_limit");
  j.s("state_topic", root + "/current_limit").s("command_topic", root + "/current_limit/set");
  std::vector<std::string> options;
  for (const Named &n : kLimits)
    options.push_back(n.text);
  j.arr("options", options);
  Json a1, a2;
  a1.s("topic", cfg.base_topic + "/status").s("payload_available", "online").s("payload_not_available", "offline");
  a2.s("topic", root + "/connected").s("payload_available", "ON").s("payload_not_available", "OFF");
  j.raw("availability", "[" + a1.str() + "," + a2.str() + "]").s("availability_mode", "all");
  Json dev;
  dev.arr("identifiers", {node});
  j.obj("device", dev);
  disc_payload_ = j.str();
}

bool FreshJet::rs485_online() const {
  std::lock_guard<std::mutex> l(mu_);
  return online_locked();
}

uint8_t FreshJet::rs485_write_state() const {
  std::lock_guard<std::mutex> l(mu_);
  return write_state_;
}

namespace {
struct FnMap {
  uint8_t fn, param;
};
const FnMap kFnMap[] = {{FreshJet::FN_POWER, FJ_POWER},     {FreshJet::FN_MODE, FJ_MODE},         {FreshJet::FN_TARGET, FJ_TARGET},
                        {FreshJet::FN_FAN, FJ_FAN},         {FreshJet::FN_SLEEP, FJ_SLEEP},       {FreshJet::FN_LIGHT_IN, FJ_LIGHT_IN},
                        {FreshJet::FN_LIGHT_OUT, FJ_LIGHT_OUT}, {FreshJet::FN_LIMIT, FJ_LIMIT},   {FreshJet::FN_ROOM, FJ_ROOM},
                        {FreshJet::FN_FAN_PCT, FJ_FAN_PCT}};
int param_of_fn(uint8_t fn) {
  for (const FnMap &m : kFnMap)
    if (m.fn == fn)
      return m.param;
  return -1;
}
}  // namespace

// Sollwert in ganzen °C, Raumtemperatur in 0,1 °C (mit Vorzeichen), alles andere wie im Protokoll
uint8_t FreshJet::rs485_read(uint8_t fn, uint16_t *value) {
  const int param = param_of_fn(fn);
  if (param < 0)
    return rs485_dev::UNKNOWN_FUNCTION;
  std::lock_guard<std::mutex> l(mu_);
  if (!online_locked())
    return rs485_dev::OFFLINE;
  uint32_t v;
  if (!shown_locked(static_cast<uint8_t>(param), &v))
    return param == FJ_LIMIT ? rs485_dev::UNKNOWN_FUNCTION : rs485_dev::OFFLINE;
  int32_t out = static_cast<int32_t>(v);
  if (param == FJ_TARGET)
    out /= 1000;
  else if (param == FJ_ROOM)
    out /= 100;
  *value = static_cast<uint16_t>(static_cast<int16_t>(out));
  return rs485_dev::OK;
}

uint8_t FreshJet::rs485_write(uint8_t fn, uint8_t value) {
  const int param = param_of_fn(fn);
  if (param < 0)
    return rs485_dev::UNKNOWN_FUNCTION;
  return request(static_cast<uint8_t>(param), param == FJ_TARGET ? value * 1000u : value);
}

std::vector<std::string> FreshJet::command_suffixes() const {
  return {"power/set",        "mode/set",          "target_temperature/set", "fan_mode/set",
          "preset/set",       "light_indoor/set",  "light_outdoor/set",      "current_limit/set"};
}

bool FreshJet::command_locked(const std::string &suffix, const std::string &p) {
  auto ok = [this](uint8_t param, uint32_t v) { return request_locked(param, v) == rs485_dev::OK; };
  const bool onoff = p == "ON" || p == "OFF";
  if (suffix == "power/set")
    return onoff && ok(FJ_POWER, p == "ON");
  if (suffix == "light_indoor/set")
    return onoff && ok(FJ_LIGHT_IN, p == "ON");
  if (suffix == "light_outdoor/set")
    return onoff && ok(FJ_LIGHT_OUT, p == "ON");
  if (suffix == "preset/set")
    return (p == "sleep" || p == "none") && ok(FJ_SLEEP, p == "sleep");
  uint32_t v;
  if (suffix == "fan_mode/set")
    return value_of(kFans, p, &v) && ok(FJ_FAN, v);
  if (suffix == "current_limit/set")
    return value_of(kLimits, p, &v) && ok(FJ_LIMIT, v);
  if (suffix == "mode/set") {
    if (p == "off")
      return ok(FJ_POWER, 0);
    for (uint32_t m = 0; m < sizeof(kModes) / sizeof(kModes[0]); m++)
      if (p == kModes[m]) {
        uint32_t power = 0;
        if (!(shown_locked(FJ_POWER, &power) && power == 1) && !ok(FJ_POWER, 1))
          return false;
        return ok(FJ_MODE, m);
      }
    return false;
  }
  if (suffix == "target_temperature/set") {
    char *end = nullptr;
    const double t = std::strtod(p.c_str(), &end);
    if (end == p.c_str() || *end != '\0' || !(t >= kMinC && t <= kMaxC))
      return false;
    return ok(FJ_TARGET, static_cast<uint32_t>(std::lround(t)) * 1000u);
  }
  return false;
}

void FreshJet::on_command(const std::string &suffix, const std::string &payload) {
  std::lock_guard<std::mutex> l(mu_);
  if (!command_locked(suffix, payload))
    republish_ = true;  // abgewiesen: den Stand erneut melden, damit die Oberfläche zurückspringt
}

void FreshJet::collect(bool full, std::vector<MqttOut> *out) {
  std::lock_guard<std::mutex> l(mu_);
  if (full) {
    published_.clear();
    limit_announced_ = false;
  }
  if (republish_)
    published_.clear();
  republish_ = false;
  auto put = [&](const char *suffix, const std::string &value) {
    auto it = published_.find(suffix);
    if (it != published_.end() && it->second == value)
      return;
    published_[suffix] = value;
    out->push_back({suffix, value, true});
  };
  const bool online = online_locked();
  put("connected", online ? "ON" : "OFF");
  put("bus_fault", live_.fault(now()) ? "ON" : "OFF");
  if (!online)
    return;
  uint32_t v = 0, power = 0;
  auto onoff = [](uint32_t b) { return std::string(b != 0 ? "ON" : "OFF"); };
  auto degrees = [](uint32_t milli) {
    char b[16];
    snprintf(b, sizeof(b), "%.1f", static_cast<int32_t>(milli) / 1000.0);
    return std::string(b);
  };
  if (shown_locked(FJ_POWER, &power))
    put("power", onoff(power));
  if (shown_locked(FJ_MODE, &v) && v < sizeof(kModes) / sizeof(kModes[0]))
    put("mode", power != 0 ? kModes[v] : "off");
  if (shown_locked(FJ_FAN, &v) && text_of(kFans, v) != nullptr)
    put("fan_mode", text_of(kFans, v));
  if (shown_locked(FJ_SLEEP, &v))
    put("preset", v != 0 ? "sleep" : "none");
  if (shown_locked(FJ_TARGET, &v))
    put("target_temperature", degrees(v));
  if (shown_locked(FJ_ROOM, &v))
    put("temperature", degrees(v));
  if (shown_locked(FJ_FAN_PCT, &v))
    put("fan_percent", std::to_string(v));
  if (shown_locked(FJ_LIGHT_IN, &v))
    put("light_indoor", onoff(v));
  if (shown_locked(FJ_LIGHT_OUT, &v))
    put("light_outdoor", onoff(v));
  if (shown_locked(FJ_LIMIT, &v)) {
    if (disc_enabled_ && !limit_announced_) {
      out->push_back({disc_topic_, disc_payload_, true, true, 1});
      limit_announced_ = true;
    }
    if (text_of(kLimits, v) != nullptr)
      put("current_limit", text_of(kLimits, v));
  }
}

namespace {

constexpr uint8_t kEntities = 8;  // Plätze je MAC in freshjet_discovery (der letzte ist "Current limit")

void discovery_one(const AdapterDiscoveryConfig &cfg, bool active, size_t n, std::vector<DiscoveryMessage> *out) {
  static const char *const comp[kEntities] = {"climate", "light", "light", "sensor", "sensor", "binary_sensor", "binary_sensor", "select"};
  static const char *const obj[kEntities] = {"aircon", "light_indoor", "light_outdoor", "temperature", "fan_percent", "connected", "bus_fault", "current_limit"};
  static const char *const names[kEntities] = {"Air conditioner", "Light indoor", "Light outdoor", "Temperature", "Fan speed", "Connected", "Bus fault", "Current limit"};
  const std::string root = cfg.base_topic + "/bt/freshjet", node = cfg.node_id + "_freshjet";
  DiscoveryMessage m;
  m.topic = cfg.discovery_prefix + "/" + comp[n] + "/" + node + "/" + obj[n] + "/config";
  if (!active) {  // leer = entfernen; die Strombegrenzung nur, wenn sie je angelegt war
    m.only_known = n == kEntities - 1;
    out->push_back(std::move(m));
    return;
  }
  if (n == kEntities - 1)
    return;  // meldet das Gerät selbst an, sobald die Anlage den Wert liefert (collect)
  Json j;
  j.s("name", names[n]).s("unique_id", node + "_" + obj[n]);
  switch (n) {
    case 0:
      j.arr("modes", {"off", "cool", "heat", "fan_only", "auto", "dry"}).s("mode_state_topic", root + "/mode").s("mode_command_topic", root + "/mode/set");
      j.arr("fan_modes", {"low", "medium", "high", "turbo", "auto"}).s("fan_mode_state_topic", root + "/fan_mode").s("fan_mode_command_topic", root + "/fan_mode/set");
      j.arr("preset_modes", {"sleep"}).s("preset_mode_state_topic", root + "/preset").s("preset_mode_command_topic", root + "/preset/set");
      j.s("temperature_state_topic", root + "/target_temperature").s("temperature_command_topic", root + "/target_temperature/set");
      j.s("current_temperature_topic", root + "/temperature").n("min_temp", FreshJet::kMinC).n("max_temp", FreshJet::kMaxC).n("temp_step", 1).s("temperature_unit", "C");
      break;
    case 1:
    case 2:
      j.s("state_topic", root + "/" + obj[n]).s("command_topic", root + "/" + obj[n] + "/set").s("payload_on", "ON").s("payload_off", "OFF");
      break;
    case 3:
      j.s("state_topic", root + "/temperature").s("device_class", "temperature").s("unit_of_measurement", "°C").s("state_class", "measurement");
      break;
    case 4:
      j.s("state_topic", root + "/fan_percent").s("unit_of_measurement", "%").s("state_class", "measurement");
      break;
    default:
      j.s("state_topic", root + "/" + obj[n]).s("payload_on", "ON").s("payload_off", "OFF").s("device_class", n == 5 ? "connectivity" : "problem").s("entity_category", "diagnostic");
  }
  Json a1;
  a1.s("topic", cfg.base_topic + "/status").s("payload_available", "online").s("payload_not_available", "offline");
  std::string av = "[" + a1.str();
  if (n < 5) {  // Connected und Bus fault bleiben auch ohne Verbindung verfügbar
    Json a2;
    a2.s("topic", root + "/connected").s("payload_available", "ON").s("payload_not_available", "OFF");
    av += "," + a2.str();
  }
  j.raw("availability", av + "]");
  if (n < 5)
    j.s("availability_mode", "all");
  Json dev;
  dev.arr("identifiers", {node});
  dev.s("name", "Dometic FreshJet").s("manufacturer", "Dometic").s("model", "FreshJet FJX / FJZ").s("sw_version", FreshJet::kVersion).s("via_device", cfg.node_id);
  j.obj("device", dev);
  m.payload = j.str();
  out->push_back(std::move(m));
}

BtDevice *create() { return new FreshJet(); }
MqttDevice *mqtt_of(BtDevice *d) { return static_cast<FreshJet *>(d); }
Rs485Device *rs485_of(BtDevice *d) { return static_cast<FreshJet *>(d); }
void apply_discovery(BtDevice *d, const AdapterDiscoveryConfig &cfg) { static_cast<FreshJet *>(d)->set_discovery(cfg); }
}  // namespace

void freshjet_discovery(const AdapterDiscoveryConfig &cfg, const std::vector<BtAddr> &macs, std::vector<DiscoveryMessage> *out) {
  for (size_t n = 0; n < kEntities; n++)
    if (cfg.in_part(n))
      discovery_one(cfg, !macs.empty(), n, out);
}

const BtDeviceDesc &freshjet_descriptor() {
  static const BtDeviceDesc d = [] {
    BtDeviceDesc x{};
    x.id = "freshjet";
    x.name = "Dometic FreshJet";
    x.version = FreshJet::kVersion;
    x.kind = BtKind::CONNECT;
    x.max_macs = 1;
    x.rs485_id = 3;
    x.writable = true;
    x.create = create;
    x.discovery = freshjet_discovery;
    x.discovery_per_mac = kEntities;
    x.mqtt_of = mqtt_of;
    x.rs485_of = rs485_of;
    x.set_discovery = apply_discovery;
    return x;
  }();
  return d;
}

}  // namespace lin_bus_adapter
