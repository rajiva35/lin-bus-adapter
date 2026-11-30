// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Minimaler JSON-Objekt-Builder (nur was für HA-Discovery nötig ist). Kein cJSON, damit der Code
// auch im Host-Test ohne ESP-IDF läuft.
#include <cstdio>
#include <string>
#include <vector>

namespace lin_bus_adapter {

class Json {
 public:
  Json &s(const char *key, const std::string &value) { return raw(key, quote(value)); }
  Json &n(const char *key, double value) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%g", value);
    return raw(key, buf);
  }
  Json &b(const char *key, bool value) { return raw(key, value ? "true" : "false"); }
  Json &arr(const char *key, const std::vector<std::string> &values) {
    std::string a = "[";
    for (size_t i = 0; i < values.size(); i++)
      a += (i ? "," : "") + quote(values[i]);
    return raw(key, a + "]");
  }
  Json &obj(const char *key, const Json &o) { return raw(key, o.str()); }
  Json &raw(const char *key, const std::string &json_value) {
    if (!body_.empty())
      body_ += ",";
    body_ += quote(key) + ":" + json_value;
    return *this;
  }
  std::string str() const { return "{" + body_ + "}"; }

  static std::string quote(const std::string &in) {
    std::string out = "\"";
    for (unsigned char c : in) {
      switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
          if (c < 0x20) {
            char buf[8];
            snprintf(buf, sizeof(buf), "\\u%04x", c);
            out += buf;
          } else {
            out += (char) c;  // UTF-8 (z.B. "°C") unverändert durchreichen
          }
      }
    }
    return out + "\"";
  }

 private:
  std::string body_;
};

}  // namespace lin_bus_adapter
