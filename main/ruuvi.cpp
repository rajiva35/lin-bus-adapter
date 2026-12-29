// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "ruuvi.h"
#include "lba_text.h"

#include <cstdio>

#include "json.h"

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
std::string num(long v) { return std::to_string(v); }
}  // namespace

void RuuviDevice::configure(const std::vector<BtAddr> &macs, std::function<uint32_t()> now_ms) {
  std::lock_guard<std::mutex> l(mu_);
  now_ = std::move(now_ms);
  tags_.clear();
  const size_t n = macs.size() < kMaxTags ? macs.size() : kMaxTags;
  for (size_t i = 0; i < n; i++) {
    Tag t;
    t.mac = macs[i];
    tags_.push_back(t);
    live_[i].start(now());
  }
  ntags_.store(n);
}

void RuuviDevice::on_advert(const BtAdvert &a) {
  RuuviRecord rec;
  if (!ruuvi_decode_adv(a.data, &rec))
    return;  // anderes Paket desselben Geräts (zum Beispiel eine Scan-Antwort) oder ein unbekanntes Format: gilt nicht als Lebenszeichen
  std::lock_guard<std::mutex> l(mu_);
  for (size_t i = 0; i < tags_.size(); i++) {
    Tag &t = tags_[i];
    if (!(t.mac == a.addr))
      continue;
    t.rec = rec;
    t.valid = true;
    t.rssi = a.rssi;
    t.seen_ms = now();
    t.rev++;
    live_[i].seen(t.seen_ms);
  }
}

bool RuuviDevice::bus_fault() const {
  const size_t n = ntags_.load();
  const uint32_t t = now();
  for (size_t i = 0; i < n; i++)
    if (live_[i].fault(t))
      return true;
  return false;
}

bool RuuviDevice::rs485_online() const {
  std::lock_guard<std::mutex> l(mu_);
  const uint32_t t = now();
  for (size_t i = 0; i < tags_.size(); i++)
    if (tags_[i].valid && !live_[i].fault(t))
      return true;  // mindestens ein Sensor hat Daten geliefert und meldet sich noch
  return false;
}

uint8_t RuuviDevice::rs485_read(uint8_t, uint16_t *) { return rs485_dev::UNKNOWN_FUNCTION; }  // die Werte kommen über rs485_read_bytes (CA/Ca)
uint8_t RuuviDevice::rs485_write(uint8_t fn, uint8_t) { return fn >= kFnBase ? rs485_dev::BAD_PARAM : rs485_dev::UNKNOWN_FUNCTION; }

