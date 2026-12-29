// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "govee.h"

#include <cstdio>

#include "json.h"
#include "lba_text.h"

namespace lin_bus_adapter {

namespace {
void put16(std::vector<uint8_t> *o, uint16_t v) {
  o->push_back(static_cast<uint8_t>(v >> 8));
  o->push_back(static_cast<uint8_t>(v));
}
std::string dec(long v100) {  // eine Nachkommastelle, kaufmännisch gerundet
  const long a = ((v100 < 0 ? -v100 : v100) + 5) / 10;
  char b[24];
  snprintf(b, sizeof(b), "%s%ld.%ld", v100 < 0 && a != 0 ? "-" : "", a / 10, a % 10);
  return b;
}
// Gepackt, 24 Bit: Bit 23 = unter null, Rest = Temperatur (0,1 °C) * 1000 + Feuchte (0,1 %)
void packed(const uint8_t *p, long *temp_c100, long *hum_c100) {
  uint32_t v = static_cast<uint32_t>(p[0]) << 16 | static_cast<uint32_t>(p[1]) << 8 | p[2];
  const bool neg = (v & 0x800000) != 0;
  v &= 0x7FFFFF;
  *temp_c100 = static_cast<long>(v / 1000) * 10 * (neg ? -1 : 1);
  *hum_c100 = static_cast<long>(v % 1000) * 10;
}
long le16(const uint8_t *p) { return p[0] | (p[1] << 8); }

// d, n = Nutzdaten hinter der Herstellerkennung
bool decode_one(uint16_t company, const uint8_t *d, size_t n, GoveeRecord *out) {
  long t = 0, h = 0;
  uint8_t batt = 0;
  GoveeModel m;
  if (company == 0xEC88 && n == 6) {
    packed(d + 1, &t, &h);
    batt = d[4];
    m = GoveeModel::H5075;
  } else if (company == 0xEC88 && n == 7) {
    t = static_cast<int16_t>(le16(d + 1));
    h = le16(d + 3);
    batt = d[5];
    m = GoveeModel::H5074;
  } else if (company == 0x0001 && n == 6) {
    packed(d + 2, &t, &h);
    batt = d[5];
    m = GoveeModel::H510X;
  } else if (company == 0x8801 && n == 9) {
    t = static_cast<int16_t>(le16(d + 4));
    h = le16(d + 6);
    batt = d[8];
    m = GoveeModel::H5179;
  } else {
    return false;
  }
  if (t < -4500 || t > 10500 || h < 0 || h > 10000)  // Messbereich -40..100 °C; sonst ein anderes Paket mit derselben Kennung
    return false;
  // Bit 7 im Batteriebyte der gepackten Formate: der Sensor meldet einen Messfehler
  if ((m == GoveeModel::H5075 || m == GoveeModel::H510X) && (batt & 0x80) != 0)
    return false;
  batt &= 0x7F;
  out->temp_c100 = static_cast<int16_t>(t);
  out->hum_c100 = static_cast<uint16_t>(h);
  out->batt_pct = batt > 100 ? 100 : batt;
  out->model = m;
  return true;
}
}  // namespace

const char *govee_model_name(GoveeModel m) {
  switch (m) {
    case GoveeModel::H5075: return "H5072/H5075";
    case GoveeModel::H5074: return "H5074";
    case GoveeModel::H510X: return "H510x/H517x";
    case GoveeModel::H5179: return "H5179";
  }
  return "?";
}

bool govee_decode_adv(const std::vector<uint8_t> &adv, GoveeRecord *out) {
  // Manche Modelle senden zuerst andere Herstellerdaten (z. B. iBeacon): alle Strukturen ansehen
  size_t i = 0;
  while (i + 1 < adv.size()) {
    const size_t len = adv[i];
    if (len == 0 || i + 1 + len > adv.size())
      break;
    if (adv[i + 1] == 0xFF && len >= 3 && decode_one(static_cast<uint16_t>(le16(&adv[i + 2])), adv.data() + i + 4, len - 3, out))
      return true;
    i += 1 + len;
  }
  return false;
}

void GoveeDevice::configure(const std::vector<BtAddr> &macs, std::function<uint32_t()> now_ms) {
  std::lock_guard<std::mutex> l(mu_);
  now_ = std::move(now_ms);
  slots_.clear();
  for (size_t i = 0; i < macs.size() && i < kMaxSensors; i++) {
    Slot s;
    s.mac = macs[i];
    slots_.push_back(s);
    live_[i].start(now(), kStaleMs);
  }
}

void GoveeDevice::on_advert(const BtAdvert &a) {
  GoveeRecord rec;
  if (!govee_decode_adv(a.data, &rec))
    return;  // Werbepaket ohne Werte (z. B. nur der Name): kein Lebenszeichen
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

bool GoveeDevice::bus_fault() const {
  std::lock_guard<std::mutex> l(mu_);
  const uint32_t t = now();
  for (size_t i = 0; i < slots_.size(); i++)
    if (live_[i].fault(t))
      return true;
  return false;
}

bool GoveeDevice::rs485_online() const {
  std::lock_guard<std::mutex> l(mu_);
  const uint32_t t = now();
  for (size_t i = 0; i < slots_.size(); i++)
    if (slots_[i].valid && !live_[i].fault(t))
      return true;
  return false;
}

uint8_t GoveeDevice::rs485_read_bytes(uint8_t fn, std::vector<uint8_t> *out) {
  if (fn < kFnBase)
    return rs485_dev::UNKNOWN_FUNCTION;
  const size_t i = static_cast<size_t>(fn - kFnBase) / kFnPerSlot;
  const uint8_t field = static_cast<uint8_t>((fn - kFnBase) % kFnPerSlot);
  std::lock_guard<std::mutex> l(mu_);
  if (i >= slots_.size() || field >= kFieldCount)
    return rs485_dev::UNKNOWN_FUNCTION;
  const Slot &s = slots_[i];
  if (!s.valid)
    return rs485_dev::OFFLINE;
  const GoveeRecord &r = s.rec;
  const uint32_t age_s = static_cast<uint32_t>(now() - s.seen_ms) / 1000u;
  const uint16_t age = age_s > 65534u ? 65534u : static_cast<uint16_t>(age_s);
  std::vector<uint8_t> o;
  switch (field) {
    case F_ALL:
      put16(&o, static_cast<uint16_t>(r.temp_c100));
      put16(&o, r.hum_c100);
      o.push_back(r.batt_pct);
      o.push_back(static_cast<uint8_t>(s.rssi));
      put16(&o, age);
      o.push_back(static_cast<uint8_t>(r.model));
      break;
    case F_TEMP: put16(&o, static_cast<uint16_t>(r.temp_c100)); break;
    case F_HUM: put16(&o, r.hum_c100); break;
    case F_BATT: o.push_back(r.batt_pct); break;
    case F_RSSI: o.push_back(static_cast<uint8_t>(s.rssi)); break;
    case F_AGE: put16(&o, age); break;
    case F_MODEL: o.push_back(static_cast<uint8_t>(r.model)); break;
    default: return rs485_dev::UNKNOWN_FUNCTION;
  }
  *out = std::move(o);
  return rs485_dev::OK;
}

void GoveeDevice::collect(bool full, std::vector<MqttOut> *out) {
  std::lock_guard<std::mutex> l(mu_);
  if (full)  // alle Plätze vormerken; je Aufruf wird nur einer ausgegeben
    for (Slot &x : slots_) {
      x.force = true;
      x.last_fault = -1;
    }
  const uint32_t t = now();
  for (size_t i = 0; i < slots_.size(); i++) {
    Slot &s = slots_[i];
    const std::string p = std::to_string(i + 1) + "/";
    const int f = live_[i].fault(t) ? 1 : 0;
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
    if (!s.force && (s.rev == s.pub_rev || (s.pub_any && static_cast<uint32_t>(t - s.pub_ms) < publish_ms_)))
      continue;
    const GoveeRecord &r = s.rec;
    out->push_back({p + "temperature", dec(r.temp_c100), true});
    out->push_back({p + "humidity", dec(r.hum_c100), true});
    out->push_back({p + "battery", std::to_string(r.batt_pct), true});
    out->push_back({p + "rssi", std::to_string(s.rssi), true});
    out->push_back({p + "model", govee_model_name(r.model), true});
    s.pub_rev = s.rev;
    s.pub_ms = t;
    s.pub_any = true;
    s.force = false;
    next_ = i + 1;
    return;
  }
}

namespace {

BtDevice *govee_create() { return new GoveeDevice(); }
MqttDevice *govee_mqtt(BtDevice *d) { return static_cast<GoveeDevice *>(d); }
Rs485Device *govee_rs485(BtDevice *d) { return static_cast<GoveeDevice *>(d); }
void govee_apply_interval(BtDevice *d, long s) { static_cast<GoveeDevice *>(d)->set_publish_interval_s(s); }
const BtSetting kSettings[] = {{"interval", static_cast<long>(GoveeDevice::kPublishMs / 1000), 1, 3600, LBA_T_CFG_H_GOVEE_INTERVAL, govee_apply_interval}};

struct Entity {
  const char *component, *object, *name, *topic, *device_class, *unit;
  bool diagnostic;
};
const Entity kEntities[] = {
    {"sensor", "temperature", "Temperature", "temperature", "temperature", "°C", false},
    {"sensor", "humidity", "Humidity", "humidity", "humidity", "%", false},
    {"sensor", "battery", "Battery", "battery", "battery", "%", true},
    {"sensor", "rssi", "Signal strength", "rssi", "signal_strength", "dBm", true},
    {"binary_sensor", "bus_fault", "Bus fault", "bus_fault", "problem", nullptr, true},
};

}  // namespace

const BtDeviceDesc &govee_descriptor() {
  static const BtDeviceDesc d = [] {
    BtDeviceDesc x{};
    x.id = GoveeDevice::kId;
    x.name = GoveeDevice::kName;
    x.version = GoveeDevice::kVersion;
    x.kind = BtKind::ADVERTISE;
    x.max_macs = static_cast<uint8_t>(GoveeDevice::kMaxSensors);
    x.rs485_id = 8;
    x.writable = false;
    x.create = govee_create;
    x.discovery = govee_discovery;
    x.mqtt_of = govee_mqtt;
    x.rs485_of = govee_rs485;
    x.settings = kSettings;
    x.n_settings = sizeof(kSettings) / sizeof(kSettings[0]);
    x.discovery_per_mac = sizeof(kEntities) / sizeof(kEntities[0]);
    x.active_scan = true;
    return x;
  }();
  return d;
}

void govee_discovery(const AdapterDiscoveryConfig &cfg, const std::vector<BtAddr> &macs, std::vector<DiscoveryMessage> *out) {
  size_t index = 0;
  for (size_t slot = 1; slot <= GoveeDevice::kMaxSensors; slot++) {
    const std::string node = cfg.node_id + "_govee_" + std::to_string(slot);
    const std::string root = cfg.base_topic + "/bt/" + GoveeDevice::kId + "/" + std::to_string(slot);
    const bool used = slot <= macs.size();
    for (const Entity &e : kEntities) {
      if (!cfg.in_part(index++))
        continue;
      DiscoveryMessage m;
      m.topic = cfg.discovery_prefix + "/" + e.component + "/" + node + "/" + e.object + "/config";
      if (!used) {
        m.only_known = true;  // nur früher Gesendetes entfernen
      } else {
        const BtAddr &mac = macs[slot - 1];
        char suffix[8];
        snprintf(suffix, sizeof(suffix), "%02X%02X", mac.b[4], mac.b[5]);
        Json j;
        j.s("name", e.name).s("unique_id", node + "_" + e.object);
        Json av;
        av.s("topic", cfg.base_topic + "/status").s("payload_available", "online").s("payload_not_available", "offline");
        j.raw("availability", "[" + av.str() + "]");
        j.s("state_topic", root + "/" + e.topic).s("device_class", e.device_class);
        if (e.unit == nullptr) {
          j.s("payload_on", "ON").s("payload_off", "OFF");
        } else {
          j.s("unit_of_measurement", e.unit).s("state_class", "measurement");
          j.n("expire_after", static_cast<long>(GoveeDevice::kStaleMs / 1000));
        }
        if (e.diagnostic)
          j.s("entity_category", "diagnostic");
        Json dev;
        dev.arr("identifiers", {node});
        dev.raw("connections", "[[\"bluetooth\",\"" + bt_addr_str(mac) + "\"]]");
        dev.s("name", std::string("Govee ") + suffix).s("manufacturer", "Govee").s("model", "Thermometer").s("sw_version", GoveeDevice::kVersion);
        dev.s("via_device", cfg.node_id);
        j.obj("device", dev);
        m.payload = j.str();
      }
      out->push_back(std::move(m));
    }
  }
}

}  // namespace lin_bus_adapter
