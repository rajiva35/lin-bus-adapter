// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "bt_cooler.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "json.h"
#include "lba_text.h"

namespace lin_bus_adapter {

namespace {
bool due(uint32_t now, uint32_t at) { return static_cast<int32_t>(now - at) >= 0; }
}  // namespace

void TrumaCooler::set_poll_interval_s(long s) {
  poll_ms_ = static_cast<uint32_t>(s < 2 ? 2 : s > 300 ? 300 : s) * 1000u;
  std::lock_guard<std::mutex> l(mu_);
  if (conn_ == nullptr)
    live_.start(now(), stale_ms());
}

void TrumaCooler::configure(const std::vector<BtAddr> &, std::function<uint32_t()> now_ms) {
  std::lock_guard<std::mutex> l(mu_);
  now_ = std::move(now_ms);
  live_.start(now(), stale_ms());
}

void TrumaCooler::on_connected(BtConn *c) {
  std::lock_guard<std::mutex> l(mu_);
  conn_ = c;
  subscribed_ = false;
  have_status_ = false;
  wrote_ = false;
  reset_due_ = false;
  next_subscribe_ms_ = now();
}

void TrumaCooler::on_disconnected(const BtAddr &) {
  std::lock_guard<std::mutex> l(mu_);
  conn_ = nullptr;
  have_status_ = false;
  reset_due_ = false;
  if (power_.active || turbo_.active || set_[0].active || set_[1].active)
    write_state_ = RS485_WS_FAILED;
  power_ = turbo_ = set_[0] = set_[1] = Wish();
  failed_ = false;
}

bool TrumaCooler::write_locked(const CoolerFrame &f, uint32_t t) {
  last_write_ms_ = t;
  wrote_ = true;
  return conn_->write(kCoolerWriteHandle, f.data(), f.size(), false);
}

bool TrumaCooler::waiting_locked() const {
  return (power_.active && power_.tried) || (turbo_.active && turbo_.tried) || (set_[0].active && set_[0].tried) || (set_[1].active && set_[1].tried);
}

void TrumaCooler::settle_locked() {
  if (waiting_locked() || power_.active || turbo_.active || (st_.on && (set_[0].active || set_[1].active)))
    return;
  if (write_state_ == RS485_WS_RUNNING)
    write_state_ = failed_ ? RS485_WS_FAILED : RS485_WS_OK;
  failed_ = false;
}

void TrumaCooler::set_wish_locked(Wish *w, int value) {
  *w = Wish();
  w->active = true;
  w->value = value;
  write_state_ = RS485_WS_RUNNING;
}

uint8_t TrumaCooler::request_power(bool on) {
  std::lock_guard<std::mutex> l(mu_);
  republish_ = true;
  if (!online_locked())
    return rs485_dev::OFFLINE;
  if (!on) {  // AUS verwirft vorgemerkte Sollwerte und den Turbo-Wunsch
    set_[0] = set_[1] = turbo_ = Wish();
    reset_due_ = false;
  }
  if (on == st_.on && !(power_.active && power_.sent)) {  // schon so: nichts senden (EIN an eine laufende C44 setzt den Turbo zurück)
    power_ = Wish();
    write_state_ = RS485_WS_OK;
    return rs485_dev::OK;
  }
  set_wish_locked(&power_, on ? 1 : 0);
  return rs485_dev::OK;
}

uint8_t TrumaCooler::request_setpoint(size_t zone, int celsius) {
  if (zone >= zones())
    return rs485_dev::UNKNOWN_FUNCTION;
  std::lock_guard<std::mutex> l(mu_);
  republish_ = true;
  if (celsius < kCoolerMinC || celsius > kCoolerMaxC)
    return rs485_dev::BAD_PARAM;
  if (!online_locked())
    return rs485_dev::OFFLINE;
  set_wish_locked(&set_[zone], celsius);
  if (!st_.on && !(power_.active && power_.value == 1))
    write_state_ = RS485_WS_OK;  // vorgemerkt
  return rs485_dev::OK;
}

uint8_t TrumaCooler::request_turbo(bool on) {
  if (model_ != CoolerModel::C44)
    return rs485_dev::UNKNOWN_FUNCTION;
  std::lock_guard<std::mutex> l(mu_);
  republish_ = true;
  if (!online_locked())
    return rs485_dev::OFFLINE;
  const bool will_be_on = power_.active ? power_.value == 1 : st_.on;
  if (!will_be_on)
    return rs485_dev::BAD_PARAM;
  set_wish_locked(&turbo_, on ? 1 : 0);
  return rs485_dev::OK;
}

bool TrumaCooler::send_wish_locked(Wish *w, const CoolerFrame &f, uint32_t t) {
  if (!w->tried) {
    w->tried = true;
    w->tried_ms = t;
    write_state_ = RS485_WS_RUNNING;
  }
  if (!write_locked(f, t))
    return false;  // nach dem Mindestabstand erneut, bis die Frist abläuft
  w->sent = true;
  next_poll_ms_ = t + kFirstPollMs;
  return true;
}

void TrumaCooler::tick(uint32_t t) {
  std::lock_guard<std::mutex> l(mu_);
  if (conn_ == nullptr)
    return;
  if (!subscribed_) {
    if (due(t, next_subscribe_ms_)) {
      subscribed_ = conn_->subscribe(kCoolerCccdHandle);
      next_subscribe_ms_ = t + kSubscribeRetryMs;
      if (subscribed_)
        next_poll_ms_ = t + kFirstPollMs;
    }
    return;
  }
  for (Wish *w : {&power_, &turbo_, &set_[0], &set_[1]}) {  // Frist
    if (w->active && w->tried && static_cast<uint32_t>(t - w->tried_ms) >= kConfirmMs) {
      if (w == &power_ && w->value == 1)
        turbo_ = Wish();
      *w = Wish();
      failed_ = true;
      republish_ = true;
      settle_locked();
    }
  }
  if (wrote_ && static_cast<uint32_t>(t - last_write_ms_) < kWriteGapMs)
    return;
  if (reset_due_ && due(t, reset_at_ms_)) {
    reset_due_ = !write_locked(cooler_turbo_frame(false), t);
    return;
  }
  if (power_.active && !power_.sent) {
    if (send_wish_locked(&power_, cooler_power_frame(power_.value == 1), t) && power_.value == 1 && model_ == CoolerModel::C44) {
      reset_due_ = true;
      reset_at_ms_ = t + kTurboResetMs;
    }
    return;
  }
  if (have_status_ && st_.on && !power_.active) {
    for (size_t z = 0; z < zones(); z++) {
      if (set_[z].active && !set_[z].sent) {
        send_wish_locked(&set_[z], cooler_setpoint_frame(z, set_[z].value), t);
        return;
      }
    }
    if (turbo_.active && !turbo_.sent && !reset_due_) {
      send_wish_locked(&turbo_, cooler_turbo_frame(turbo_.value == 1), t);
      return;
    }
  }
  if (due(t, next_poll_ms_)) {
    write_locked(cooler_poll_frame(), t);
    next_poll_ms_ = t + (waiting_locked() && kFollowUpMs < poll_ms_ ? kFollowUpMs : poll_ms_.load());
  }
}

void TrumaCooler::on_notify(const BtAddr &, uint16_t handle, const uint8_t *data, size_t len) {
  if (handle != kCoolerNotifyHandle)
    return;
  CoolerStatus s;
  if (!cooler_decode(model_, data, len, &s))
    return;
  std::lock_guard<std::mutex> l(mu_);
  st_ = s;
  have_status_ = true;
  raw_.assign(data, data + kCoolerFrameLen);
  live_.seen(now());
  auto confirm = [this](Wish *w, int actual) {
    if (w->active && w->sent && w->value == actual) {
      *w = Wish();
      settle_locked();
    }
  };
  confirm(&power_, s.on ? 1 : 0);
  confirm(&turbo_, s.turbo ? 1 : 0);
  confirm(&set_[0], s.setpoint[0]);
  confirm(&set_[1], s.setpoint[1]);
}

bool TrumaCooler::rs485_online() const {
  std::lock_guard<std::mutex> l(mu_);
  return online_locked();
}

uint8_t TrumaCooler::rs485_write_state() const {
  std::lock_guard<std::mutex> l(mu_);
  return write_state_;
}

uint8_t TrumaCooler::rs485_read(uint8_t fn, uint16_t *value) {
  const bool zone2 = fn == FN_SET2 || fn == FN_TEMP2;
  const bool known = fn == FN_POWER || fn == FN_SET1 || fn == FN_TEMP1 || fn == FN_COMPRESSOR || (zone2 && zones() == 2) || (fn == FN_TURBO && model_ == CoolerModel::C44);
  if (!known)
    return rs485_dev::UNKNOWN_FUNCTION;
  std::lock_guard<std::mutex> l(mu_);
  if (!online_locked())
    return rs485_dev::OFFLINE;
  const size_t z = zone2 ? 1 : 0;
  int v = 0;
  if (fn == FN_POWER)
    v = st_.on;
  else if (fn == FN_SET1 || fn == FN_SET2)
    v = set_[z].active ? set_[z].value : st_.setpoint[z];
  else if (fn == FN_TEMP1 || fn == FN_TEMP2)
    v = st_.temp[z] * 10;
  else if (fn == FN_COMPRESSOR)
    v = st_.compressor;
  else
    v = st_.turbo;
  *value = static_cast<uint16_t>(static_cast<int16_t>(v));
  return rs485_dev::OK;
}

uint8_t TrumaCooler::rs485_read_bytes(uint8_t fn, std::vector<uint8_t> *out) {
  if (fn != FN_RAW)
    return Rs485Device::rs485_read_bytes(fn, out);
  std::lock_guard<std::mutex> l(mu_);
  if (!online_locked())
    return rs485_dev::OFFLINE;
  *out = raw_;
  return rs485_dev::OK;
}

uint8_t TrumaCooler::rs485_write(uint8_t fn, uint8_t value) {
  if (fn == FN_POWER)
    return value > 1 ? rs485_dev::BAD_PARAM : request_power(value == 1);
  if (fn == FN_SET1 || fn == FN_SET2)
    return request_setpoint(fn == FN_SET2 ? 1 : 0, static_cast<int8_t>(value));
  if (fn == FN_TURBO && model_ == CoolerModel::C44)
    return value > 1 ? rs485_dev::BAD_PARAM : request_turbo(value == 1);
  return (fn == FN_TEMP1 || fn == FN_TEMP2 || fn == FN_COMPRESSOR || fn == FN_RAW) ? rs485_dev::BAD_PARAM : rs485_dev::UNKNOWN_FUNCTION;
}

std::vector<std::string> TrumaCooler::command_suffixes() const {
  if (model_ == CoolerModel::C44)
    return {"power/set", "mode/set", "turbo/set", "target_temperature/set"};
  return {"power/set", "zone1/target_temperature/set", "zone2/target_temperature/set"};
}

void TrumaCooler::on_command(const std::string &suffix, const std::string &payload) {
  if (suffix == "power/set" && (payload == "ON" || payload == "OFF")) {
    request_power(payload == "ON");
  } else if (suffix == "mode/set" && (payload == "cool" || payload == "off")) {
    request_power(payload == "cool");
  } else if (suffix == "turbo/set" && (payload == "ON" || payload == "OFF")) {
    request_turbo(payload == "ON");
  } else {
    const size_t zone = suffix == "zone2/target_temperature/set" ? 1 : 0;
    if (suffix != "target_temperature/set" && suffix != "zone1/target_temperature/set" && zone == 0)
      return;
    char *end = nullptr;
    const double v = std::strtod(payload.c_str(), &end);
    if (end == payload.c_str() || *end != '\0' || !(v > -100 && v < 100))
      return;
    request_setpoint(zone, static_cast<int>(std::lround(v)));
  }
}

void TrumaCooler::collect(bool full, std::vector<MqttOut> *out) {
  std::lock_guard<std::mutex> l(mu_);
  if (full || republish_)
    published_.clear();
  republish_ = false;
  auto put = [&](const std::string &suffix, const std::string &value) {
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
    return;  // ohne Verbindung keine Werte (Home Assistant zeigt die Entitäten als nicht verfügbar)
  auto onoff = [](bool b) { return std::string(b ? "ON" : "OFF"); };
  put("power", onoff(st_.on));
  put("compressor", onoff(st_.compressor));
  put("action", !st_.on ? "off" : st_.compressor ? "cooling" : "idle");
  for (size_t z = 0; z < zones(); z++) {
    const std::string p = model_ == CoolerModel::C69 ? "zone" + std::to_string(z + 1) + "/" : "";
    put(p + "temperature", std::to_string(st_.temp[z]));
    put(p + "target_temperature", std::to_string(set_[z].active ? set_[z].value : st_.setpoint[z]));
  }
  if (model_ == CoolerModel::C44) {
    put("mode", st_.on ? "cool" : "off");
    put("turbo", onoff(st_.turbo));
  } else {
    put("mode", "cool");
  }
  std::string hex;
  for (uint8_t b : raw_) {
    char h[3];
    snprintf(h, sizeof(h), "%02X", b);
    hex += h;
  }
  put("raw", hex);
}

namespace {

struct Ctx {
  const AdapterDiscoveryConfig &cfg;
  std::string root, node, name;
  const std::vector<BtAddr> &macs;
  std::vector<DiscoveryMessage> *out;
};

void emit(const Ctx &c, const char *component, const std::string &object, Json &j, const std::string &entity_name, bool need_link) {
  DiscoveryMessage m;
  m.topic = c.cfg.discovery_prefix + "/" + component + "/" + c.node + "/" + object + "/config";
  if (!c.macs.empty()) {  // sonst leer = entfernen
    j.s("name", entity_name).s("unique_id", c.node + "_" + object);
    Json a1;
    a1.s("topic", c.cfg.base_topic + "/status").s("payload_available", "online").s("payload_not_available", "offline");
    std::string av = "[" + a1.str();
    if (need_link) {
      Json a2;
      a2.s("topic", c.root + "/connected").s("payload_available", "ON").s("payload_not_available", "OFF");
      av += "," + a2.str();
    }
    j.raw("availability", av + "]");
    if (need_link)
      j.s("availability_mode", "all");
    Json dev;
    dev.arr("identifiers", {c.node});
    dev.raw("connections", "[[\"bluetooth\",\"" + bt_addr_str(c.macs[0]) + "\"]]");
    dev.s("name", c.name).s("manufacturer", "Truma").s("sw_version", TrumaCooler::kVersion).s("via_device", c.cfg.node_id);
    j.obj("device", dev);
    m.payload = j.str();
  }
  c.out->push_back(std::move(m));
}

void climate(const Ctx &c, const std::string &object, const std::string &name, const std::string &prefix, bool power) {
  Json j;
  j.arr("modes", power ? std::vector<std::string>{"off", "cool"} : std::vector<std::string>{"cool"}).s("mode_state_topic", c.root + "/mode");
  if (power)
    j.s("mode_command_topic", c.root + "/mode/set").s("action_topic", c.root + "/action");
  j.s("temperature_state_topic", c.root + "/" + prefix + "target_temperature")
      .s("temperature_command_topic", c.root + "/" + prefix + "target_temperature/set")
      .s("current_temperature_topic", c.root + "/" + prefix + "temperature")
      .n("min_temp", kCoolerMinC)
      .n("max_temp", kCoolerMaxC)
      .n("temp_step", 1)
      .s("temperature_unit", "C");
  emit(c, "climate", object, j, name, true);
}

void onoff_entity(const Ctx &c, const char *component, const char *object, const char *name, const char *device_class, bool command, bool need_link, bool diagnostic) {
  Json j;
  j.s("state_topic", c.root + "/" + object).s("payload_on", "ON").s("payload_off", "OFF");
  if (command)
    j.s("command_topic", c.root + "/" + object + "/set");
  if (device_class != nullptr)
    j.s("device_class", device_class);
  if (diagnostic)
    j.s("entity_category", "diagnostic");
  emit(c, component, object, j, name, need_link);
}

void discovery(CoolerModel model, const AdapterDiscoveryConfig &cfg, const std::vector<BtAddr> &macs, std::vector<DiscoveryMessage> *out) {
  const bool c44 = model == CoolerModel::C44;
  const std::string id = c44 ? "cooler_c44" : "cooler_c69";
  const Ctx c{cfg, cfg.base_topic + "/bt/" + id, cfg.node_id + "_" + id, c44 ? "Truma Cooler C44" : "Truma Cooler C69", macs, out};
  if (c44) {
    climate(c, "cooler", "Cooler", "", true);
    onoff_entity(c, "switch", "turbo", "Turbo", nullptr, true, true, false);
  } else {
    onoff_entity(c, "switch", "power", "Power", nullptr, true, true, false);
    climate(c, "zone1", "Zone 1", "zone1/", false);
    climate(c, "zone2", "Zone 2", "zone2/", false);
  }
  onoff_entity(c, "binary_sensor", "compressor", "Compressor", "running", false, true, false);
  onoff_entity(c, "binary_sensor", "connected", "Connected", "connectivity", false, false, true);
  onoff_entity(c, "binary_sensor", "bus_fault", "Bus fault", "problem", false, false, true);
}

BtDevice *c44_create() { return new TrumaCooler(CoolerModel::C44); }
BtDevice *c69_create() { return new TrumaCooler(CoolerModel::C69); }
MqttDevice *cooler_mqtt(BtDevice *d) { return static_cast<TrumaCooler *>(d); }
Rs485Device *cooler_rs485(BtDevice *d) { return static_cast<TrumaCooler *>(d); }
void cooler_apply_poll(BtDevice *d, long s) { static_cast<TrumaCooler *>(d)->set_poll_interval_s(s); }
const BtSetting kCoolerSettings[] = {{"poll", TrumaCooler::kDefaultPollS, 2, 300, LBA_T_CFG_H_COOLER_POLL, cooler_apply_poll}};

BtDeviceDesc make(const char *id, const char *name, uint8_t addr, BtDevice *(*create)(),
                  void (*disc)(const AdapterDiscoveryConfig &, const std::vector<BtAddr> &, std::vector<DiscoveryMessage> *)) {
  BtDeviceDesc x{};
  x.id = id;
  x.name = name;
  x.version = TrumaCooler::kVersion;
  x.kind = BtKind::CONNECT;
  x.max_macs = 1;
  x.rs485_id = addr;
  x.writable = true;
  x.create = create;
  x.discovery = disc;
  x.mqtt_of = cooler_mqtt;
  x.rs485_of = cooler_rs485;
  x.settings = kCoolerSettings;
  x.n_settings = 1;
  return x;
}

}  // namespace

void cooler_c44_discovery(const AdapterDiscoveryConfig &cfg, const std::vector<BtAddr> &macs, std::vector<DiscoveryMessage> *out) {
  discovery(CoolerModel::C44, cfg, macs, out);
}
void cooler_c69_discovery(const AdapterDiscoveryConfig &cfg, const std::vector<BtAddr> &macs, std::vector<DiscoveryMessage> *out) {
  discovery(CoolerModel::C69, cfg, macs, out);
}
const BtDeviceDesc &cooler_c44_descriptor() {
  static const BtDeviceDesc d = make("cooler_c44", "Truma Cooler C44", 1, c44_create, cooler_c44_discovery);
  return d;
}
const BtDeviceDesc &cooler_c69_descriptor() {
  static const BtDeviceDesc d = make("cooler_c69", "Truma Cooler C69", 2, c69_create, cooler_c69_discovery);
  return d;
}

}  // namespace lin_bus_adapter
