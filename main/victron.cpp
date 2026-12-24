// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "victron.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "json.h"
#include "lba_text.h"

namespace lin_bus_adapter {
namespace {

std::string trim(const std::string &s) {
  const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
  return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
bool one_mac(const std::string &s, BtAddr *out) {
  std::vector<BtAddr> v;
  if (bt_addr_list_parse(s, 1, &v) != BtListErr::OK || v.size() != 1)
    return false;
  *out = v[0];
  return true;
}
std::string num(long v) { return std::to_string(v); }
std::string suffix_of(const BtAddr &mac) {
  char s[8];
  snprintf(s, sizeof(s), "%02X%02X", mac.b[4], mac.b[5]);
  return s;
}

// Eine Discovery-Nachricht; f == nullptr: eine der festen Entitäten (status, rssi, bus_fault).
struct Ent {
  const char *key, *name, *unit, *device_class, *state_class;
  bool binary, diagnostic;
};
const Ent kFixed[] = {{"status", "Status", nullptr, nullptr, nullptr, false, true},
                      {"rssi", "Signal strength", "dBm", "signal_strength", "measurement", false, true},
                      {"bus_fault", "Bus fault", nullptr, "problem", nullptr, true, true}};

Ent ent_of(const VicField &f) {
  const bool diag = strcmp(f.key, "error") == 0 || strstr(f.key, "flags") != nullptr;
  return {f.key, f.name, f.unit, f.device_class, f.state_class, false, diag};
}

std::string disc_topic(const AdapterDiscoveryConfig &cfg, size_t slot, const Ent &e) {
  return cfg.discovery_prefix + (e.binary ? "/binary_sensor/" : "/sensor/") + cfg.node_id + "_victron_" + num((long) slot + 1) + "/" + e.key + "/config";
}

std::string disc_payload(const AdapterDiscoveryConfig &cfg, size_t slot, const Ent &e, const BtAddr &mac, const char *model) {
  const std::string node = cfg.node_id + "_victron_" + num((long) slot + 1);
  Json j;
  j.s("name", e.name).s("unique_id", node + "_" + e.key);
  Json av;
  av.s("topic", cfg.base_topic + "/status").s("payload_available", "online").s("payload_not_available", "offline");
  j.raw("availability", "[" + av.str() + "]");
  j.s("state_topic", cfg.base_topic + "/bt/victron/" + num((long) slot + 1) + "/" + e.key);
  if (e.binary)
    j.s("payload_on", "ON").s("payload_off", "OFF");
  if (e.device_class != nullptr)
    j.s("device_class", e.device_class);
  if (e.unit != nullptr)
    j.s("unit_of_measurement", e.unit);
  if (e.state_class != nullptr)
    j.s("state_class", e.state_class);
  if (e.diagnostic)
    j.s("entity_category", "diagnostic");
  Json dev;
  dev.arr("identifiers", {node});
  dev.raw("connections", "[[\"bluetooth\",\"" + bt_addr_str(mac) + "\"]]");
  dev.s("name", "Victron " + suffix_of(mac)).s("manufacturer", "Victron Energy");
  if (model != nullptr)
    dev.s("model", model);
  dev.s("sw_version", VictronDevice::kVersion).s("via_device", cfg.node_id);
  j.obj("device", dev);
  return j.str();
}

}  // namespace

bool victron_entries_parse(const std::string &raw, VictronEntries *out, std::string *err) {
  auto fail = [&](const char *m) {
    if (err != nullptr)
      *err = m;
    return false;
  };
  *out = VictronEntries();
  size_t slot = 0, pos = 0;
  while (pos <= raw.size() && !raw.empty()) {
    size_t end = raw.find(',', pos);
    if (end == std::string::npos)
      end = raw.size();
    const std::string item = trim(raw.substr(pos, end - pos));
    if (!item.empty()) {
      if (slot >= kVictronSlots)
        return fail(LBA_T_VIC_FULL);
      const size_t eq = item.find('=');
      VictronEntry e;
      uint8_t k[16];
      if (eq == std::string::npos || !one_mac(item.substr(0, eq), &e.mac))
        return fail(LBA_T_VIC_FORMAT);
      e.key = item.substr(eq + 1);
      if (!victron_key_parse(e.key, k))
        return fail(LBA_T_VIC_KEY);
      for (const VictronEntry &o : *out)
        if (o.used && o.mac == e.mac)
          return fail(LBA_T_CFG_BT_ERR_MAC_LIST_DUP);
      e.used = true;
      (*out)[slot] = e;
    }
    slot++;
    pos = end + 1;
  }
  return true;
}

std::string victron_entries_format(const VictronEntries &e) {
  size_t last = 0;
  for (size_t i = 0; i < e.size(); i++)
    if (e[i].used)
      last = i + 1;
  std::string s;
  for (size_t i = 0; i < last; i++) {
    if (i != 0)
      s += ",";
    if (e[i].used)
      s += bt_addr_str(e[i].mac) + "=" + e[i].key;
  }
  return s;
}

bool victron_cfg_merge(const std::string &current, const std::string &input, std::string *out, std::string *err) {
  auto fail = [&](const char *m) {
    if (err != nullptr)
      *err = m;
    return false;
  };
  const std::string in = trim(input);
  if (in.empty()) {
    out->clear();
    return true;
  }
  VictronEntries e;
  if (!victron_entries_parse(current, &e, err))
    e = VictronEntries();
  const size_t sp = in.find_first_of(" \t");
  BtAddr mac;
  if (!one_mac(in.substr(0, sp), &mac))
    return fail(LBA_T_VIC_FORMAT);
  const std::string key = sp == std::string::npos ? std::string() : trim(in.substr(sp));
  int at = -1;
  for (size_t i = 0; i < e.size(); i++)
    if (e[i].used && e[i].mac == mac)
      at = (int) i;
  if (key.empty()) {
    if (at < 0)
      return fail(LBA_T_VIC_UNKNOWN);
    e[at] = VictronEntry();
  } else {
    uint8_t k[16];
    if (!victron_key_parse(key, k))
      return fail(LBA_T_VIC_KEY);
    for (size_t i = 0; at < 0 && i < e.size(); i++)
      if (!e[i].used)
        at = (int) i;
    if (at < 0)
      return fail(LBA_T_VIC_FULL);
    e[at] = VictronEntry{true, mac, key};
  }
  *out = victron_entries_format(e);
  return true;
}

bool victron_cfg_check(const std::string &value, std::string *err) {
  VictronEntries e;
  return victron_entries_parse(value, &e, err);
}

std::string victron_list_show(const std::string &raw, const BtDevice *dev) {
  VictronEntries e;
  std::string err, s;
  victron_entries_parse(raw, &e, &err);
  for (size_t i = 0; i < e.size(); i++) {
    if (!e[i].used)
      continue;
    std::string type = dev != nullptr ? static_cast<const VictronDevice *>(dev)->type_name(e[i].mac) : std::string();
    s += "\n    " + num((long) i + 1) + ": " + bt_addr_str(e[i].mac) + "  " + (type.empty() ? LBA_T_VIC_TYPE_UNKNOWN : type.c_str()) + " " + LBA_T_VIC_KEY_SET;
  }
  return s;
}

std::string victron_cfg_show(const std::string &raw) {
  VictronEntries e;
  std::string err, s;
  victron_entries_parse(raw, &e, &err);
  for (size_t i = 0; i < e.size(); i++)
    if (e[i].used)
      s += "\n    " + num((long) i + 1) + ": " + bt_addr_str(e[i].mac) + " " + LBA_T_VIC_KEY_SET;
  return s.empty() ? "\"\"" : s;
}

std::string victron_mac_list(const std::string &raw) {
  VictronEntries e;
  std::string err, s;
  if (!victron_entries_parse(raw, &e, &err))
    return s;
  for (const VictronEntry &x : e)
    if (x.used)
      s += (s.empty() ? "" : ",") + bt_addr_str(x.mac);
  return s;
}

int victron_slot_of(const std::string &raw, const BtAddr &mac) {
  VictronEntries e;
  std::string err;
  victron_entries_parse(raw, &e, &err);
  for (size_t i = 0; i < e.size(); i++)
    if (e[i].used && e[i].mac == mac)
      return (int) i + 1;
  return 0;
}

void VictronDevice::set_entries(const std::string &raw) {
  std::lock_guard<std::mutex> l(mu_);
  VictronEntries e;
  std::string err;
  victron_entries_parse(raw, &e, &err);
  for (size_t i = 0; i < kVictronSlots; i++) {
    slots_[i] = Slot();
    slots_[i].cfg = e[i];
    if (e[i].used) {
      victron_key_parse(e[i].key, slots_[i].key);
      live_[i].start(now());
    }
  }
}

void VictronDevice::configure(const std::vector<BtAddr> &, std::function<uint32_t()> now_ms) {
  std::lock_guard<std::mutex> l(mu_);
  now_ = std::move(now_ms);  // die Einträge samt Schlüsseln kommen über set_entries
}

void VictronDevice::on_advert(const BtAdvert &a) {
  const uint8_t *p;
  size_t n;
  VicHeader h;
  if (!victron_find(a.data, &p, &n, &h))
    return;
  std::lock_guard<std::mutex> l(mu_);
  for (size_t i = 0; i < kVictronSlots; i++) {
    Slot &s = slots_[i];
    if (!s.cfg.used || !(s.cfg.mac == a.addr))
      continue;
    s.rssi = a.rssi;
    const VicType *t = victron_type(h.record);
    s.seen = t;
    s.heard = true;
    uint8_t plain[kVictronMaxData];
    size_t len = 0;
    if (t == nullptr) {
      s.status = "unsupported";
    } else if (!victron_decrypt(p, n, s.key, plain, &len)) {
      s.status = "wrong key";
    } else {
      s.type = t;
      s.model = h.model;
      victron_decode(*t, plain, len, &s.values);
      s.status = "ok";
      s.data_ms = now();
      s.rev++;
      live_[i].seen(now());
    }
  }
}

bool VictronDevice::bus_fault() const {
  std::lock_guard<std::mutex> l(mu_);
  const uint32_t t = now();
  for (size_t i = 0; i < kVictronSlots; i++)
    if (slots_[i].cfg.used && live_[i].fault(t))
      return true;
  return false;
}

std::string VictronDevice::type_name(const BtAddr &mac) const {
  std::lock_guard<std::mutex> l(mu_);
  for (const Slot &s : slots_)
    if (s.cfg.used && s.cfg.mac == mac && s.heard)
      return s.seen != nullptr ? s.seen->name : "?";
  return std::string();
}

bool VictronDevice::rs485_online() const {
  std::lock_guard<std::mutex> l(mu_);
  const uint32_t t = now();
  for (size_t i = 0; i < kVictronSlots; i++)
    if (slots_[i].cfg.used && slots_[i].rev != 0 && !live_[i].fault(t))
      return true;
  return false;
}

uint8_t VictronDevice::rs485_read_bytes(uint8_t fn, std::vector<uint8_t> *out) {
  if (fn < kFnBase)
    return rs485_dev::UNKNOWN_FUNCTION;
  const size_t i = static_cast<size_t>(fn - kFnBase) / kFnPerSlot;
  const uint8_t field = static_cast<uint8_t>((fn - kFnBase) % kFnPerSlot);
  if (i >= kVictronSlots || field >= kFieldCount)
    return rs485_dev::UNKNOWN_FUNCTION;
  std::lock_guard<std::mutex> l(mu_);
  const Slot &s = slots_[i];
  if (!s.cfg.used)
    return rs485_dev::UNKNOWN_FUNCTION;
  std::vector<uint8_t> o;
  if (field == F_HEAD) {  // immer lesbar, auch zur Fehlersuche
    const uint8_t status = strcmp(s.status, "ok") == 0 ? 0 : strcmp(s.status, "no data") == 0 ? 1 : strcmp(s.status, "wrong key") == 0 ? 2 : 3;
    const uint32_t age = s.rev != 0 ? static_cast<uint32_t>(now() - s.data_ms) / 1000u : 0xFFFF;
    o.push_back(s.seen != nullptr ? s.seen->record : 0);
    o.push_back(status);
    victron_put_be(&o, s.model, 2);
    victron_put_be(&o, age > 0xFFFF ? 0xFFFF : age > 0xFFFE && s.rev != 0 ? 0xFFFE : age, 2);
    o.push_back(s.heard ? static_cast<uint8_t>(s.rssi) : 0x80);
    o.push_back(live_[i].fault(now()) ? 1 : 0);
  } else if (s.rev == 0 || s.type == nullptr) {
    return rs485_dev::OFFLINE;
  } else if (field == F_ALL) {
    o = victron_block(*s.type, s.values);
  } else {
    // Werte, die bei jedem Typ dasselbe bedeuten: der erste passende Name zählt
    struct Common {
      const char *keys[3];
      double factor;
      uint8_t len;
      bool is_signed;
    };
    static const Common kCommon[] = {{{"voltage", "output_voltage", "output_voltage_1"}, 100, 2, true},
                                     {{"current", "output_current", "output_current_1"}, 1000, 4, true},
                                     {{"soc", nullptr, nullptr}, 10, 2, false},
                                     {{"temperature", nullptr, nullptr}, 10, 2, true},
                                     {{"pv_power", nullptr, nullptr}, 1, 2, false},
                                     {{"ac_out_power", nullptr, nullptr}, 1, 4, true},
                                     {{"state", nullptr, nullptr}, 1, 1, false},
                                     {{"error", nullptr, nullptr}, 1, 1, false}};
    const Common &c = kCommon[field - F_VOLTAGE];
    const VicValue *hit = nullptr;
    for (const char *key : c.keys)
      for (const VicValue &x : s.values)
        if (hit == nullptr && key != nullptr && strcmp(x.field->key, key) == 0)
          hit = &x;
    if (hit == nullptr)
      return rs485_dev::UNKNOWN_FUNCTION;  // diesen Wert hat der Gerätetyp nicht
    const int64_t na = c.is_signed ? (int64_t) (1ull << (8 * c.len - 1)) : (int64_t) ((1ull << (8 * c.len)) - 1);
    victron_put_be(&o, hit->valid ? static_cast<int64_t>(llround(hit->number * c.factor)) : na, c.len);
  }
  *out = std::move(o);
  return rs485_dev::OK;
}

// Entitäten eines Platzes: die Felder, die das letzte Paket geliefert hat; alle anderen werden einmal je Start entfernt.
void VictronDevice::queue_discovery(size_t i) {
  Slot &s = slots_[i];
  if (!cfg_.enabled)
    return;
  for (const VicField *any : victron_all_fields()) {
    const VicField *mine = nullptr;
    for (const VicValue &v : s.values)
      if (strcmp(v.field->key, any->key) == 0)
        mine = v.field;
    const Ent e = ent_of(mine != nullptr ? *mine : *any);
    if (mine != nullptr)
      disc_.push_back({disc_topic(cfg_, i, e), disc_payload(cfg_, i, e, s.cfg.mac, s.type->name), true, true, 1});
    else if (!s.removals_done)
      disc_.push_back({disc_topic(cfg_, i, e), std::string(), true, true, 1});
  }
  s.removals_done = true;
}

void VictronDevice::collect(bool full, std::vector<MqttOut> *out) {
  std::lock_guard<std::mutex> l(mu_);
  const uint32_t t = now();
  if (full)
    disc_.clear();
  for (size_t i = 0; i < kVictronSlots; i++) {
    Slot &s = slots_[i];
    if (!s.cfg.used)
      continue;
    if (full) {
      s.signature.clear();
      s.force = true;
      s.last_fault = -1;
      s.pub_status = nullptr;
    }
    const std::string p = num((long) i + 1) + "/";
    const int f = live_[i].fault(t) ? 1 : 0;
    if (f != s.last_fault) {
      out->push_back({p + "bus_fault", f ? "ON" : "OFF", true});
      s.last_fault = f;
    }
    if (s.pub_status != s.status) {
      out->push_back({p + "status", s.status, true});
      s.pub_status = s.status;
    }
  }
  if (stepped_ && static_cast<uint32_t>(t - last_step_ms_) < kGapMs)
    return;
  auto step = [&]() {
    last_step_ms_ = t;
    stepped_ = true;
  };
  // 1. Neue oder geänderte Typen: Discovery vor den Werten
  if (disc_.empty()) {
    for (size_t i = 0; i < kVictronSlots; i++) {
      Slot &s = slots_[i];
      if (!s.cfg.used || s.type == nullptr)
        continue;
      std::string sig = s.type->name;
      for (const VicValue &v : s.values)
        sig += std::string(",") + v.field->key;
      if (sig != s.signature) {
        s.signature = sig;
        queue_discovery(i);
        s.force = true;
        break;
      }
    }
  }
  if (!disc_.empty()) {
    for (size_t n = 0; n < kDiscPerStep && !disc_.empty(); n++) {
      out->push_back(std::move(disc_.front()));
      disc_.pop_front();
    }
    step();
    return;
  }
  // 2. Werte: je Sendepaket ein Platz, reihum
  for (size_t k = 0; k < kVictronSlots; k++) {
    const size_t i = (next_ + k) % kVictronSlots;
    Slot &s = slots_[i];
    if (!s.cfg.used || s.type == nullptr || s.rev == 0)
      continue;
    if (!s.force && (s.rev == s.pub_rev || static_cast<uint32_t>(t - s.pub_ms) < publish_ms_))
      continue;
    const std::string p = num((long) i + 1) + "/";
    for (const VicValue &v : s.values) {
      char b[32];
      std::string val = "None";  // Home Assistant: Wert unbekannt
      if (v.valid && v.text != nullptr) {
        val = v.text;
      } else if (v.valid) {
        snprintf(b, sizeof(b), "%.*f", (int) v.field->decimals, v.number);
        val = b;
      }
      out->push_back({p + v.field->key, val, true});
    }
    out->push_back({p + "rssi", num(s.rssi), true});
    s.pub_rev = s.rev;
    s.pub_ms = t;
    s.force = false;
    next_ = i + 1;
    step();
    return;
  }
}

namespace {

constexpr size_t kDiscChunks = 4;

BtDevice *victron_create() { return new VictronDevice(); }
Rs485Device *victron_rs485(BtDevice *d) { return static_cast<VictronDevice *>(d); }
MqttDevice *victron_mqtt(BtDevice *d) { return static_cast<VictronDevice *>(d); }
void victron_apply_interval(BtDevice *d, long s) { static_cast<VictronDevice *>(d)->set_publish_interval_s(s); }
const BtSetting kSettings[] = {{"period", VictronDevice::kPublishS, 1, 3600, LBA_T_CFG_H_VIC_INTERVAL, victron_apply_interval}};

void victron_setup(BtDevice *d, const std::string &raw) { static_cast<VictronDevice *>(d)->set_entries(raw); }
void victron_set_node(BtDevice *d, const AdapterDiscoveryConfig &cfg) { static_cast<VictronDevice *>(d)->set_node(cfg); }

// Beim Verbinden, kDiscChunks Teile je Platz (wenig Heap je Teil): belegt = feste Entitäten anlegen, frei = alles entfernen
// (die Typ-Entitäten belegter Plätze sendet das Gerät).
void victron_discovery_part(const AdapterDiscoveryConfig &cfg, const std::string &raw, size_t part, std::vector<DiscoveryMessage> *out) {
  const size_t slot = part / kDiscChunks, chunk = part % kDiscChunks;
  VictronEntries e;
  std::string err;
  victron_entries_parse(raw, &e, &err);
  const bool used = e[slot].used;
  if (chunk == 0)
    for (const Ent &x : kFixed)
      out->push_back({disc_topic(cfg, slot, x), used ? disc_payload(cfg, slot, x, e[slot].mac, nullptr) : std::string()});
  if (used)
    return;
  const std::vector<const VicField *> all = victron_all_fields();
  for (size_t i = chunk; i < all.size(); i += kDiscChunks)
    out->push_back({disc_topic(cfg, slot, ent_of(*all[i])), std::string(), true});
}

const BtCustom kCustom = {victron_cfg_merge, victron_cfg_check, victron_cfg_show, victron_mac_list, victron_slot_of,
                          victron_setup, victron_set_node, victron_list_show,
                          static_cast<uint8_t>(kVictronSlots * kDiscChunks), victron_discovery_part};

}  // namespace

const BtDeviceDesc &victron_descriptor() {
  static const BtDeviceDesc d = [] {
    BtDeviceDesc x{};
    x.id = VictronDevice::kId;
    x.name = VictronDevice::kName;
    x.version = VictronDevice::kVersion;
    x.kind = BtKind::ADVERTISE;
    x.rs485_id = 3;  // Ca, Adresse 3
    x.rs485_of = victron_rs485;
    x.max_macs = static_cast<uint8_t>(kVictronSlots);
    x.create = victron_create;
    x.mqtt_of = victron_mqtt;
    x.settings = kSettings;
    x.n_settings = sizeof(kSettings) / sizeof(kSettings[0]);
    x.custom = &kCustom;
    return x;
  }();
  return d;
}

}  // namespace lin_bus_adapter
