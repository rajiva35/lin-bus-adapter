// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "config.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "adapter_identity.h"
#include "sdkconfig.h"
#include "lba_text.h"

namespace lin_bus_adapter {

namespace {

std::string lower(std::string s) {
  for (auto &c : s)
    c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string fmt_double(double v) {
  char b[32];
  snprintf(b, sizeof(b), "%g", v);
  return b;
}

bool check_mqtt_uri(const std::string &v, std::string *err) {
  // Leerzeichen und Steuerzeichen: esp_mqtt_client_init lehnt solche URIs ab (Hardwaretest: "mqtt:// 192.168.178.56:1883").
  for (const char c : v) {
    if (static_cast<unsigned char>(c) <= ' ') {
      if (err)
        *err = LBA_T_CFG_URI_NO_SPACE;
      return false;
    }
  }
  for (const char *p : {"mqtt://", "mqtts://", "ws://", "wss://"}) {
    if (v.rfind(p, 0) == 0 && v.size() > strlen(p))
      return true;
  }
  if (err)
    *err = LBA_T_CFG_URI_SCHEME;
  return false;
}

// Standardwerte aus der Kconfig (fehlt ein Symbol, gilt der feste Rückfall).
const char *def_master_baud() {
#ifdef CONFIG_LIN_MASTER_BAUD
  static const std::string s = std::to_string(CONFIG_LIN_MASTER_BAUD);
#else
  static const std::string s = "19200";
#endif
  return s.c_str();
}
const char *def_master_stop() {
#ifdef CONFIG_LIN_MASTER_STOP_BITS
  static const std::string s = std::to_string(CONFIG_LIN_MASTER_STOP_BITS);
#else
  static const std::string s = "1";
#endif
  return s.c_str();
}
const char *def_master_checksum() {
#if defined(CONFIG_LIN_MASTER_CHECKSUM_CLASSIC)
  return "classic";
#elif defined(CONFIG_LIN_MASTER_CHECKSUM_ENHANCED_NP)
  return "enhanced-np";
#else
  return "enhanced";
#endif
}
const char *def_break_bits() {
#ifdef CONFIG_LIN_MASTER_BREAK_BITS_X10
  static const std::string s = fmt_double(CONFIG_LIN_MASTER_BREAK_BITS_X10 / 10.0);
#else
  static const std::string s = "13.5";
#endif
  return s.c_str();
}
const char *def_delim() {
#ifdef CONFIG_LIN_MASTER_DELIMITER_EXTRA_US
  static const std::string s = std::to_string(CONFIG_LIN_MASTER_DELIMITER_EXTRA_US);
#else
  static const std::string s = "0";
#endif
  return s.c_str();
}
const char *def_resp() {
#ifdef CONFIG_LIN_MASTER_RESPONSE_FACTOR_X10
  static const std::string s = fmt_double(CONFIG_LIN_MASTER_RESPONSE_FACTOR_X10 / 10.0);
#else
  static const std::string s = "1.4";
#endif
  return s.c_str();
}
const char *def_gap() {
#ifdef CONFIG_LIN_MASTER_FRAME_GAP_MS
  static const std::string s = std::to_string(CONFIG_LIN_MASTER_FRAME_GAP_MS);
#else
  static const std::string s = "0";
#endif
  return s.c_str();
}
const char *def_echo() {
#ifdef CONFIG_LIN_MASTER_TX_ECHO
  return "1";
#else
#ifdef CONFIG_LIN_MASTER_BAUD  // Kconfig der Komponente vorhanden, Echo abgewählt
  return "0";
#else
  return "1";
#endif
#endif
}
const char *def_slave_checksum() {
#ifdef CONFIG_LBA_TRUMA_LIN_CHECKSUM_V1
  return "classic";
#else
  return "enhanced-np";  // Truma-Variante (entspricht dem früheren Verhalten von "enhanced" des Truma-Kerns)
#endif
}
const char *def_observer() {
#ifdef CONFIG_LBA_TRUMA_LIN_OBSERVER_MODE
  return "1";
#else
  return "0";
#endif
}
const char *def_tz() {
#ifdef CONFIG_LBA_TIMEZONE
  return CONFIG_LBA_TIMEZONE;
#else
  return "CET-1CEST,M3.5.0,M10.5.0/3";
#endif
}

bool check_token(const std::string &v, std::string *err) {  // sichtbare ASCII-Zeichen ohne Leerzeichen (kein Zeilenumbruch im HTTP-Header)
  for (char c : v) {
    if (c < 0x21 || c > 0x7E) {
      if (err)
        *err = LBA_T_CFG_TOKEN_CHARS;
      return false;
    }
  }
  return true;
}

const char *const kOtaTokenNote = LBA_T_CFG_NOTE_TOKEN;
const char *const kWifiNote = LBA_T_CFG_NOTE_WIFI;
const char *const kMqttNote = LBA_T_CFG_NOTE_MQTT;

}  // namespace

const std::vector<CfgKey> &config_keys() {
  static const std::vector<CfgKey> keys = {
      // name, type, scope, default, min, max, choices, reboot, help, check
      {"wifi.enable", CfgType::BOOL, CFG_BOTH, "0", 0, 1, nullptr, false,
       LBA_T_CFG_H_WIFI_ENABLE, nullptr},
      {"wifi.ssid", CfgType::STR, CFG_BOTH, "", 1, 32, nullptr, false, LBA_T_CFG_H_WIFI_SSID, nullptr, kWifiNote},
      {"wifi.pass", CfgType::STR, CFG_BOTH, "", 8, 63, nullptr, false, LBA_T_CFG_H_WIFI_PASS, nullptr, kWifiNote},
      {"wifi.ssid2", CfgType::STR, CFG_BOTH, "", 1, 32, nullptr, false, LBA_T_CFG_H_WIFI_SSID2, nullptr, kWifiNote},
      {"wifi.pass2", CfgType::STR, CFG_BOTH, "", 8, 63, nullptr, false, LBA_T_CFG_H_WIFI_PASS2, nullptr, kWifiNote},
      {"mqtt.enable", CfgType::BOOL, CFG_BOTH, "1", 0, 1, nullptr, false, LBA_T_CFG_H_MQTT_ENABLE, nullptr},
      {"mqtt.uri", CfgType::STR, CFG_BOTH, "", 8, 127, nullptr, false, LBA_T_CFG_H_MQTT_URI, check_mqtt_uri, kMqttNote},
      {"mqtt.user", CfgType::STR, CFG_BOTH, "", 1, 63, nullptr, false, LBA_T_CFG_H_MQTT_USER, nullptr, kMqttNote},
      {"mqtt.pass", CfgType::STR, CFG_BOTH, "", 1, 63, nullptr, false, LBA_T_CFG_H_MQTT_PASS, nullptr, kMqttNote},
      {"ota.token", CfgType::STR, CFG_BOTH, "", 20, 255, nullptr, false,
       LBA_T_CFG_H_OTA_TOKEN,
       check_token, kOtaTokenNote, true},
      {"ota.mqtt", CfgType::BOOL, CFG_BOTH, "0", 0, 1, nullptr, true, LBA_T_CFG_H_OTA_MQTT, nullptr},
      {"id.suffix", CfgType::STR, CFG_BOTH, "", 1, 16, nullptr, true, LBA_T_CFG_H_ID_SUFFIX, check_id_suffix},
      {"clock.from_cp", CfgType::BOOL, CFG_SLAVE, "0", 0, 1, nullptr, false, LBA_T_CFG_H_CLOCK_CP, nullptr},
      {"tz", CfgType::STR, CFG_BOTH, def_tz(), 1, 63, nullptr, true, LBA_T_CFG_H_TZ, nullptr},
      {"slave.checksum", CfgType::ENUM, CFG_SLAVE, def_slave_checksum(), 0, 0, "classic|enhanced|enhanced-np", true, LBA_T_CFG_H_SLAVE_CS, nullptr},
      {"alde.tap_pin", CfgType::INT, CFG_MASTER, "-1", -1, 39, nullptr, true, LBA_T_CFG_H_ALDE_TAP_PIN, nullptr},
      {"slave.observer", CfgType::BOOL, CFG_SLAVE, def_observer(), 0, 1, nullptr, true,
       LBA_T_CFG_H_SLAVE_OBSERVER, nullptr},
      {"slave.baud", CfgType::INT, CFG_SLAVE, "9600", 1200, 20000, nullptr, true,
       LBA_T_CFG_H_SLAVE_BAUD, nullptr},
      {"slave.stop", CfgType::INT, CFG_SLAVE, "2", 1, 2, nullptr, true,
       LBA_T_CFG_H_SLAVE_STOP, nullptr},
      {"master.baud", CfgType::INT, CFG_MASTER, def_master_baud(), 1200, 20000, nullptr, false, LBA_T_CFG_H_MASTER_BAUD, nullptr},
      {"master.stop", CfgType::INT, CFG_MASTER, def_master_stop(), 1, 2, nullptr, false, LBA_T_CFG_H_MASTER_STOP, nullptr},
      {"master.checksum", CfgType::ENUM, CFG_MASTER, def_master_checksum(), 0, 0, "classic|enhanced|enhanced-np", false,
       LBA_T_CFG_H_MASTER_CS, nullptr},
      {"master.brk_bits", CfgType::FLOAT, CFG_MASTER, def_break_bits(), 10, 30, nullptr, false, LBA_T_CFG_H_MASTER_BRK, nullptr},
      {"master.delim", CfgType::INT, CFG_MASTER, def_delim(), 0, 2000, nullptr, false, LBA_T_CFG_H_MASTER_DELIM, nullptr},
      {"master.echo", CfgType::BOOL, CFG_MASTER, def_echo(), 0, 1, nullptr, false, LBA_T_CFG_H_MASTER_ECHO, nullptr},
      {"master.resp", CfgType::FLOAT, CFG_MASTER, def_resp(), 1, 10, nullptr, false, LBA_T_CFG_H_MASTER_RESP, nullptr},
      {"master.gap_ms", CfgType::INT, CFG_MASTER, def_gap(), 0, 1000, nullptr, false, LBA_T_CFG_H_MASTER_GAP, nullptr},
  };
  return keys;
}

Config::Config(const std::vector<CfgKey> &keys, ConfigStore *store) : keys_(keys), store_(store) {
  for (const auto &k : keys_) {
    value_[k.name] = k.def;
    saved_[k.name] = k.def;
  }
}

const CfgKey *Config::find(const std::string &name) const {
  for (const auto &k : keys_)
    if (name == k.name)
      return &k;
  return nullptr;
}

bool Config::validate(const CfgKey &k, const std::string &in, std::string *normalized, std::string *err) {
  auto fail = [&](const std::string &m) {
    if (err)
      *err = m;
    return false;
  };
  std::string v = in;
  switch (k.type) {
    case CfgType::STR:
      if (!v.empty() && (v.size() < k.min || v.size() > k.max))
        return fail(LBA_T_CFG_V_LEN_A + std::to_string(v.size()) + LBA_T_CFG_V_LEN_B + fmt_double(k.min) + ".." + fmt_double(k.max) + LBA_T_CFG_V_LEN_C);
      break;
    case CfgType::INT: {
      char *end = nullptr;
      if (v.empty())
        return fail(LBA_T_CFG_V_NUMBER);
      const long n = strtol(v.c_str(), &end, 10);
      if (*end != '\0')
        return fail(LBA_T_CFG_V_INTEGER);
      if (n < k.min || n > k.max)
        return fail(LBA_T_CFG_V_RANGE + fmt_double(k.min) + ".." + fmt_double(k.max));
      v = std::to_string(n);
      break;
    }
    case CfgType::FLOAT: {
      char *end = nullptr;
      if (v.empty())
        return fail(LBA_T_CFG_V_NUMBER);
      const double n = strtod(v.c_str(), &end);
      if (*end != '\0' || !std::isfinite(n))
        return fail(LBA_T_CFG_V_NUMBER);
      if (n < k.min || n > k.max)
        return fail(LBA_T_CFG_V_RANGE + fmt_double(k.min) + ".." + fmt_double(k.max));
      v = fmt_double(n);
      break;
    }
    case CfgType::BOOL: {
      const std::string l = lower(v);
      if (l == "on" || l == "1" || l == "true" || l == "an" || l == "ja")
        v = "1";
      else if (l == "off" || l == "0" || l == "false" || l == "aus" || l == "nein")
        v = "0";
      else
        return fail(LBA_T_CFG_V_ONOFF);
      break;
    }
    case CfgType::ENUM: {
      const std::string l = lower(v);
      const std::string list = std::string("|") + k.choices + "|";
      if (l.empty() || l.find('|') != std::string::npos || list.find("|" + l + "|") == std::string::npos)
        return fail(std::string(LBA_T_CFG_V_ALLOWED) + k.choices);
      v = l;
      break;
    }
  }
  if (k.check && !(v.empty() && k.type == CfgType::STR) && !k.check(v, err))
    return false;
  if (normalized)
    *normalized = v;
  return true;
}

Config::LoadReport Config::load() {
  std::lock_guard<std::recursive_mutex> lock(mu_);
  LoadReport rep;
  for (const auto &k : keys_) {
    std::string raw, norm, err;
    std::string use = k.def;
    if (store_ && store_->read(k.name, &raw)) {
      if (validate(k, raw, &norm, &err)) {
        use = norm;
      } else {
        rep.invalid++;
        rep.messages.push_back(std::string(LBA_T_CFG_LOAD_INVALID_A) + k.name + LBA_T_CFG_LOAD_INVALID_B + err + LBA_T_CFG_LOAD_INVALID_C);
      }
    }
    value_[k.name] = use;
    saved_[k.name] = use;
  }
  std::string ver;
  if (store_ && store_->read(kVersionKey, &ver)) {
    char *end = nullptr;
    const unsigned long v = strtoul(ver.c_str(), &end, 10);
    if (*end == '\0' && v > kSchemaVersion) {
      rep.newer_schema = true;
      rep.messages.push_back(LBA_T_CFG_LOAD_NEWER_A + ver + LBA_T_CFG_LOAD_NEWER_B);
    }
  }
  return rep;
}

std::string Config::get(const std::string &name) const {
  std::lock_guard<std::recursive_mutex> lock(mu_);
  auto it = value_.find(name);
  return it == value_.end() ? std::string() : it->second;
}

long Config::get_int(const std::string &name) const { return strtol(get(name).c_str(), nullptr, 10); }
double Config::get_float(const std::string &name) const { return strtod(get(name).c_str(), nullptr); }
bool Config::get_bool(const std::string &name) const { return get(name) == "1"; }

bool Config::set(const std::string &name, const std::string &value, std::string *err, std::string *normalized, std::string *note) {
  std::lock_guard<std::recursive_mutex> lock(mu_);
  const CfgKey *k = find(name);
  if (!k) {
    if (err)
      *err = LBA_T_CFG_UNKNOWN_KEY;
    return false;
  }
  std::string norm, merged;
  if (k->merge != nullptr && !k->merge(value_[name], value, &merged, err))
    return false;
  if (!validate(*k, k->merge != nullptr ? merged : value, &norm, err))
    return false;
  for (const auto &g : guards_)
    if (g && !g(name, norm, err))
      return false;
  value_[name] = norm;
  if (normalized)
    *normalized = norm;
  for (const auto &h : after_set_) {
    if (!h)
      continue;
    const std::string n = h(name, norm);
    if (note && !n.empty())
      *note += (note->empty() ? "" : "\n") + n;
  }
  return true;
}

bool Config::reset(const std::string &name, std::string *err) {
  std::lock_guard<std::recursive_mutex> lock(mu_);
  if (name.empty()) {
    for (const auto &k : keys_)
      value_[k.name] = k.def;
    for (const auto &h : after_reset_)
      h(name);
    return true;
  }
  const CfgKey *k = find(name);
  if (!k) {
    if (err)
      *err = LBA_T_CFG_UNKNOWN_KEY;
    return false;
  }
  value_[name] = k->def;
  for (const auto &h : after_reset_)
    h(name);
  return true;
}

bool Config::is_default(const std::string &name) const {
  std::lock_guard<std::recursive_mutex> lock(mu_);
  const CfgKey *k = find(name);
  return k && get(name) == k->def;
}

bool Config::dirty(const std::string &name) const {
  std::lock_guard<std::recursive_mutex> lock(mu_);
  return dirty_nolock_(name);
}

bool Config::dirty_nolock_(const std::string &name) const {
  auto a = value_.find(name), b = saved_.find(name);
  return a != value_.end() && b != saved_.end() && a->second != b->second;
}

bool Config::any_dirty() const {
  std::lock_guard<std::recursive_mutex> lock(mu_);
  for (const auto &k : keys_)
    if (dirty(k.name))
      return true;
  return false;
}

bool Config::save(std::string *err) {
  std::lock_guard<std::recursive_mutex> lock(mu_);
  if (!store_) {
    if (err)
      *err = LBA_T_CFG_NO_MEMORY;
    return false;
  }
  bool ok = true;
  bool wrote = false;
  for (const auto &k : keys_) {
    if (!dirty(k.name))
      continue;
    const std::string &v = value_[k.name];
    const bool done = (v == k.def) ? store_->remove(k.name) : store_->write(k.name, v);
    if (done) {
      saved_[k.name] = v;
      wrote = true;
    } else {
      ok = false;
      if (err)
        *err = std::string(LBA_T_CFG_SAVE_KEY_A) + k.name + LBA_T_CFG_SAVE_KEY_B;
    }
  }
  if (wrote && !store_->write(kVersionKey, std::to_string(kSchemaVersion))) {
    ok = false;
    if (err)
      *err = LBA_T_CFG_SAVE_SCHEMA;
  }
  return ok;
}

bool Config::save_key(const std::string &name, std::string *err) {
  std::lock_guard<std::recursive_mutex> lock(mu_);
  const CfgKey *k = find(name);
  if (!k) {
    if (err)
      *err = LBA_T_CFG_UNKNOWN_KEY;
    return false;
  }
  if (!store_) {
    if (err)
      *err = LBA_T_CFG_NO_MEMORY;
    return false;
  }
  if (!dirty_nolock_(name))
    return true;
  const std::string &v = value_[name];
  if (!((v == k->def) ? store_->remove(name) : store_->write(name, v))) {
    if (err)
      *err = std::string(LBA_T_CFG_SAVE_KEY_A) + name + LBA_T_CFG_SAVE_KEY_B;
    return false;
  }
  saved_[name] = v;
  if (!store_->write(kVersionKey, std::to_string(kSchemaVersion))) {
    if (err)
      *err = LBA_T_CFG_SAVE_SCHEMA;
    return false;
  }
  return true;
}

void Config::set_guard(SetGuard g) {
  std::lock_guard<std::recursive_mutex> lock(mu_);
  guards_.clear();
  if (g)
    guards_.push_back(std::move(g));
}

void Config::add_after_set(AfterSetHook h) {
  std::lock_guard<std::recursive_mutex> lock(mu_);
  if (h)
    after_set_.push_back(std::move(h));
}

void Config::add_after_reset(std::function<void(const std::string &)> h) {
  std::lock_guard<std::recursive_mutex> lock(mu_);
  if (h)
    after_reset_.push_back(std::move(h));
}

void Config::add_guard(SetGuard g) {
  std::lock_guard<std::recursive_mutex> lock(mu_);
  if (g)
    guards_.push_back(std::move(g));
}

}  // namespace lin_bus_adapter
