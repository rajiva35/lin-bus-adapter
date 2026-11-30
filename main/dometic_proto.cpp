// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "dometic_proto.h"

#include <cstdio>
#include <strings.h>

#include "json.h"

namespace lin_bus_adapter {
namespace dometic {

bool operator==(const Status &a, const Status &b) {
  return a.power_on == b.power_on && a.source == b.source && a.mode == b.mode && a.step == b.step && a.compressor_on == b.compressor_on &&
         a.condenser_fan_on == b.condenser_fan_on && a.door_open == b.door_open && a.fan1_present == b.fan1_present &&
         a.fan2_present == b.fan2_present && a.error_code == b.error_code && a.page == b.page && a.lock == b.lock && a.sync == b.sync &&
         a.c_mode == b.c_mode;
}

Status decode_status(const uint8_t d[8]) {
  Status s;
  s.source = (Source) (d[0] & 0x03);
  s.mode = (Mode) ((d[0] >> 3) & 0x03);
  s.compressor_on = (d[0] & 0x40) != 0;
  s.step = step_valid(d[1]) ? d[1] : 0;
  s.condenser_fan_on = (d[2] & 0x02) != 0;
  s.door_open = (d[2] & 0x20) != 0;
  s.fan1_present = (d[3] & 0x04) != 0;
  s.fan2_present = (d[3] & 0x08) != 0;
  s.error_code = d[6] & 0x7F;
  s.page = d[7] & 0x03;
  s.lock = (d[7] & 0x04) != 0;
  s.sync = (d[7] & 0x08) != 0;
  s.c_mode = (d[7] & 0x10) != 0;
  s.power_on = (d[7] & 0x80) != 0;
  return s;
}

void Want::merge(const Want &o) {
  if (o.has_power) {
    has_power = true;
    power = o.power;
  }
  if (o.has_mode) {
    has_mode = true;
    mode = o.mode;
  }
  if (o.has_step) {
    has_step = true;
    step = o.step;
  }
}

Target make_target(const Status &cur, const Want &w) {
  Target t;
  t.power_on = w.has_power ? w.power : cur.power_on;
  t.mode = w.has_mode ? w.mode : cur.mode;
  t.step = w.has_step ? w.step : (step_valid(cur.step) ? cur.step : 1);
  return t;
}

void build_control(const Status &cur, const Target &t, bool sync, uint8_t out[8]) {
  out[0] = (uint8_t) (0x20 | ((uint8_t) t.mode << 3) | ((uint8_t) cur.source & 0x03));
  out[1] = t.step;
  out[2] = 0x80;
  out[3] = out[4] = out[5] = out[6] = 0x00;
  out[7] = (uint8_t) ((t.power_on ? 0x80 : 0x00) | (sync ? 0x08 : 0x00));
}

bool target_reached(const Status &now, const Target &t) { return now.power_on == t.power_on && now.mode == t.mode && now.step == t.step; }

const char *mode_text(Mode m) {
  switch (m) {
    case Mode::PERFORMANCE: return "performance";
    case Mode::SILENT: return "silent";
    case Mode::TURBO: return "turbo";
    default: return "unknown";
  }
}

const char *source_text(Source s) {
  switch (s) {
    case Source::AC: return "AC";
    case Source::DC12: return "DC12";
    case Source::DC24: return "DC24";
    default: return "unknown";
  }
}

bool parse_mode(const std::string &s, Mode *out) {
  if (strcasecmp(s.c_str(), "performance") == 0) { *out = Mode::PERFORMANCE; return true; }
  if (strcasecmp(s.c_str(), "silent") == 0) { *out = Mode::SILENT; return true; }
  if (strcasecmp(s.c_str(), "turbo") == 0) { *out = Mode::TURBO; return true; }
  return false;
}

bool parse_onoff(const std::string &s, bool *out) {
  if (strcasecmp(s.c_str(), "ON") == 0) { *out = true; return true; }
  if (strcasecmp(s.c_str(), "OFF") == 0) { *out = false; return true; }
  return false;
}

bool parse_step(const std::string &s, uint8_t *out) {
  if (s.size() != 1 || s[0] < '1' || s[0] > '5')
    return false;
  *out = (uint8_t) (s[0] - '0');
  return true;
}

std::string error_text(uint8_t code) {
  switch (code) {
    case 0: return "none";
    case 1: return "W01 Defrost NTC1 defective";
    case 2: return "W02 Fridge air NTC2 defective";
    case 3: return "E03 No connection between display and power module";
    case 4: return "W04 No connection to CI master";
    case 10: return "W10 Door open > 2 minutes";
    case 11: return "W11 Battery voltage extra-low/high";
    case 14: return "W14 Evaporator fan (FAN2) defective";
    case 17: return "W17 Defrost heater fault - low current";
    case 18: return "E18 Defrost heater fault - high current";
    case 19: return "W19 Battery voltage input low";
    case 26: return "W26 Ambient sensor defective";
    case 32: return "E32 Compressor fault - condenser fan over-current";
    case 33: return "E33 Compressor fault - compressor did not start";
    case 34: return "E34 Compressor fault - compressor overloaded";
    case 35: return "E35 Compressor fault - controller over-temperature";
    default: return "unknown";
  }
}

uint8_t mode_to_rs485(Mode m) {
  switch (m) {
    case Mode::PERFORMANCE: return 0;
    case Mode::SILENT: return 1;
    case Mode::TURBO: return 2;
    default: return 3;
  }
}

bool rs485_to_mode(uint8_t v, Mode *out) {
  switch (v) {
    case 0: *out = Mode::PERFORMANCE; return true;
    case 1: *out = Mode::SILENT; return true;
    case 2: *out = Mode::TURBO; return true;
    default: return false;
  }
}

uint16_t status_word(const Status &s) {
  uint16_t w = 0;
  w |= s.power_on ? 0x0001 : 0;
  w |= (uint16_t) (mode_to_rs485(s.mode) & 0x03) << 1;
  w |= (uint16_t) (s.step & 0x07) << 3;
  w |= (uint16_t) ((uint8_t) s.source & 0x03) << 6;
  w |= s.compressor_on ? 0x0100 : 0;
  w |= s.condenser_fan_on ? 0x0200 : 0;
  w |= s.door_open ? 0x0400 : 0;
  w |= s.error_code != 0 ? 0x0800 : 0;
  return w;
}

std::string state_json(const Status &s, bool online) {
  Json st;
  st.b("power_on", s.power_on).s("power_source", source_text(s.source)).s("user_mode", mode_text(s.mode)).n("set_step", s.step);
  st.b("compressor_on", s.compressor_on).b("condenser_fan_on", s.condenser_fan_on).b("door_status", s.door_open);
  Json dg;
  // Offline (keine Antwort auf dem Bus): der Text nennt das, der Code bleibt der zuletzt gelesene (0 ohne je einen Status gelesen zu haben)
  dg.s("alive", online ? "online" : "offline").n("error_code", s.error_code).s("error", online ? error_text(s.error_code) : kOfflineText);
  dg.b("fan1_available", s.fan1_present).b("fan2_available", s.fan2_present).b("lock", s.lock).b("c_mode", s.c_mode).b("sync", s.sync);
  dg.n("page", s.page);
  Json j;
  j.obj("status", st).obj("diagnostics", dg);
  return j.str();
}

}  // namespace dometic
}  // namespace lin_bus_adapter