uint8_t RuuviDevice::rs485_read_bytes(uint8_t fn, std::vector<uint8_t> *out) {
  if (fn < kFnBase)
    return rs485_dev::UNKNOWN_FUNCTION;
  const size_t slot = static_cast<size_t>(fn - kFnBase) / kFnPerTag;
  const uint8_t field = static_cast<uint8_t>((fn - kFnBase) % kFnPerTag);
  if (slot >= ntags_.load() || field >= kFieldCount)
    return rs485_dev::UNKNOWN_FUNCTION;
  std::lock_guard<std::mutex> l(mu_);
  if (slot >= tags_.size())
    return rs485_dev::UNKNOWN_FUNCTION;
  const Tag &t = tags_[slot];
  if (!t.valid)
    return rs485_dev::OFFLINE;  // von diesem Sensor kam noch nichts
  const RuuviRecord &r = t.rec;
  const uint32_t age_s = static_cast<uint32_t>(now() - t.seen_ms) / 1000u;
  const uint16_t age = age_s > 65534u ? 65534u : static_cast<uint16_t>(age_s);
  // „nicht verfügbar“: int16 0x8000, uint16 0xFFFF, uint8 0xFF, int8 0x80 (wie im Format 5 der Sensoren)
  const uint16_t temp = r.has_temp ? static_cast<uint16_t>(ruuvi_temp_c001(r)) : 0x8000;
  const uint16_t hum = r.has_hum ? ruuvi_hum_c001(r) : 0xFFFF;
  const uint16_t press = r.has_press ? ruuvi_press_dhpa(r) : 0xFFFF;
  const uint16_t batt = r.has_batt ? r.batt_mv : 0xFFFF;
  const uint8_t move = r.has_move ? r.move : 0xFF;
  const uint16_t seq = r.has_seq ? r.seq : 0xFFFF;
  const uint8_t tx = r.has_tx ? static_cast<uint8_t>(r.tx_dbm) : 0x80;
  std::vector<uint8_t> o;
  auto acc = [&](int i) { put16(&o, r.has_acc ? static_cast<uint16_t>(r.acc_mg[i]) : 0x8000); };
  switch (field) {
    case F_ALL:
      put16(&o, temp);
      put16(&o, hum);
      put16(&o, press);
      put16(&o, batt);
      acc(0);
      acc(1);
      acc(2);
      o.push_back(move);
      put16(&o, seq);
      o.push_back(tx);
      o.push_back(static_cast<uint8_t>(t.rssi));
      put16(&o, age);
      break;
    case F_TEMP: put16(&o, temp); break;
    case F_HUM: put16(&o, hum); break;
    case F_PRESS: put16(&o, press); break;
    case F_BATT: put16(&o, batt); break;
    case F_MOVE: o.push_back(move); break;
    case F_RSSI: o.push_back(static_cast<uint8_t>(t.rssi)); break;
    case F_AGE: put16(&o, age); break;
    case F_ACC:
      acc(0);
      acc(1);
      acc(2);
      break;
    case F_TX: o.push_back(tx); break;
    case F_SEQ: put16(&o, seq); break;
    default: return rs485_dev::UNKNOWN_FUNCTION;
  }
  *out = std::move(o);
  return rs485_dev::OK;
}

void RuuviDevice::collect(bool full, std::vector<MqttOut> *out) {
  std::lock_guard<std::mutex> l(mu_);
  if (full)  // alle Plätze vormerken; je Aufruf wird nur einer ausgegeben
    for (Tag &x : tags_) {
      x.force = true;
      x.last_fault = -1;
    }
  const uint32_t t_now = now();
  for (size_t i = 0; i < tags_.size(); i++) {
    Tag &t = tags_[i];
    const std::string p = num(static_cast<long>(i + 1)) + "/";
    const int f = live_[i].fault(t_now) ? 1 : 0;  // Busfehler dieses Sensors: nur bei Änderung, nach (erneutem) Verbinden immer
    if (f != t.last_fault) {
      out->push_back({p + "bus_fault", f ? "ON" : "OFF", true});
      t.last_fault = f;
    }
  }
  for (size_t k = 0; k < tags_.size(); k++) {
    const size_t i = (next_ + k) % tags_.size();
    Tag &t = tags_[i];
    const std::string p = num(static_cast<long>(i + 1)) + "/";
    if (!t.valid)
      continue;
    const bool fresh = t.rev != t.pub_rev;
    if (!t.force && (!fresh || (t.pub_any && static_cast<uint32_t>(t_now - t.pub_ms) < publish_ms_)))
      continue;
    const RuuviRecord &r = t.rec;
    if (r.has_temp)
      out->push_back({p + "temperature", fmt("%.2f", ruuvi_temp_c001(r) / 100.0), true});
    if (r.has_hum)
      out->push_back({p + "humidity", fmt("%.2f", ruuvi_hum_c001(r) / 100.0), true});
    if (r.has_press)
      out->push_back({p + "pressure", fmt("%.1f", ruuvi_press_dhpa(r) / 10.0), true});
    if (r.has_batt)
      out->push_back({p + "battery_voltage", fmt("%.3f", r.batt_mv / 1000.0), true});
    if (r.has_move)
      out->push_back({p + "movement_counter", num(r.move), true});
    if (r.has_acc) {
      out->push_back({p + "acceleration_x", num(r.acc_mg[0]), true});
      out->push_back({p + "acceleration_y", num(r.acc_mg[1]), true});
      out->push_back({p + "acceleration_z", num(r.acc_mg[2]), true});
    }
    if (r.has_tx)
      out->push_back({p + "tx_power", num(r.tx_dbm), true});
    if (r.has_seq)
      out->push_back({p + "measurement_sequence", num(r.seq), true});
    out->push_back({p + "rssi", num(t.rssi), true});
    t.pub_rev = t.rev;
    t.pub_ms = t_now;
    t.pub_any = true;
    t.force = false;
    next_ = i + 1;
    return;
  }
}

