// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Ersatz für esphome::time::RealTimeClock: lokale Zeit aus der System-Uhr (SNTP + TZ aus main/).
#include <cstdint>
#include <ctime>

namespace esphome {
namespace time {

struct ESPTime {
  uint8_t second{0};
  uint8_t minute{0};
  uint8_t hour{0};
  uint8_t day_of_week{1};
  uint8_t day_of_month{1};
  uint16_t day_of_year{1};
  uint8_t month{1};
  uint16_t year{0};
  bool is_dst{false};
  time_t timestamp{-1};
  // Wie in ESPHome: erst nach einer Synchronisation (Jahr >= 2019) gültig.
  bool is_valid() const { return this->year >= 2019; }
};

class RealTimeClock {
 public:
  virtual ~RealTimeClock() = default;
  virtual ESPTime now() {
    ESPTime t;
    time_t ts = ::time(nullptr);
    struct tm tmv;
    if (localtime_r(&ts, &tmv) == nullptr)
      return t;
    t.second = tmv.tm_sec;
    t.minute = tmv.tm_min;
    t.hour = tmv.tm_hour;
    t.day_of_week = tmv.tm_wday + 1;
    t.day_of_month = tmv.tm_mday;
    t.day_of_year = tmv.tm_yday + 1;
    t.month = tmv.tm_mon + 1;
    t.year = tmv.tm_year + 1900;
    t.is_dst = tmv.tm_isdst > 0;
    t.timestamp = ts;
    return t;
  }
};

}  // namespace time
}  // namespace esphome
