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
  Json &s(const char *key, const std::string &value) {
    begin(key);
    append_quoted(&body_, value);
    return *this;
  }
  Json &n(const char *key, double value) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%g", value);
    return raw(key, buf);
  }
  Json &b(const char *key, bool value) { return raw(key, value ? "true" : "false"); }
  Json &arr(const char *key, const std::vector<std::string> &values) {
    begin(key);
    body_ += '[';
    for (size_t i = 0; i < values.size(); i++) {
      if (i)
        body_ += ',';
      append_quoted(&body_, values[i]);
    }
    body_ += ']';
    return *this;
  }
  Json &obj(const char *key, const Json &o) {
    begin(key);
    body_ += '{';
    body_ += o.body_;
    body_ += '}';
    return *this;
  }
  Json &raw(const char *key, const std::string &json_value) {
    begin(key);
    body_ += json_value;
    return *this;
  }
  // Der Rückgabewert hat genau die nötige Kapazität (kein Anhängen an einen vollen Puffer, das die Kapazität verdoppeln würde):
  // die Discovery-Texte bleiben dauerhaft im RAM.
  std::string str() const {
    std::string r;
    r.reserve(body_.size() + 2);
    r += '{';
    r += body_;
    r += '}';
    return r;
  }

  static std::string quote(const std::string &in) {
    std::string out;
    out.reserve(in.size() + 2);
    append_quoted(&out, in);
    return out;
  }

  // Hängt in in Anführungszeichen und mit Maskierung an *out an (ohne Zwischenstrings).
  static void append_quoted(std::string *out, const std::string &in) {
    *out += '"';
    for (unsigned char c : in) {
      switch (c) {
        case '"': *out += "\\\""; break;
        case '\\': *out += "\\\\"; break;
        case '\n': *out += "\\n"; break;
        case '\r': *out += "\\r"; break;
        case '\t': *out += "\\t"; break;
        default:
          if (c < 0x20) {
            char buf[8];
            snprintf(buf, sizeof(buf), "\\u%04x", c);
            *out += buf;
          } else {
            *out += (char) c;  // UTF-8 (z.B. "°C") unverändert durchreichen
          }
      }
    }
    *out += '"';
  }

 private:
  void begin(const char *key) {
    if (!body_.empty())
      body_ += ',';
    append_quoted(&body_, key);
    body_ += ':';
  }
  std::string body_;
};

}  // namespace lin_bus_adapter