namespace {

BtDevice *ruuvi_create() { return new RuuviDevice(); }
MqttDevice *ruuvi_mqtt(BtDevice *d) { return static_cast<RuuviDevice *>(d); }
Rs485Device *ruuvi_rs485(BtDevice *d) { return static_cast<RuuviDevice *>(d); }

struct Entity {
  const char *object, *name, *topic, *device_class, *unit, *state_class;
  bool diagnostic;
  const char *icon = nullptr;  // mdi:... (nur wo es keine passende Geräteklasse gibt)
};
// Neun Sensoren je Tag (Temperatur, Feuchte, Druck, Batterie, Signal, Bewegungszähler, Beschleunigung x/y/z) und der Binärsensor bus_fault; Sendeleistung und
// Laufnummer stehen nur in MQTT und RS485. Die Beschleunigung ist ein normaler Sensor (keine Diagnose) mit Pfeil-Symbol je Achse.
const Entity kEntities[] = {
    {"temperature", "Temperature", "temperature", "temperature", "°C", "measurement", false},
    {"humidity", "Humidity", "humidity", "humidity", "%", "measurement", false},
    {"pressure", "Pressure", "pressure", "pressure", "hPa", "measurement", false},
    {"battery", "Battery", "battery_voltage", "voltage", "V", "measurement", true},
    {"rssi", "Signal strength", "rssi", "signal_strength", "dBm", "measurement", true},
    {"movement", "Movement counter", "movement_counter", nullptr, nullptr, "total_increasing", true},
    {"acceleration_x", "Acceleration X", "acceleration_x", nullptr, "mg", "measurement", false, "mdi:axis-x-arrow"},
    {"acceleration_y", "Acceleration Y", "acceleration_y", nullptr, "mg", "measurement", false, "mdi:axis-y-arrow"},
    {"acceleration_z", "Acceleration Z", "acceleration_z", nullptr, "mg", "measurement", false, "mdi:axis-z-arrow"},
};

void ruuvi_apply_interval(BtDevice *d, long s) { static_cast<RuuviDevice *>(d)->set_publish_interval_s(s); }
const BtSetting kRuuviSettings[] = {{"interval", static_cast<long>(RuuviDevice::kPublishMs / 1000), 1, 3600, LBA_T_CFG_H_RUUVI_INTERVAL, ruuvi_apply_interval}};

}  // namespace

const BtDeviceDesc &ruuvi_descriptor() {
  static const BtDeviceDesc d = [] {
    BtDeviceDesc x{};
    x.id = RuuviDevice::kId;
    x.name = RuuviDevice::kName;
    x.version = RuuviDevice::kVersion;
    x.kind = BtKind::ADVERTISE;
    x.max_macs = static_cast<uint8_t>(RuuviDevice::kMaxTags);
    x.rs485_id = 1;      // Ca, Adresse 1
    x.writable = false;  // nur Daten
    x.create = ruuvi_create;
    x.discovery = ruuvi_discovery;
    x.discovery_per_mac = sizeof(kEntities) / sizeof(kEntities[0]) + 1;
    x.mqtt_of = ruuvi_mqtt;
    x.rs485_of = ruuvi_rs485;
    x.settings = kRuuviSettings;
    x.n_settings = sizeof(kRuuviSettings) / sizeof(kRuuviSettings[0]);
    return x;
  }();
  return d;
}

