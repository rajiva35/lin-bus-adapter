// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Die Teile von esphome/core/helpers.h und automation.h, die der LIN-Kern braucht.
#include <algorithm>
#include <cassert>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include "esphome/core/hal.h"

namespace esphome {

template<typename T> using optional = std::optional<T>;

// "BA.00.1F" – identisch zu ESPHome (Großbuchstaben, Punkt als Trenner).
inline std::string format_hex_pretty(const uint8_t *data, size_t length, char separator = '.') {
  std::string out;
  out.reserve(length * 3);
  static const char *hex = "0123456789ABCDEF";
  for (size_t i = 0; i < length; i++) {
    if (i > 0)
      out += separator;
    out += hex[data[i] >> 4];
    out += hex[data[i] & 0x0F];
  }
  return out;
}

inline std::string str_snprintf(const char *fmt, size_t len, ...) {
  std::string out;
  out.resize(len + 1);
  va_list args;
  va_start(args, len);
  int n = vsnprintf(&out[0], out.size(), fmt, args);
  va_end(args);
  out.resize(n < 0 ? 0 : std::min<size_t>(static_cast<size_t>(n), len));
  return out;
}

template<typename T> class Parented {
 public:
  Parented() = default;
  Parented(T *parent) : parent_(parent) {}
  T *get_parent() const { return parent_; }
  void set_parent(T *parent) { parent_ = parent; }

 protected:
  T *parent_{nullptr};
};

template<typename... X> class CallbackManager;
template<typename... Ts> class CallbackManager<void(Ts...)> {
 public:
  void add(std::function<void(Ts...)> &&callback) { this->callbacks_.push_back(std::move(callback)); }
  void call(Ts... args) {
    for (auto &cb : this->callbacks_)
      cb(args...);
  }
  size_t size() const { return this->callbacks_.size(); }

 protected:
  std::vector<std::function<void(Ts...)>> callbacks_;
};

}  // namespace esphome
