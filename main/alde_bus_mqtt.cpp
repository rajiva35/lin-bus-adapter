// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "alde_bus_mqtt.h"

#include <cstdio>

#include "json.h"

namespace lin_bus_adapter {

using alde_bus::Field;
using alde_bus::Unit;

namespace {

struct EntityDef {
  Field field;
  bool binary;              // binary_sensor statt sensor
  const char *name;         // Anzeigename in Home Assistant
  const char *device_class; // nullptr = keine
  const char *unit;         // nullptr = keine
  const char *icon;         // nullptr = keine
  bool diagnostic;
};

const EntityDef kEntities[] = {
    {Field::GLYCOL_TEMP, false, "Glycol temperature", "temperature", "°C", nullptr, false},
    {Field::HOT_WATER_TEMP, false, "Hot water temperature", "temperature", "°C", nullptr, false},
    {Field::HEAT_COMMAND, false, "Heat command", "temperature", "°C", nullptr, false},
    {Field::HOT_WATER_TARGET, false, "Hot water target", "temperature", "°C", nullptr, false},
    {Field::ROOM_TEMP, false, "Room temperature", "temperature", "°C", nullptr, false},
    {Field::HOT_WATER_BOOST, true, "Hot water boost", nullptr, nullptr, "mdi:water-boiler", false},
    {Field::GAS_ON, true, "Gas", nullptr, nullptr, "mdi:fire", false},
    {Field::ELECTRIC_ALLOWED, false, "Electric power allowed", "power", "W", nullptr, false},
    {Field::ELECTRIC_APPLIED, false, "Electric power applied", "power", "W", nullptr, false},
    {Field::PCB_TEMP, false, "PCB temperature", "temperature", "°C", nullptr, true},
    {Field::WATER_TEMP, false, "Water temperature", "temperature", "°C", nullptr, false},
    {Field::BATTERY_VOLTAGE, false, "Battery voltage", "voltage", "V", nullptr, true},
    {Field::MAINS_CURRENT, false, "Mains current", "current", "A", nullptr, false},
    {Field::BURNER_FAN, false, "Burner fan", nullptr, "rpm", "mdi:fan", false},
};
static_assert(sizeof(kEntities) / sizeof(kEntities[0]) == alde_bus::kFieldCount, "jedes Feld braucht eine Entität");

const EntityDef &def_of(Field f) {
  for (const EntityDef &d : kEntities)
    if (d.field == f)
      return d;
  return kEntities[0];
}

// Festkomma ohne Gleitkomma: value / 10^decimals mit genau decimals Nachkommastellen
std::string fixed(int32_t v, int decimals) {
  if (decimals == 0)
    return std::to_string(v);
  int32_t div = 1;
  for (int i = 0; i < decimals; i++)
    div *= 10;
  const bool neg = v < 0;
  const int32_t a = neg ? -v : v;
  char buf[32];
  snprintf(buf, sizeof(buf), "%s%d.%0*d", neg ? "-" : "", (int) (a / div), decimals, (int) (a % div));
  return buf;
}

int decimals_of(Unit u) {
  switch (u) {
    case Unit::CELSIUS_X10: return 1;
    case Unit::AMPERE_X100:
    case Unit::VOLT_X100: return 2;
    default: return 0;
  }
}

}  // namespace

AldeBusDevice::AldeBusDevice(const AdapterDiscoveryConfig &cfg, const std::string &id, const std::string &name, const std::string &version, alde::Variant variant, NowFn now)
    : cfg_(cfg), id_(id), name_(name), version_(version), variant_(variant), now_(std::move(now)) { start_ms_ = now_(); }

bool AldeBusDevice::alive_() const { return seen_frame_ && (uint32_t) (now_() - last_frame_ms_) < kStaleMs; }

bool AldeBusDevice::bus_fault_() const { return (uint32_t) (now_() - (seen_frame_ ? last_frame_ms_ : start_ms_)) >= kStaleMs; }

bool AldeBusDevice::alive() const {
  std::lock_guard<std::mutex> l(mu_);
  return alive_();
}

bool AldeBusDevice::bus_fault() const {
  std::lock_guard<std::mutex> l(mu_);
  return bus_fault_();
}

bool AldeBusDevice::has(alde_bus::Field f) const {
  std::lock_guard<std::mutex> l(mu_);
  return has_[(size_t) f];
}

int32_t AldeBusDevice::value(alde_bus::Field f) const {
  std::lock_guard<std::mutex> l(mu_);
  return val_[(size_t) f];
}

uint8_t AldeBusDevice::rs485_read(uint8_t fn, uint16_t *value) {
  const bool is_mask = fn == alde_bus::kRs485FnValidMask;
  const size_t k = (size_t) (fn - alde_bus::kRs485FnFirst);
  if (!is_mask && (fn < alde_bus::kRs485FnFirst || k >= alde_bus::kFieldCount || !alde_bus::field_supported(variant_, (Field) k)))
    return rs485_dev::UNKNOWN_FUNCTION;
  std::lock_guard<std::mutex> l(mu_);
  if (!alive_())  // stiller Bus: keine veralteten Werte
    return rs485_dev::OFFLINE;
  if (is_mask) {
    uint16_t m = 0;
    for (size_t i = 0; i < alde_bus::kFieldCount; i++)
      if (has_[i])
        m = (uint16_t) (m | (1u << i));
    *value = m;
    return rs485_dev::OK;
  }
  if (!has_[k])
    return rs485_dev::OFFLINE;
  int32_t v = val_[k];  // 16 Bit: negative Werte als Zweierkomplement (Temperaturen)
  v = v < -32768 ? -32768 : (v > 65535 ? 65535 : v);
  *value = (uint16_t) v;
  return rs485_dev::OK;
}

uint8_t AldeBusDevice::rs485_write(uint8_t fn, uint8_t) {
  const size_t k = (size_t) (fn - alde_bus::kRs485FnFirst);
  const bool known = fn == alde_bus::kRs485FnValidMask || (fn >= alde_bus::kRs485FnFirst && k < alde_bus::kFieldCount && alde_bus::field_supported(variant_, (Field) k));
  return known ? rs485_dev::BAD_PARAM : rs485_dev::UNKNOWN_FUNCTION;  // nur lesen
}

void AldeBusDevice::on_frame(const lin::ObservedFrame &f) {
  if (f.status != lin::FrameStatus::VALID)
    return;
  std::lock_guard<std::mutex> l(mu_);
  last_frame_ms_ = now_();
  seen_frame_ = true;
  alde_bus::Reading r[alde_bus::kMaxReadings];
  const size_t n = alde_bus::decode(variant_, f, r);
  for (size_t i = 0; i < n; i++) {
    const size_t k = (size_t) r[i].field;
    if (!has_[k] || val_[k] != r[i].value)
      dirty_ = true;
    has_[k] = true;
    val_[k] = r[i].value;
  }
}

std::string AldeBusDevice::state_json() const {
  Json j;
  for (size_t i = 0; i < alde_bus::kFieldCount; i++) {
    if (!has_[i])
      continue;
    const Field f = (Field) i;
    const Unit u = alde_bus::unit_of(f);
    if (u == Unit::FLAG)
      j.b(alde_bus::field_key(f), val_[i] != 0);
    else
      j.raw(alde_bus::field_key(f), fixed(val_[i], decimals_of(u)));
  }
  return j.str();
}

std::string AldeBusDevice::discovery_topic(Field f) const {
  const EntityDef &d = def_of(f);
  return cfg_.discovery_prefix + "/" + (d.binary ? "binary_sensor" : "sensor") + "/" + cfg_.node_id + "_" + id_ + "/bus_" + alde_bus::field_key(f) + "/config";
}

std::string AldeBusDevice::discovery_payload(Field f) const {
  const EntityDef &d = def_of(f);
  const std::string node = cfg_.node_id + "_" + id_;
  const std::string key = alde_bus::field_key(f);
  Json j;
  j.s("name", d.name).s("unique_id", node + "_bus_" + key);
  Json a1, a2;
  a1.s("topic", cfg_.base_topic + "/status").s("payload_available", "online").s("payload_not_available", "offline");
  a2.s("topic", root() + "/availability").s("payload_available", "online").s("payload_not_available", "offline");
  j.raw("availability", "[" + a1.str() + "," + a2.str() + "]").s("availability_mode", "all");
  j.s("state_topic", root() + "/state");
  if (d.binary) {
    j.s("value_template", "{{ 'ON' if value_json." + key + " else 'OFF' }}").s("payload_on", "ON").s("payload_off", "OFF");
  } else {
    j.s("value_template", "{{ value_json." + key + " }}").s("state_class", "measurement");
  }
  if (d.device_class != nullptr)
    j.s("device_class", d.device_class);
  if (d.unit != nullptr)
    j.s("unit_of_measurement", d.unit);
  if (d.icon != nullptr)
    j.s("icon", d.icon);
  if (d.diagnostic)
    j.s("entity_category", "diagnostic");
  Json dev;
  dev.arr("identifiers", {node});
  dev.s("name", name_).s("manufacturer", "Alde").s("model", variant_ == alde::Variant::A3030P ? "Compact 3030 Plus" : "Compact 3020").s("sw_version", version_);
  dev.s("via_device", cfg_.node_id);
  j.obj("device", dev);
  return j.str();
}

std::string AldeBusDevice::fault_discovery_topic() const { return cfg_.discovery_prefix + "/binary_sensor/" + cfg_.node_id + "_" + id_ + "/lin_bus_fault/config"; }

std::string AldeBusDevice::fault_discovery_payload() const {
  const std::string node = cfg_.node_id + "_" + id_;
  Json j;
  j.s("name", "LIN bus fault").s("unique_id", node + "_lin_bus_fault");
  j.s("state_topic", root() + "/lin/bus_fault").s("payload_on", "ON").s("payload_off", "OFF").s("device_class", "problem").s("entity_category", "diagnostic");
  Json a1;  // nur der Adapter: auch ein stiller Bus (availability offline) muss als Fehler sichtbar bleiben
  a1.s("topic", cfg_.base_topic + "/status").s("payload_available", "online").s("payload_not_available", "offline");
  j.raw("availability", "[" + a1.str() + "]");
  Json dev;
  dev.arr("identifiers", {node});
  dev.s("name", name_).s("manufacturer", "Alde").s("model", variant_ == alde::Variant::A3030P ? "Compact 3030 Plus" : "Compact 3020").s("sw_version", version_);
  dev.s("via_device", cfg_.node_id);
  j.obj("device", dev);
  return j.str();
}

void AldeBusDevice::collect(bool full, std::vector<MqttOut> *out) {
  std::lock_guard<std::mutex> l(mu_);
  // Entität "LIN bus fault": von Anfang an (ein Bus ohne Frames ist der Fehlerfall), nach (erneutem) Verbinden erneut
  if (cfg_.enabled && (full || !fault_announced_)) {
    out->push_back({fault_discovery_topic(), fault_discovery_payload(), true, true, 1});
    fault_announced_ = true;
  } else if (!cfg_.enabled) {
    fault_announced_ = true;
  }
  // Entitäten: neu, sobald ihr Wert zum ersten Mal da ist; nach (erneutem) Verbinden und beim Neustart von Home Assistant erneut alle bekannten
  if (cfg_.enabled) {
    for (size_t i = 0; i < alde_bus::kFieldCount; i++) {
      if (!has_[i] || (announced_[i] && !full))
        continue;
      out->push_back({discovery_topic((Field) i), discovery_payload((Field) i), true, true, 1});
      announced_[i] = true;
    }
  } else {
    for (size_t i = 0; i < alde_bus::kFieldCount; i++)
      announced_[i] = has_[i];
  }
  if (!seen_frame_)
    return;  // vorher gibt es nichts zu melden (keine Entitäten, kein "offline")
  const int online = alive_() ? 1 : 0;
  if (full || online != avail_sent_) {
    out->push_back({"availability", online ? "online" : "offline", true});
    avail_sent_ = online;
  }
  const uint32_t now = now_();
  if (full || (dirty_ && (!state_sent_ || (uint32_t) (now - last_state_ms_) >= kMinPublishMs))) {
    bool any = false;
    for (size_t i = 0; i < alde_bus::kFieldCount; i++)
      any = any || has_[i];
    if (any) {
      out->push_back({"state", state_json(), true});
      state_sent_ = true;
      last_state_ms_ = now;
      dirty_ = false;
    }
  }
}

}  // namespace lin_bus_adapter