// Geräteblock (alle Entitäten eines Tags gehören zu einem Gerät): sw_version ist die Version des Ruuvi-Treibers im Adapter, wie bei den anderen Geräten.
static Json ruuvi_device_block(const AdapterDiscoveryConfig &cfg, const std::string &node, const BtAddr &mac, const char *suffix) {
  Json dev;
  dev.arr("identifiers", {node});
  dev.raw("connections", "[[\"bluetooth\",\"" + bt_addr_str(mac) + "\"]]");
  dev.s("name", std::string("Ruuvi ") + suffix).s("manufacturer", "Ruuvi Innovations").s("model", "RuuviTag").s("sw_version", RuuviDevice::kVersion).s("via_device", cfg.node_id);
  return dev;
}

void ruuvi_discovery(const AdapterDiscoveryConfig &cfg, const std::vector<BtAddr> &macs, std::vector<DiscoveryMessage> *out) {
  size_t index = 0;
  for (size_t slot = 1; slot <= RuuviDevice::kMaxTags; slot++) {
    const std::string node = cfg.node_id + "_ruuvi_" + num(static_cast<long>(slot));
    const std::string root = cfg.base_topic + "/bt/" + RuuviDevice::kId + "/" + num(static_cast<long>(slot));
    const bool used = slot <= macs.size();
    for (const Entity &e : kEntities) {
      if (!cfg.in_part(index++))
        continue;
      DiscoveryMessage m;
      m.topic = cfg.discovery_prefix + "/sensor/" + node + "/" + e.object + "/config";
      if (used) {  // belegter Platz: Entität anlegen, sonst bleibt die Nachricht leer (= in Home Assistant entfernen)
        const BtAddr &mac = macs[slot - 1];
        char suffix[8];
        snprintf(suffix, sizeof(suffix), "%02X%02X", mac.b[4], mac.b[5]);  // wie Ruuvi seine Geräte benennt: die letzten zwei MAC-Bytes
        Json j;
        j.s("name", e.name).s("unique_id", node + "_" + e.object);
        Json av;
        av.s("topic", cfg.base_topic + "/status").s("payload_available", "online").s("payload_not_available", "offline");
        j.raw("availability", "[" + av.str() + "]");
        j.s("state_topic", root + "/" + e.topic);
        if (e.device_class != nullptr)
          j.s("device_class", e.device_class);
        if (e.unit != nullptr)
          j.s("unit_of_measurement", e.unit);
        j.s("state_class", e.state_class);
        j.n("expire_after", 120);  // keine Werte mehr (Sensor leer, außer Reichweite): „nicht verfügbar“
        if (e.diagnostic)
          j.s("entity_category", "diagnostic");
        if (e.icon != nullptr)
          j.s("icon", e.icon);
        Json dev = ruuvi_device_block(cfg, node, mac, suffix);
        j.obj("device", dev);
        m.payload = j.str();
      }
      out->push_back(std::move(m));
    }
    // Busfehler dieses Sensors (kein Werbepaket mehr innerhalb der Frist): Binärsensor Problem, Diagnose
    if (cfg.in_part(index++)) {
      DiscoveryMessage bf;
      bf.topic = cfg.discovery_prefix + "/binary_sensor/" + node + "/bus_fault/config";
      if (used) {
        const BtAddr &mac = macs[slot - 1];
        char suffix[8];
        snprintf(suffix, sizeof(suffix), "%02X%02X", mac.b[4], mac.b[5]);
        Json j;
        j.s("name", "Bus fault").s("unique_id", node + "_bus_fault");
        Json av;
        av.s("topic", cfg.base_topic + "/status").s("payload_available", "online").s("payload_not_available", "offline");
        j.raw("availability", "[" + av.str() + "]");
        j.s("state_topic", root + "/bus_fault").s("payload_on", "ON").s("payload_off", "OFF").s("device_class", "problem").s("entity_category", "diagnostic");
        Json dev = ruuvi_device_block(cfg, node, mac, suffix);
        j.obj("device", dev);
        bf.payload = j.str();
      }
      out->push_back(std::move(bf));
    }
  }
}

}  // namespace lin_bus_adapter
