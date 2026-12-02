// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "alde_proto.h"

#include <cstdio>

namespace lin_bus_adapter {
namespace alde {

Caps caps(Variant v) {
  if (v == Variant::A3020)
    return Caps{true, true, true, 0x0001};
  return Caps{false, false, false, 0x0003};
}

bool operator==(const Temp &a, const Temp &b) { return a.state == b.state && (a.state != TempState::VALUE || a.x10 == b.x10); }

Temp decode_actual(uint8_t raw) {
  Temp t;
  if (raw <= 0xFA) {
    t.state = TempState::VALUE;
    t.x10 = (int16_t) (raw * 5 - 420);
    return t;
  }
  switch (raw) {
    case 0xFB: t.state = TempState::BELOW; break;
    case 0xFC: t.state = TempState::ABOVE; break;
    case 0xFD: t.state = TempState::NO_SENSOR; break;
    case 0xFE: t.state = TempState::UNUSED; break;
    default: t.state = TempState::INVALID; break;
  }
  return t;
}

Temp decode_setpoint(uint8_t raw6) {
  Temp t;
  raw6 &= 0x3F;
  if (raw6 <= 0x32) {
    t.state = TempState::VALUE;
    t.x10 = (int16_t) (50 + raw6 * 5);
    return t;
  }
  switch (raw6) {
    case 0x3B: t.state = TempState::BELOW; break;
    case 0x3C: t.state = TempState::ABOVE; break;
    case 0x3D: t.state = TempState::NO_SENSOR; break;
    case 0x3E: t.state = TempState::UNUSED; break;
    default: t.state = TempState::INVALID; break;  // 0x3F und die undefinierten Werte 0x33..0x3A
  }
  return t;
}

bool encode_setpoint(int16_t x10, uint8_t *raw6) {
  if (x10 < 50 || x10 > 300 || (x10 - 50) % 5 != 0)
    return false;
  *raw6 = (uint8_t) ((x10 - 50) / 5);
  return true;
}

Status decode_status(const uint8_t d[8]) {
  Status s;
  s.zone1_temp = decode_actual(d[0]);
  s.zone2_temp = decode_actual(d[1]);
  s.outdoor_temp = decode_actual(d[2]);
  s.raw3 = d[3];
  s.raw4 = d[4];
  s.raw5 = d[5];
  s.zone1_set = decode_setpoint(d[3]);
  s.gas_on = (d[3] >> 6) & 1;
  s.gas_valve_open = (d[3] >> 7) & 1;
  s.zone2_set = decode_setpoint(d[4]);
  s.electric_kw = (d[4] >> 6) & 3;
  s.panel_on = d[5] & 1;
  s.panel_busy = (d[5] >> 1) & 1;
  s.error = (d[5] >> 2) & 1;
  s.water = (Water) ((d[5] >> 3) & 3);
  s.ac_available = (d[5] >> 5) & 1;
  s.ac_auto = (d[5] >> 6) & 1;
  s.pump_running = (d[5] >> 7) & 1;
  return s;
}

bool Want::any() const { return has_set1 || has_set2 || has_gas || has_kw || has_panel || has_water || has_ac_auto; }

void Want::merge(const Want &o) {
  if (o.has_set1) { has_set1 = true; set1_x10 = o.set1_x10; }
  if (o.has_set2) { has_set2 = true; set2_x10 = o.set2_x10; }
  if (o.has_gas) { has_gas = true; gas = o.gas; }
  if (o.has_kw) { has_kw = true; kw = o.kw; }
  if (o.has_panel) { has_panel = true; panel = o.panel; }
  if (o.has_water) { has_water = true; water = o.water; }
  if (o.has_ac_auto) { has_ac_auto = true; ac_auto = o.ac_auto; }
}

bool Want::restrict_to(const Caps &c) {
  bool all = true;
  if (has_set2 && !c.zone2) { has_set2 = false; all = false; }
  if (has_ac_auto && !c.ac_auto) { has_ac_auto = false; all = false; }
  if (has_water && water == Water::AUTO && !c.water_auto) { has_water = false; all = false; }
  return all;
}

static Water normalized(Water w, const Caps &c) { return (w == Water::AUTO && !c.water_auto) ? Water::NORMAL : w; }

Target make_target(const Status &cur, const Want &w, const Caps &c) {
  Target t;
  t.set1_x10 = w.has_set1 ? w.set1_x10 : (cur.zone1_set.valid() ? cur.zone1_set.x10 : (int16_t) 50);
  if (!encode_setpoint(t.set1_x10, &t.set1_raw)) {
    t.set1_x10 = 50;
    t.set1_raw = 0;
  }
  uint8_t r2 = 0;
  if (c.zone2 && w.has_set2 && encode_setpoint(w.set2_x10, &r2))
    t.set2_raw = r2;
  else
    t.set2_raw = cur.raw4 & 0x3F;  // Byte 4 Bit 0-5 unverändert zurück (Zone 2 oder vom Gerät verwalteter Zustand)
  t.gas = w.has_gas ? w.gas : cur.gas_on;
  t.kw = w.has_kw ? (uint8_t) (w.kw & 3) : cur.electric_kw;
  t.panel = w.has_panel ? w.panel : cur.panel_on;
  t.water = normalized(w.has_water ? w.water : cur.water, c);
  t.ac_auto = (c.ac_auto && w.has_ac_auto) ? w.ac_auto : cur.ac_auto;
  return t;
}

void build_control(const Status &cur, const Target &t, uint8_t out[8]) {
  out[0] = out[1] = out[2] = 0x00;
  out[3] = (uint8_t) ((t.set1_raw & 0x3F) | (t.gas ? 0x40 : 0) | (cur.gas_valve_open ? 0x80 : 0));
  out[4] = (uint8_t) ((t.set2_raw & 0x3F) | ((t.kw & 3) << 6));
  uint8_t b5 = cur.raw5 & (uint8_t) ~(0x01 | 0x18 | 0x40);  // schreibbar: Bit 0 (Panel), Bit 3-4 (Wasser), Bit 6 (AC-Automatik)
  b5 |= t.panel ? 0x01 : 0;
  b5 |= (uint8_t) (((uint8_t) t.water & 3) << 3);
  b5 |= t.ac_auto ? 0x40 : 0;
  out[5] = b5;
  out[6] = out[7] = 0xFF;
}

void build_diag(const Caps &c, uint8_t out[8]) {
  const uint8_t d[8] = {0x10, 0x06, 0xB2, 0x00, 0xDE, 0x41, (uint8_t) (c.function_id & 0xFF), (uint8_t) (c.function_id >> 8)};
  for (int i = 0; i < 8; i++)
    out[i] = d[i];
}

bool target_reached(const Status &now, const Target &t, const Caps &c) {
  if (!now.zone1_set.valid() || now.zone1_set.x10 != t.set1_x10)
    return false;
  if (now.gas_on != t.gas || now.electric_kw != t.kw || now.panel_on != t.panel)
    return false;
  if (normalized(now.water, c) != t.water)
    return false;
  if (c.ac_auto && now.ac_auto != t.ac_auto)
    return false;
  if (c.zone2 && (now.raw4 & 0x3F) != t.set2_raw)
    return false;
  return true;
}

const char *water_text(Water w) {
  switch (w) {
    case Water::OFF: return "off";
    case Water::NORMAL: return "normal";
    case Water::BOOST: return "boost";
    default: return "auto";
  }
}

const char *kw_text(uint8_t kw) {
  switch (kw & 3) {
    case 0: return "off";
    case 1: return "1kW";
    case 2: return "2kW";
    default: return "3kW";
  }
}

static std::string lower(const std::string &s) {
  std::string o = s;
  for (char &ch : o)
    if (ch >= 'A' && ch <= 'Z')
      ch = (char) (ch - 'A' + 'a');
  return o;
}

bool parse_onoff(const std::string &s, bool *out) {
  const std::string l = lower(s);
  if (l == "on") { *out = true; return true; }
  if (l == "off") { *out = false; return true; }
  return false;
}

bool parse_water(const std::string &s, Water *out) {
  const std::string l = lower(s);
  if (l == "off") { *out = Water::OFF; return true; }
  if (l == "normal") { *out = Water::NORMAL; return true; }
  if (l == "boost") { *out = Water::BOOST; return true; }
  if (l == "auto") { *out = Water::AUTO; return true; }
  return false;
}

bool parse_kw(const std::string &s, uint8_t *out) {
  const std::string l = lower(s);
  if (l == "0" || l == "off") { *out = 0; return true; }
  if (l == "1" || l == "1kw") { *out = 1; return true; }
  if (l == "2" || l == "2kw") { *out = 2; return true; }
  if (l == "3" || l == "3kw") { *out = 3; return true; }
  return false;
}

bool parse_setpoint(const std::string &s, int16_t *x10) {
  size_t i = 0, n = s.size();
  int whole = 0, digits = 0;
  while (i < n && s[i] >= '0' && s[i] <= '9') {
    whole = whole * 10 + (s[i] - '0');
    digits++;
    i++;
    if (digits > 2)
      return false;
  }
  if (digits == 0)
    return false;
  int frac = 0;
  if (i < n) {
    if (s[i] != '.' || i + 2 != n || s[i + 1] < '0' || s[i + 1] > '9')
      return false;
    frac = s[i + 1] - '0';
    if (frac != 0 && frac != 5)
      return false;
  }
  const int v = whole * 10 + frac;
  if (v < 50 || v > 300)
    return false;
  *x10 = (int16_t) v;
  return true;
}

uint16_t status_word(const Status &s) {
  uint16_t w = 0;
  w |= s.panel_on ? 0x0001 : 0;
  w |= s.gas_on ? 0x0002 : 0;
  w |= s.gas_valve_open ? 0x0004 : 0;
  w |= (uint16_t) ((s.electric_kw & 3) << 3);
  w |= (uint16_t) (((uint8_t) s.water & 3) << 5);
  w |= s.pump_running ? 0x0080 : 0;
  w |= s.ac_available ? 0x0100 : 0;
  w |= s.error ? 0x0200 : 0;
  w |= s.panel_busy ? 0x0400 : 0;
  w |= s.ac_auto ? 0x0800 : 0;
  return w;
}

static std::string temp_json(const Temp &t) {
  if (!t.valid())
    return "null";
  const int v = t.x10;
  const int a = v < 0 ? -v : v;
  char b[16];
  snprintf(b, sizeof(b), "%s%d.%d", v < 0 ? "-" : "", a / 10, a % 10);
  return b;
}
static const char *tf(bool b) { return b ? "true" : "false"; }

std::string state_json(const Status &s, bool online, const Caps &c) {
  std::string j = "{\"status\":{";
  j += std::string("\"panel_on\":") + tf(s.panel_on);
  j += ",\"zone1_temp\":" + temp_json(s.zone1_temp);
  j += ",\"zone1_setpoint\":" + temp_json(s.zone1_set);
  j += ",\"outdoor_temp\":" + temp_json(s.outdoor_temp);
  j += std::string(",\"gas_on\":") + tf(s.gas_on);
  j += std::string(",\"gas_valve_open\":") + tf(s.gas_valve_open);
  j += std::string(",\"electric_power\":\"") + kw_text(s.electric_kw) + "\"";
  j += std::string(",\"water_mode\":\"") + water_text(normalized(s.water, c)) + "\"";
  j += std::string(",\"pump_running\":") + tf(s.pump_running);
  j += std::string(",\"ac_available\":") + tf(s.ac_available);
  j += std::string(",\"error\":") + tf(s.error);
  if (c.zone2) {
    j += ",\"zone2_temp\":" + temp_json(s.zone2_temp);
    j += ",\"zone2_setpoint\":" + temp_json(s.zone2_set);
  }
  if (c.ac_auto)
    j += std::string(",\"ac_auto\":") + tf(s.ac_auto);
  j += "},\"diagnostics\":{";
  j += std::string("\"alive\":\"") + (online ? "online" : "offline") + "\"";
  j += std::string(",\"panel_busy\":") + tf(s.panel_busy);
  j += "}}";
  return j;
}

}  // namespace alde
}  // namespace lin_bus_adapter
