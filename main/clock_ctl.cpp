// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "clock_ctl.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace lin_bus_adapter {

namespace {
bool all_digits(const std::string &s, size_t b, size_t n) {
  if (b + n > s.size())
    return false;
  for (size_t i = b; i < b + n; i++)
    if (s[i] < '0' || s[i] > '9')
      return false;
  return true;
}
int num2(const std::string &s, size_t b) { return (s[b] - '0') * 10 + (s[b + 1] - '0'); }
bool range_ok(const ClockHms &t) { return t.h >= 0 && t.h < 24 && t.m >= 0 && t.m < 60 && t.s >= 0 && t.s < 60; }
}  // namespace

bool clock_parse_time(const std::string &in, ClockHms *out) {
  size_t b = 0, e = in.size();
  while (b < e && (in[b] == ' ' || in[b] == '\t' || in[b] == '\r' || in[b] == '\n'))
    b++;
  while (e > b && (in[e - 1] == ' ' || in[e - 1] == '\t' || in[e - 1] == '\r' || in[e - 1] == '\n'))
    e--;
  const std::string s = in.substr(b, e - b);
  ClockHms t;
  if (s.size() == 8 && all_digits(s, 0, 2) && s[2] == ':' && all_digits(s, 3, 2) && s[5] == ':' && all_digits(s, 6, 2)) {
    t = {num2(s, 0), num2(s, 3), num2(s, 6)};
  } else if (s.size() == 5 && all_digits(s, 0, 2) && s[2] == ':' && all_digits(s, 3, 2)) {
    t = {num2(s, 0), num2(s, 3), 0};
  } else if (s.size() == 6 && all_digits(s, 0, 6)) {
    t = {num2(s, 0), num2(s, 2), num2(s, 4)};
  } else {
    return false;
  }
  if (!range_ok(t))
    return false;
  if (out)
    *out = t;
  return true;
}

bool clock_hms_from_int(int32_t v, ClockHms *out) {
  if (v < 0 || v > 235959)
    return false;
  ClockHms t{v / 10000, v / 100 % 100, v % 100};
  if (!range_ok(t))
    return false;
  if (out)
    *out = t;
  return true;
}

std::string clock_format(const ClockHms &t) {
  char b[12];
  snprintf(b, sizeof(b), "%02d:%02d:%02d", t.h, t.m, t.s);
  return b;
}

bool clock_time_valid(time_t t) {
  struct tm tmv;
  if (t < 0 || localtime_r(&t, &tmv) == nullptr)
    return false;
  return tmv.tm_year + 1900 >= CLOCK_MIN_YEAR;
}

time_t clock_target(time_t now, const ClockHms &t, time_t fallback, bool nearest) {
  const bool valid = clock_time_valid(now);
  const time_t base = valid ? now : fallback;
  struct tm lt;
  if (localtime_r(&base, &lt) == nullptr)
    return (time_t) -1;
  auto make = [&](int day_off) {
    struct tm x = lt;
    x.tm_hour = t.h;
    x.tm_min = t.m;
    x.tm_sec = t.s;
    x.tm_mday += day_off;
    x.tm_isdst = -1;
    return mktime(&x);
  };
  if (!nearest || !valid)
    return make(0);
  time_t best = make(0);
  long bestd = labs((long) (best - now));
  for (int off : {-1, 1}) {
    const time_t c = make(off);
    const long d = labs((long) (c - now));
    if (d < bestd) {
      best = c;
      bestd = d;
    }
  }
  return best;
}

time_t clock_build_time() {
  static const char *months = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char mon[4] = {0};
  int d = 1, y = 2026, hh = 0, mm = 0, ss = 0;
  sscanf(__DATE__, "%3s %d %d", mon, &d, &y);
  sscanf(__TIME__, "%d:%d:%d", &hh, &mm, &ss);
  const char *p = strstr(months, mon);
  struct tm tmv = {};
  tmv.tm_year = y - 1900;
  tmv.tm_mon = p ? (int) (p - months) / 3 : 0;
  tmv.tm_mday = d;
  tmv.tm_hour = hh;
  tmv.tm_min = mm;
  tmv.tm_sec = ss;
  tmv.tm_isdst = -1;
  return mktime(&tmv);
}

// ---------------------------------------------------------------- ClockControl
ClockControl::ClockControl(Hooks h, time_t fallback) : hooks_(std::move(h)), fallback_(fallback) {}

time_t ClockControl::now_() const { return this->hooks_.now ? this->hooks_.now() : ::time(nullptr); }

void ClockControl::set_available(bool a) {
  this->available_ = a;
  // SNTP nur sperren, solange der CP Plus die Uhr stellt
  if (this->hooks_.sntp_enable)
    this->hooks_.sntp_enable(!this->effective());
}

void ClockControl::apply_from_cp(bool on) {
  this->from_cp_ = on;
  if (this->hooks_.sntp_enable)
    this->hooks_.sntp_enable(!this->effective());
  if (this->hooks_.on_from_cp_changed)
    this->hooks_.on_from_cp_changed(on);
}

ClockResult ClockControl::set_from_cp(bool on) {
  if (!this->available_)
    return ClockResult::NOT_AVAILABLE;
  const bool old = this->from_cp_;
  this->apply_from_cp(on);
  if (this->hooks_.persist_from_cp && !this->hooks_.persist_from_cp(on)) {
    this->apply_from_cp(old);
    return ClockResult::INTERNAL;
  }
  return ClockResult::OK;
}

ClockResult ClockControl::sync_to_cp() {
  if (!this->available_)
    return ClockResult::NOT_AVAILABLE;
  if (!this->hooks_.write_cp || !this->hooks_.write_cp())
    return ClockResult::CP_NOT_READY;
  return ClockResult::OK;
}

ClockResult ClockControl::set_time(const ClockHms &t) {
  if (!this->available_)
    return ClockResult::NOT_AVAILABLE;
  if (!range_ok(t))
    return ClockResult::BAD_TIME;
  const time_t target = clock_target(this->now_(), t, this->fallback_, false);
  if (target == (time_t) -1)
    return ClockResult::INTERNAL;
  if (this->hooks_.set_system)
    this->hooks_.set_system(target);
  return this->sync_to_cp();  // die ESP-Uhr bleibt gestellt, auch wenn der CP Plus gerade nicht bereit ist
}

void ClockControl::on_cp_time(int h, int m, int s) {
  if (!this->effective())
    return;
  const ClockHms t{h, m, s};
  if (!range_ok(t))
    return;  // z. B. CP Plus ohne gültige Uhr
  const time_t now = this->now_();
  const time_t target = clock_target(now, t, this->fallback_, true);
  if (target == (time_t) -1)
    return;
  if (clock_time_valid(now) && labs((long) (target - now)) < CLOCK_CP_TOLERANCE_S)
    return;
  if (this->hooks_.set_system)
    this->hooks_.set_system(target);
}

}  // namespace lin_bus_adapter
