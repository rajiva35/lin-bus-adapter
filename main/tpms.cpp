// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "tpms.h"

#include <cstdio>

#include "json.h"
#include "lba_text.h"

namespace lin_bus_adapter {

namespace {
void put16(std::vector<uint8_t> *o, uint16_t v) {
  o->push_back(static_cast<uint8_t>(v >> 8));
  o->push_back(static_cast<uint8_t>(v));
}
std::string fmt(const char *f, double v) {
  char b[32];
  snprintf(b, sizeof(b), f, v);
  return b;
}
}  // namespace

void TpmsDevice::configure(const std::vector<BtAddr> &macs, std::function<uint32_t()> now_ms) {
  std::lock_guard<std::mutex> l(mu_);
  now_ = std::move(now_ms);
  slots_.clear();
  const size_t n = macs.size() < kMaxSensors ? macs.size() : kMaxSensors;
  for (size_t i = 0; i < n; i++) {
    Slot s;
    s.mac = macs[i];
    slots_.push_back(s);
    live_[i].start(now(), kStaleMs);
  }
  nslots_.store(n);
}

void TpmsDevice::on_advert(const BtAdvert &a) {
  TpmsRecord rec;
  if (!tpms_decode_adv(a.data, &rec))
    return;  // anderes Paket desselben Sensors oder unbekanntes Format: kein Lebenszeichen
  std::lock_guard<std::mutex> l(mu_);
  for (size_t i = 0; i < slots_.size(); i++) {
    Slot &s = slots_[i];
    if (!(s.mac == a.addr))
      continue;
    s.rec = rec;
    s.valid = true;
    s.rssi = a.rssi;
    s.seen_ms = now();
    s.rev++;
    live_[i].seen(s.seen_ms);
  }
}

bool TpmsDevice::bus_fault() const {
  const size_t n = nslots_.load();
  const uint32_t t = now();
  for (size_t i = 0; i < n; i++)
    if (live_[i].fault(t))
      return true;
  return false;
}

bool TpmsDevice::rs485_online() const {
  std::lock_guard<std::mutex> l(mu_);
  const uint32_t t = now();
  for (size_t i = 0; i < slots_.size(); i++)
    if (slots_[i].valid && !live_[i].fault(t))
      return true;
  return false;
}

uint8_t TpmsDevice::rs485_read(uint8_t, uint16_t *) { return rs485_dev::UNKNOWN_FUNCTION; }  // Werte über rs485_read_bytes (Ca)
uint8_t TpmsDevice::rs485_write(uint8_t fn, uint8_t) { return fn >= kFnBase ? rs485_dev::BAD_PARAM : rs485_dev::UNKNOWN_FUNCTION; }

uint8_t TpmsDevice::rs485_read_bytes(uint8_t fn, std::vector<uint8_t> *out) {
  if (fn < kFnBase)
    return rs485_dev::UNKNOWN_FUNCTION;
  const size_t slot = static_cast<size_t>(fn - kFnBase) / kFnPerSlot;
  const uint8_t field = static_cast<uint8_t>((fn - kFnBase) % kFnPerSlot);
  if (slot >= nslots_.load() || field >= kFieldCount)
    return rs485_dev::UNKNOWN_FUNCTION;
  std::lock_guard<std::mutex> l(mu_);
  if (slot >= slots_.size())
    return rs485_dev::UNKNOWN_FUNCTION;
  const Slot &s = slots_[slot];
  if (!s.valid)
    return rs485_dev::OFFLINE;
  const TpmsRecord &r = s.rec;
  const uint32_t age_s = static_cast<uint32_t>(now() - s.seen_ms) / 1000u;
  const uint16_t age = age_s > 65534u ? 65534u : static_cast<uint16_t>(age_s);
  const uint16_t temp = r.has_temp ? static_cast<uint16_t>(static_cast<int16_t>(r.temp_c100)) : 0x8000;
  const uint16_t batt = r.has_batt ? r.batt_mv : 0xFFFF;
  std::vector<uint8_t> o;
  switch (field) {
    case F_ALL:
      put16(&o, r.press_kpa);
      put16(&o, temp);
      put16(&o, batt);
      o.push_back(static_cast<uint8_t>(s.rssi));
      put16(&o, age);
      o.push_back(static_cast<uint8_t>(r.format));
      break;
    case F_PRESS: put16(&o, r.press_kpa); break;
    case F_TEMP: put16(&o, temp); break;
    case F_BATT: put16(&o, batt); break;
    case F_RSSI: o.push_back(static_cast<uint8_t>(s.rssi)); break;
    case F_AGE: put16(&o, age); break;
    case F_FORMAT: o.push_back(static_cast<uint8_t>(r.format)); break;
    default: return rs485_dev::UNKNOWN_FUNCTION;
  }
  *out = std::move(o);
  return rs485_dev::OK;
}

void TpmsDevice::collect(bool full, std::vector<MqttOut> *out) {
  std::lock_guard<std::mutex> l(mu_);
  if (full)  // alle Plätze vormerken; je Aufruf wird nur einer ausgegeben
    for (Slot &x : slots_) {
      x.force = true;
      x.last_fault = -1;
    }
  const uint32_t t_now = now();
  for (size_t i = 0; i < slots_.size(); i++) {
    Slot &s = slots_[i];
    const std::string p = std::to_string(i + 1) + "/";
    const int f = live_[i].fault(t_now) ? 1 : 0;
    if (f != s.last_fault) {
      out->push_back({p + "bus_fault", f ? "ON" : "OFF", true});
      s.last_fault = f;
    }
  }
  for (size_t k = 0; k < slots_.size(); k++) {
    const size_t i = (next_ + k) % slots_.size();
    Slot &s = slots_[i];
    const std::string p = std::to_string(i + 1) + "/";
    if (!s.valid)
      continue;
    const bool fresh = s.rev != s.pub_rev;
    if (!s.force && (!fresh || (s.pub_any && static_cast<uint32_t>(t_now - s.pub_ms) < publish_ms_)))
      continue;
    const TpmsRecord &r = s.rec;
    out->push_back({p + "pressure", fmt("%.2f", r.press_kpa / 100.0), true});
    if (r.has_temp)
      out->push_back({p + "temperature", fmt("%.1f", r.temp_c100 / 100.0), true});
    if (r.has_batt)
      out->push_back({p + "battery_voltage", fmt("%.2f", r.batt_mv / 1000.0), true});
    out->push_back({p + "rssi", std::to_string(s.rssi), true});
    out->push_back({p + "format", tpms_format_name(r.format), true});
    s.pub_rev = s.rev;
    s.pub_ms = t_now;
    s.pub_any = true;
    s.force = false;
    next_ = i + 1;
    return;
  }
}

namespace {

BtDevice *tpms_create() { return new TpmsDevice(); }
MqttDevice *tpms_mqtt(BtDevice *d) { return static_cast<TpmsDevice *>(d); }
Rs485Device *tpms_rs485(BtDevice *d) { return static_cast<TpmsDevice *>(d); }
void tpms_apply_interval(BtDevice *d, long s) { static_cast<TpmsDevice *>(d)->set_publish_interval_s(s); }
const BtSetting kTpmsSettings[] = {{"interval", static_cast<long>(TpmsDevice::kPublishMs / 1000), 1, 3600, LBA_T_CFG_H_TPMS_INTERVAL, tpms_apply_interval}};

struct Entity {
  const char *component, *object, *name, *topic, *device_class, *unit;
  bool diagnostic;
};
const Entity kEntities[] = {
    {"sensor", "pressure", "Pressure", "pressure", "pressure", "bar", false},
    {"sensor", "temperature", "Temperature", "temperature", "temperature", "°C", false},
    {"sensor", "battery", "Battery", "battery_voltage", "voltage", "V", true},
    {"sensor", "rssi", "Signal strength", "rssi", "signal_strength", "dBm", true},
    {"binary_sensor", "bus_fault", "Bus fault", "bus_fault", "problem", nullptr, true},
};

}  // namespace

const BtDeviceDesc &tpms_descriptor() {
  static const BtDeviceDesc d = [] {
    BtDeviceDesc x{};
    x.id = TpmsDevice::kId;
    x.name = TpmsDevice::kName;
    x.version = TpmsDevice::kVersion;
    x.kind = BtKind::ADVERTISE;
    x.max_macs = static_cast<uint8_t>(TpmsDevice::kMaxSensors);
    x.rs485_id = 2;      // Ca, Adresse 2
    x.writable = false;  // nur Daten
    x.create = tpms_create;
    x.discovery = tpms_discovery;
    x.discovery_per_mac = sizeof(kEntities) / sizeof(kEntities[0]);
    x.mqtt_of = tpms_mqtt;
    x.rs485_of = tpms_rs485;
    x.settings = kTpmsSettings;
    x.n_settings = sizeof(kTpmsSettings) / sizeof(kTpmsSettings[0]);
    return x;
  }();
  return d;
}

void tpms_discovery(const AdapterDiscoveryConfig &cfg, const std::vector<BtAddr> &macs, std::vector<DiscoveryMessage> *out) {
  size_t index = 0;
  for (size_t slot = 1; slot <= TpmsDevice::kMaxSensors; slot++) {
    const std::string node = cfg.node_id + "_tpms_" + std::to_string(slot);
    const std::string root = cfg.base_topic + "/bt/" + TpmsDevice::kId + "/" + std::to_string(slot);
    const bool used = slot <= macs.size();
    for (const Entity &e : kEntities) {
      if (!cfg.in_part(index++))
        continue;
      DiscoveryMessage m;
      m.topic = cfg.discovery_prefix + "/" + e.component + "/" + node + "/" + e.object + "/config";
      if (used) {  // sonst leer = in Home Assistant entfernen
        const BtAddr &mac = macs[slot - 1];
        char suffix[8];
        snprintf(suffix, sizeof(suffix), "%02X%02X", mac.b[4], mac.b[5]);
        const bool binary = e.unit == nullptr;
        Json j;
        j.s("name", e.name).s("unique_id", node + "_" + e.object);
        Json av;
        av.s("topic", cfg.base_topic + "/status").s("payload_available", "online").s("payload_not_available", "offline");
        j.raw("availability", "[" + av.str() + "]");
        j.s("state_topic", root + "/" + e.topic).s("device_class", e.device_class);
        if (binary) {
          j.s("payload_on", "ON").s("payload_off", "OFF");
        } else {
          j.s("unit_of_measurement", e.unit).s("state_class", "measurement");
          j.n("expire_after", static_cast<long>(TpmsDevice::kStaleMs / 1000));
        }
        if (e.diagnostic)
          j.s("entity_category", "diagnostic");
        Json dev;
        dev.arr("identifiers", {node});
        dev.raw("connections", "[[\"bluetooth\",\"" + bt_addr_str(mac) + "\"]]");
        dev.s("name", std::string("TPMS ") + suffix).s("model", "BLE TPMS").s("sw_version", TpmsDevice::kVersion).s("via_device", cfg.node_id);
        j.obj("device", dev);
        m.payload = j.str();
      }
      out->push_back(std::move(m));
    }
  }
}

}  // namespace lin_bus_adapter
