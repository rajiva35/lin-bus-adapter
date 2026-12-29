// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "gas_sensor.h"

#include <cctype>
#include <cstdio>

#include "json.h"
#include "lba_text.h"

namespace lin_bus_adapter {

const GasType kGasMopeka = {"mopeka", "Mopeka Pro", "Mopeka", "Mopeka", 5, gas_decode_mopeka_pro, true, "11kg", LBA_T_GAS_FORMAT_MOPEKA};
const GasType kGasMopekaStd = {"mopeka_std", "Mopeka Standard", "Mopeka Std", "Mopeka", 6, gas_decode_mopeka_std, true, "11kg", LBA_T_GAS_FORMAT_MOPEKA_STD};
const GasType kGasDimes = {"dimes", "Rotarex DIMES", "DIMES", "Rotarex", 4, gas_decode_dimes, false, "camping_cylinder", LBA_T_GAS_FORMAT_DIMES, true};
const GasType kGasTrumaLc = {"truma_lc", "Truma LevelControl", "LevelControl", "Truma", 9, nullptr, false, "", LBA_T_GAS_FORMAT_LC, false, true};
const GasType kGasSenso4s = {"senso4s", "Senso4s", "Senso4s", "Senso4s", 7, gas_decode_senso4s, false, "", LBA_T_GAS_FORMAT_SENSO4S};

namespace {

std::string trim(const std::string &s) {
  const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
  return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// Ganze Zahl ohne Vorzeichen, höchstens 4 Stellen
bool number(const std::string &s, int *out) {
  if (s.empty() || s.size() > 4)
    return false;
  int v = 0;
  for (char c : s) {
    if (!isdigit(static_cast<unsigned char>(c)))
      return false;
    v = v * 10 + (c - '0');
  }
  *out = v;
  return true;
}

bool one_mac(const std::string &s, BtAddr *out) { return bt_addr_parse(trim(s), out); }

void put16(std::vector<uint8_t> *o, uint16_t v) {
  o->push_back(static_cast<uint8_t>(v >> 8));
  o->push_back(static_cast<uint8_t>(v));
}

std::string dec1(long v10) {
  char b[24];
  snprintf(b, sizeof(b), "%s%ld.%ld", v10 < 0 ? "-" : "", (v10 < 0 ? -v10 : v10) / 10, (v10 < 0 ? -v10 : v10) % 10);
  return b;
}

}  // namespace

bool gas_bottle_parse(const GasType &t, const std::string &s, GasBottle *out) {
  GasBottle b;
  if (t.tank) {
    for (int i = 0; i <= static_cast<int>(DimesTank::TANK); i++)
      if (s == dimes_tank_name(static_cast<DimesTank>(i))) {
        b.tank = static_cast<DimesTank>(i);
        *out = b;
        return true;
      }
    return false;
  }
  if (s.size() > 2 && s.compare(s.size() - 2, 2, "kg") == 0) {
    if (!number(s.substr(0, s.size() - 2), &b.mass_kg))
      return false;
    if (t.height) {  // nur Flaschen mit bekannten Höhen (Europa)
      b.empty_mm = 38;
      b.full_mm = b.mass_kg == 6 ? 336 : b.mass_kg == 11 ? 366 : b.mass_kg == 14 ? 467 : 0;
      if (b.full_mm == 0)
        return false;
    } else if (b.mass_kg < 1 || b.mass_kg > 50) {
      return false;
    }
  } else if (t.height) {
    const size_t dash = s.find('-');
    if (dash == std::string::npos || !number(s.substr(0, dash), &b.empty_mm) || !number(s.substr(dash + 1), &b.full_mm) || b.full_mm <= b.empty_mm ||
        b.full_mm > 2000)
      return false;
  } else if (!s.empty()) {
    return false;
  }
  *out = b;
  return true;
}

bool gas_entries_parse(const GasType &t, const std::string &raw, GasEntries *out, std::string *err) {
  auto fail = [&](const char *m) {
    if (err != nullptr)
      *err = m;
    return false;
  };
  *out = GasEntries();
  size_t slot = 0, pos = 0;
  while (pos <= raw.size() && !raw.empty()) {
    size_t end = raw.find(',', pos);
    if (end == std::string::npos)
      end = raw.size();
    const std::string item = trim(raw.substr(pos, end - pos));
    if (!item.empty()) {
      if (slot >= kGasSlots)
        return fail(LBA_T_GAS_FULL);
      const size_t eq = item.find('=');
      GasEntry e;
      GasBottle b;
      if (!one_mac(item.substr(0, eq), &e.mac))
        return fail(t.cfg_error);
      e.bottle = eq == std::string::npos ? std::string() : item.substr(eq + 1);
      if (!gas_bottle_parse(t, e.bottle, &b) && !((t.height || t.tank) && e.bottle.empty()))
        return fail(t.cfg_error);
      if ((t.height || t.tank) && e.bottle.empty())
        e.bottle = t.default_bottle;
      for (const GasEntry &o : *out)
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

namespace {

std::string entries_format(const GasEntries &e) {
  size_t last = 0;
  for (size_t i = 0; i < e.size(); i++)
    if (e[i].used)
      last = i + 1;
  std::string s;
  for (size_t i = 0; i < last; i++) {
    if (i != 0)
      s += ",";
    if (e[i].used)
      s += bt_addr_str(e[i].mac) + (e[i].bottle.empty() ? std::string() : "=" + e[i].bottle);
  }
  return s;
}

std::string mac_list_of(const GasType &t, const std::string &raw) {
  GasEntries e;
  std::string s;
  if (gas_entries_parse(t, raw, &e, nullptr))
    for (const GasEntry &x : e)
      if (x.used)
        s += (s.empty() ? "" : ",") + bt_addr_str(x.mac);
  return s;
}

int slot_of(const GasType &t, const std::string &raw, const BtAddr &mac) {
  GasEntries e;
  gas_entries_parse(t, raw, &e, nullptr);
  for (size_t i = 0; i < e.size(); i++)
    if (e[i].used && e[i].mac == mac)
      return static_cast<int>(i) + 1;
  return 0;
}

std::string list_show(const GasType &t, const std::string &raw) {
  GasEntries e;
  if (!gas_entries_parse(t, raw, &e, nullptr))
    return " " + raw;
  std::string s;
  for (size_t i = 0; i < e.size(); i++)
    if (e[i].used)
      s += "\n    " + std::to_string(i + 1) + ": " + bt_addr_str(e[i].mac) + (e[i].bottle.empty() ? std::string() : " " + e[i].bottle);
  return s;
}

}  // namespace

bool gas_cfg_merge(const GasType &t, const std::string &current, const std::string &input, std::string *out, std::string *err) {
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
  const size_t sp = in.find_first_of(" \t");
  BtAddr mac;
  if (!one_mac(in.substr(0, sp), &mac))
    return fail(t.cfg_error);
  const std::string arg = sp == std::string::npos ? std::string() : trim(in.substr(sp));
  GasEntries e;
  if (!gas_entries_parse(t, current, &e, err))
    return false;
  size_t at = kGasSlots, free_slot = kGasSlots;
  for (size_t i = 0; i < kGasSlots; i++) {
    if (e[i].used && e[i].mac == mac)
      at = i;
    else if (!e[i].used && free_slot == kGasSlots)
      free_slot = i;
  }
  if (arg == "off") {
    if (at == kGasSlots)
      return fail(LBA_T_GAS_UNKNOWN);
    e[at] = GasEntry();
  } else {
    GasBottle b;
    if (!arg.empty() && !gas_bottle_parse(t, arg, &b))
      return fail(t.cfg_error);
    if (at == kGasSlots) {
      if (free_slot == kGasSlots)
        return fail(LBA_T_GAS_FULL);
      at = free_slot;
      e[at].used = true;
      e[at].mac = mac;
      e[at].bottle = t.default_bottle;
    }
    if (!arg.empty())
      e[at].bottle = arg;
  }
  *out = entries_format(e);
  return true;
}

void GasDevice::set_entries(const std::string &raw) {
  std::lock_guard<std::mutex> l(mu_);
  GasEntries e;
  gas_entries_parse(type_, raw, &e, nullptr);
  for (size_t i = 0; i < kGasSlots; i++) {
    slots_[i] = Slot();
    slots_[i].cfg = e[i];
    if (e[i].used) {
      gas_bottle_parse(type_, e[i].bottle, &slots_[i].bottle);
      live_[i].start(now(), stale_ms_);
    }
  }
}

void GasDevice::configure(const std::vector<BtAddr> &, std::function<uint32_t()> now_ms) {
  std::lock_guard<std::mutex> l(mu_);
  now_ = std::move(now_ms);
}

void GasDevice::on_advert(const BtAdvert &a) {
  std::lock_guard<std::mutex> l(mu_);
  for (size_t i = 0; i < kGasSlots; i++) {
    Slot &s = slots_[i];
    if (!s.cfg.used || !(s.cfg.mac == a.addr))
      continue;
    GasReading r;
    if (!type_.decode(a.data, a.addr, propane_, &r))
      return;  // anderes Paket desselben Sensors (z. B. Scan-Antwort mit Namen): kein Lebenszeichen
    if (type_.height)
      r.level_pm = gas_level_from_height(r.height_mm, s.bottle.empty_mm, s.bottle.full_mm);
    if (type_.tank)
      r.level_pm = static_cast<int16_t>(dimes_level(r.raw_level, europe_, s.bottle.tank) * 10);
    if (s.valid) {  // ohne neuen Messwert bleibt der letzte stehen; status sagt, warum
      if (r.level_pm < 0)
        r.level_pm = s.rec.level_pm;
      if (r.height_mm < 0)
        r.height_mm = s.rec.height_mm;
    }
    s.rec = r;
    s.valid = true;
    s.rssi = a.rssi;
    s.seen_ms = now();
    s.rev++;
    live_[i].seen(s.seen_ms);
  }
}

int GasDevice::slot_of_mac(const BtAddr &mac) const {
  std::lock_guard<std::mutex> l(mu_);
  for (size_t i = 0; i < kGasSlots; i++)
    if (slots_[i].cfg.used && slots_[i].cfg.mac == mac)
      return static_cast<int>(i);
  return -1;
}

void GasDevice::set_rssi(size_t slot, int8_t rssi) {
  std::lock_guard<std::mutex> l(mu_);
  slots_[slot].rssi = rssi;
}

long GasDevice::slot_mass_dg(size_t slot) const {
  std::lock_guard<std::mutex> l(mu_);
  return mass_dg(slots_[slot]);
}

void GasDevice::store(size_t slot, GasReading r) {
  std::lock_guard<std::mutex> l(mu_);
  Slot &s = slots_[slot];
  s.rec = r;
  s.valid = true;
  s.seen_ms = now();
  s.rev++;
  live_[slot].seen(s.seen_ms);
}

void GasDevice::set_stale_ms(uint32_t ms) {
  std::lock_guard<std::mutex> l(mu_);
  stale_ms_ = ms;
  for (size_t i = 0; i < kGasSlots; i++)
    if (slots_[i].cfg.used)
      live_[i].start(now(), stale_ms_);
}

long GasDevice::mass_dg(const Slot &s) {
  if (s.bottle.mass_kg == 0)
    return s.rec.mass_dg;  // vom Sensor gemeldet oder unbekannt
  if (s.rec.level_pm < 0)
    return -1;
  return (static_cast<long>(s.rec.level_pm) * s.bottle.mass_kg + 50) / 100;
}

bool GasDevice::bus_fault() const {
  std::lock_guard<std::mutex> l(mu_);
  const uint32_t t = now();
  for (size_t i = 0; i < kGasSlots; i++)
    if (slots_[i].cfg.used && live_[i].fault(t))
      return true;
  return false;
}

bool GasDevice::rs485_online() const {
  std::lock_guard<std::mutex> l(mu_);
  const uint32_t t = now();
  for (size_t i = 0; i < kGasSlots; i++)
    if (slots_[i].valid && !live_[i].fault(t))
      return true;
  return false;
}

uint8_t GasDevice::rs485_read_bytes(uint8_t fn, std::vector<uint8_t> *out) {
  if (fn < kFnBase)
    return rs485_dev::UNKNOWN_FUNCTION;
  const size_t i = static_cast<size_t>(fn - kFnBase) / kFnPerSlot;
  const uint8_t field = static_cast<uint8_t>((fn - kFnBase) % kFnPerSlot);
  if (i >= kGasSlots || field >= kFieldCount)
    return rs485_dev::UNKNOWN_FUNCTION;
  std::lock_guard<std::mutex> l(mu_);
  const Slot &s = slots_[i];
  if (!s.cfg.used)
    return rs485_dev::UNKNOWN_FUNCTION;
  if (!s.valid)
    return rs485_dev::OFFLINE;
  const GasReading &r = s.rec;
  const uint32_t age_s = static_cast<uint32_t>(now() - s.seen_ms) / 1000u;
  const long mass = mass_dg(s);
  const uint16_t level = r.level_pm < 0 ? 0xFFFF : static_cast<uint16_t>(r.level_pm);
  const uint16_t kg = mass < 0 ? 0xFFFF : static_cast<uint16_t>(mass);
  const uint8_t batt = r.batt_pct < 0 ? 0xFF : static_cast<uint8_t>(r.batt_pct);
  const uint16_t temp = r.temp_c10 == kGasNoTemp ? 0x8000 : static_cast<uint16_t>(r.temp_c10);
  const uint16_t age = age_s > 65534u ? 65534u : static_cast<uint16_t>(age_s);
  const uint8_t status = static_cast<uint8_t>(r.status);
  const uint8_t quality = r.quality < 0 ? 0xFF : static_cast<uint8_t>(r.quality);
  const uint16_t height = r.height_mm < 0 ? 0xFFFF : static_cast<uint16_t>(r.height_mm);
  std::vector<uint8_t> o;
  switch (field) {
    case F_ALL:
      put16(&o, level);
      put16(&o, kg);
      o.push_back(batt);
      put16(&o, temp);
      o.push_back(static_cast<uint8_t>(s.rssi));
      put16(&o, age);
      o.push_back(status);
      o.push_back(quality);
      put16(&o, height);
      break;
    case F_LEVEL: put16(&o, level); break;
    case F_MASS: put16(&o, kg); break;
    case F_BATT: o.push_back(batt); break;
    case F_TEMP: put16(&o, temp); break;
    case F_RSSI: o.push_back(static_cast<uint8_t>(s.rssi)); break;
    case F_AGE: put16(&o, age); break;
    case F_STATUS: o.push_back(status); break;
    case F_QUALITY: o.push_back(quality); break;
    case F_HEIGHT: put16(&o, height); break;
    case F_RAW: o.push_back(r.raw_level < 0 ? 0xFF : static_cast<uint8_t>(r.raw_level)); break;
    default: return rs485_dev::UNKNOWN_FUNCTION;
  }
  *out = std::move(o);
  return rs485_dev::OK;
}

void GasDevice::collect(bool full, std::vector<MqttOut> *out) {
  std::lock_guard<std::mutex> l(mu_);
  if (full)  // alle Plätze vormerken; je Aufruf wird nur einer ausgegeben
    for (Slot &x : slots_) {
      x.force = true;
      x.last_fault = -1;
    }
  const uint32_t t = now();
  for (size_t i = 0; i < kGasSlots; i++) {
    Slot &s = slots_[i];
    if (!s.cfg.used)
      continue;
    const std::string p = std::to_string(i + 1) + "/";
    const int f = live_[i].fault(t) ? 1 : 0;
    if (f != s.last_fault) {
      out->push_back({p + "bus_fault", f ? "ON" : "OFF", true});
      s.last_fault = f;
    }
  }
  for (size_t k = 0; k < kGasSlots; k++) {
    const size_t i = (next_ + k) % kGasSlots;
    Slot &s = slots_[i];
    if (!s.cfg.used)
      continue;
    const std::string p = std::to_string(i + 1) + "/";
    if (!s.valid)
      continue;
    if (!s.force && (s.rev == s.pub_rev || (s.pub_any && static_cast<uint32_t>(t - s.pub_ms) < publish_ms_)))
      continue;
    const GasReading &r = s.rec;
    if (r.level_pm >= 0)
      out->push_back({p + "level", dec1(r.level_pm), true});
    const long mass = mass_dg(s);
    if (mass >= 0)
      out->push_back({p + "gas_mass", dec1(mass), true});
    if (r.batt_pct >= 0)
      out->push_back({p + "battery", std::to_string(r.batt_pct), true});
    if (r.temp_c10 != kGasNoTemp)
      out->push_back({p + "temperature", dec1(r.temp_c10), true});
    if (r.height_mm >= 0)
      out->push_back({p + "height", std::to_string(r.height_mm), true});
    if (r.quality >= 0)
      out->push_back({p + "quality", std::to_string(r.quality), true});
    if (r.raw_level >= 0)
      out->push_back({p + "raw_level", std::to_string(r.raw_level), true});
    out->push_back({p + "status", gas_status_name(r.status), true});
    out->push_back({p + "rssi", std::to_string(s.rssi), true});
    s.pub_rev = s.rev;
    s.pub_ms = t;
    s.pub_any = true;
    s.force = false;
    next_ = i + 1;
    return;
  }
}

namespace {

struct Entity {
  const char *object, *name, *topic, *device_class, *unit;
  uint8_t flags;
};
constexpr size_t kGasDiscPerChunk = 4, kGasDiscChunks = 3;
constexpr uint8_t kDiag = 1, kHeight = 2, kBinary = 4, kText = 8, kMass = 16, kTank = 32, kTempQ = 64;
const Entity kEntities[] = {
    {"level", "Gas level", "level", nullptr, "%", 0},
    {"gas_mass", "Gas remaining", "gas_mass", "weight", "kg", kMass},
    {"temperature", "Temperature", "temperature", "temperature", "°C", kTempQ},
    {"height", "Liquid height", "height", "distance", "mm", kHeight | kDiag},
    {"quality", "Read quality", "quality", nullptr, nullptr, kTempQ | kDiag},
    {"raw_level", "Raw level", "raw_level", nullptr, "%", kTank | kDiag},
    {"status", "Status", "status", nullptr, nullptr, kText | kDiag},
    {"battery", "Battery", "battery", "battery", "%", kDiag},
    {"rssi", "Signal strength", "rssi", "signal_strength", "dBm", kDiag},
    {"bus_fault", "Bus fault", "bus_fault", "problem", nullptr, kBinary | kDiag},
};

static_assert(sizeof(kEntities) / sizeof(kEntities[0]) <= 12, "kGasDiscChunks anpassen");

// Ein Platz je Aufruf, davon der Ausschnitt nach cfg.in_part. Belegt: passende Entitäten anlegen; frei oder unpassend: entfernen, aber nur früher Gesendetes.
void gas_discovery(const GasType &t, const AdapterDiscoveryConfig &cfg, const std::string &raw, size_t slot, std::vector<DiscoveryMessage> *out) {
  GasEntries e;
  gas_entries_parse(t, raw, &e, nullptr);
  const GasEntry &x = e[slot];
  const std::string num = std::to_string(slot + 1);
  const std::string node = cfg.node_id + "_" + t.id + "_" + num;
  const std::string root = cfg.base_topic + "/bt/" + t.id + "/" + num;
  GasBottle bottle;
  gas_bottle_parse(t, x.bottle, &bottle);
  size_t index = 0;
  for (const Entity &en : kEntities) {
    if (!cfg.in_part(index++))
      continue;
    const bool binary = en.flags & kBinary;
    DiscoveryMessage m;
    m.topic = cfg.discovery_prefix + "/" + (binary ? "binary_sensor" : "sensor") + "/" + node + "/" + en.object + "/config";
    const bool wanted = x.used && !((en.flags & kTank) && !t.tank) && !((en.flags & kHeight) && !t.height) && !((en.flags & kMass) && bottle.mass_kg == 0 && !t.linked) && !((en.flags & kTempQ) && !t.height && !t.linked);
    if (!wanted) {
      m.only_known = true;
    } else {
      char suffix[8];
      snprintf(suffix, sizeof(suffix), "%02X%02X", x.mac.b[4], x.mac.b[5]);
      Json j;
      j.s("name", en.name).s("unique_id", node + "_" + en.object);
      Json av;
      av.s("topic", cfg.base_topic + "/status").s("payload_available", "online").s("payload_not_available", "offline");
      j.raw("availability", "[" + av.str() + "]");
      j.s("state_topic", root + "/" + en.topic);
      if (en.device_class != nullptr)
        j.s("device_class", en.device_class);
      if (binary) {
        j.s("payload_on", "ON").s("payload_off", "OFF");
      } else if (!(en.flags & kText)) {
        if (en.unit != nullptr)
          j.s("unit_of_measurement", en.unit);
        j.s("state_class", "measurement");
        j.n("expire_after", static_cast<long>(t.linked ? 3 * 3600 + 120 : GasDevice::kStaleMs / 1000));  // LevelControl misst selten
      }
      if (en.flags & kDiag)
        j.s("entity_category", "diagnostic");
      Json dev;
      dev.arr("identifiers", {node});
      dev.raw("connections", "[[\"bluetooth\",\"" + bt_addr_str(x.mac) + "\"]]");
      dev.s("name", std::string(t.ha_name) + " " + suffix).s("manufacturer", t.manufacturer).s("model", t.name);
      dev.s("sw_version", GasDevice::kVersion).s("via_device", cfg.node_id);
      j.obj("device", dev);
      m.payload = j.str();
    }
    out->push_back(std::move(m));
  }
}

// Die Funktionszeiger von BtCustom und BtDeviceDesc haben keinen Kontext: je Typ eine Ausprägung.
template<const GasType *T> struct Glue {
  static bool merge(const std::string &c, const std::string &in, std::string *o, std::string *e) { return gas_cfg_merge(*T, c, in, o, e); }
  static bool check(const std::string &v, std::string *err) {
    GasEntries e;
    return gas_entries_parse(*T, v, &e, err);
  }
  static std::string show(const std::string &raw) { return raw; }  // keine Geheimnisse
  static std::string macs(const std::string &raw) { return mac_list_of(*T, raw); }
  static int slot(const std::string &raw, const BtAddr &mac) { return slot_of(*T, raw, mac); }
  static void setup(BtDevice *d, const std::string &raw) { static_cast<GasDevice *>(d)->set_entries(raw); }
  static void set_node(BtDevice *, const AdapterDiscoveryConfig &) {}
  static std::string list(const std::string &raw, const BtDevice *) { return list_show(*T, raw); }
  static void discovery(const AdapterDiscoveryConfig &cfg, const std::string &raw, size_t part, std::vector<DiscoveryMessage> *out) {
    AdapterDiscoveryConfig c = cfg;  // je Platz mehrere kleine Teile: weniger Text zugleich im RAM
    c.part_first = (part % kGasDiscChunks) * kGasDiscPerChunk;
    c.part_count = kGasDiscPerChunk;
    gas_discovery(*T, c, raw, part / kGasDiscChunks, out);
  }
  static BtDevice *create() { return new GasDevice(*T); }
  static MqttDevice *mqtt(BtDevice *d) { return static_cast<GasDevice *>(d); }
  static Rs485Device *rs485(BtDevice *d) { return static_cast<GasDevice *>(d); }
  static BtDeviceDesc desc(const BtSetting *settings, size_t n, const char *mac_help) {
    static const BtCustom custom = {merge,    check, show, macs, slot, setup, set_node, list, static_cast<uint8_t>(kGasSlots * kGasDiscChunks), discovery,
                                    mac_help};
    BtDeviceDesc x{};
    x.id = T->id;
    x.name = T->name;
    x.version = GasDevice::kVersion;
    x.kind = BtKind::ADVERTISE;
    x.max_macs = static_cast<uint8_t>(kGasSlots);
    x.rs485_id = T->rs485_id;
    x.writable = false;
    x.create = create;
    x.mqtt_of = mqtt;
    x.rs485_of = rs485;
    x.settings = settings;
    x.n_settings = n;
    x.custom = &custom;
    return x;
  }
};

// Schlüssel "<id>.<Kürzel>", höchstens 15 Zeichen (NVS): bei "mopeka_std." bleiben vier.
void apply_pub(BtDevice *d, long s) { static_cast<GasDevice *>(d)->set_publish_interval_s(s); }
void apply_lpg(BtDevice *d, long v) { static_cast<GasDevice *>(d)->set_propane(v); }
void apply_eu(BtDevice *d, long v) { static_cast<GasDevice *>(d)->set_europe(v != 0); }
const BtSetting kPubEu[] = {{"pub", GasDevice::kPublishMs / 1000, 1, 3600, LBA_T_CFG_H_GAS_PUB, apply_pub},
                            {"eu", 1, 0, 1, LBA_T_CFG_H_DIMES_EU, apply_eu}};
const BtSetting kPub[] = {{"pub", GasDevice::kPublishMs / 1000, 1, 3600, LBA_T_CFG_H_GAS_PUB, apply_pub}};
const BtSetting kPubLpg[] = {{"pub", GasDevice::kPublishMs / 1000, 1, 3600, LBA_T_CFG_H_GAS_PUB, apply_pub},
                             {"lpg", 100, 0, 100, LBA_T_CFG_H_GAS_LPG, apply_lpg}};

}  // namespace

BtDeviceDesc gas_truma_lc_base_desc(const BtSetting *settings, size_t n, const char *mac_help) { return Glue<&kGasTrumaLc>::desc(settings, n, mac_help); }

const BtDeviceDesc &dimes_descriptor() {
  static const BtDeviceDesc d = Glue<&kGasDimes>::desc(kPubEu, 2, LBA_T_CFG_H_GAS_MAC_DIMES);
  return d;
}
const BtDeviceDesc &mopeka_descriptor() {
  static const BtDeviceDesc d = Glue<&kGasMopeka>::desc(kPub, 1, LBA_T_CFG_H_GAS_MAC_MOPEKA);
  return d;
}
const BtDeviceDesc &mopeka_std_descriptor() {
  static const BtDeviceDesc d = Glue<&kGasMopekaStd>::desc(kPubLpg, 2, LBA_T_CFG_H_GAS_MAC_MOPEKA);
  return d;
}
const BtDeviceDesc &senso4s_descriptor() {
  static const BtDeviceDesc d = Glue<&kGasSenso4s>::desc(kPub, 1, LBA_T_CFG_H_GAS_MAC_SENSO4S);
  return d;
}

}  // namespace lin_bus_adapter
