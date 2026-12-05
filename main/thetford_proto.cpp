// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "thetford_proto.h"

#include <cstdio>
#include <cstring>
#include <strings.h>

#include "json.h"

namespace lin_bus_adapter {
namespace thetford {

bool operator==(const Status &a, const Status &b) {
  return a.valid == b.valid && a.code == b.code && a.mode == b.mode && a.power_on == b.power_on && a.night == b.night &&
         a.fridge_level == b.fridge_level && a.freezer_level == b.freezer_level && a.door_heater == b.door_heater && a.d_plus == b.d_plus &&
         a.error_code == b.error_code && a.ac_volt == b.ac_volt && a.dc_volt_x10 == b.dc_volt_x10 && memcmp(a.raw, b.raw, sizeof(a.raw)) == 0;
}

static Mode mode_of_code(uint8_t code) {
  switch (code) {
    case 0x00:
    case 0x02:  // horchi (N4000): Aus; die Community-Tabelle kennt nur 0x00
      return Mode::OFF;
    case 0x01: return Mode::AUTO;
    case 0x03: return Mode::GAS;
    case 0x05: return Mode::DC12;
    case 0x07: return Mode::AC230;
    default: return Mode::UNKNOWN;  // 0x04, 0x06: "Störung" laut horchi, ungeklärt
  }
}

// Stufe aus einem Nibble: Rohwert 0..4 = Stufe 1..5, alles andere nicht plausibel
static uint8_t level_of_nibble(uint8_t n) { return n <= 4 ? (uint8_t) (n + 1) : (uint8_t) 0; }

Status decode_status(const uint8_t d[8]) {
  Status s;
  s.valid = true;
  s.code = d[0] & 0x07;
  s.mode = mode_of_code(s.code);
  s.power_on = s.mode != Mode::OFF && s.mode != Mode::UNKNOWN;
  s.night = s.power_on && (d[0] & 0x08) != 0;
  s.fridge_level = level_of_nibble(d[1] & 0x0F);
  s.freezer_level = level_of_nibble((d[1] >> 4) & 0x0F);
  s.door_heater = (d[2] & 0x01) != 0;
  s.d_plus = (d[2] & 0x40) != 0;
  s.error_code = d[3];
  s.ac_volt = d[4];
  s.dc_volt_x10 = d[5];
  memcpy(s.raw, d, 8);
  return s;
}

bool Want::any() const { return has_power || has_mode || has_night || has_fridge || has_freezer || has_door; }

void Want::merge(const Want &o) {
  if (o.has_power) {
    has_power = true;
    power = o.power;
    if (!o.power)
      has_mode = false;  // Aus gewinnt gegen eine frühere Betriebsart
  }
  if (o.has_mode) {
    has_mode = true;
    mode = o.mode;
    if (has_power && !power)
      has_power = false;  // eine Betriebsart schaltet ein und gewinnt gegen ein früheres Aus
  }
  if (o.has_night) {
    has_night = true;
    night = o.night;
  }
  if (o.has_fridge) {
    has_fridge = true;
    fridge = o.fridge;
  }
  if (o.has_freezer) {
    has_freezer = true;
    freezer = o.freezer;
  }
  if (o.has_door) {
    has_door = true;
    door = o.door;
  }
}

bool Want::restrict_to(const Caps &c) const {
  if (has_mode && !c.mode_select)
    return false;
  if (has_door && !c.door_heater)
    return false;
  return true;
}

Target make_target(const Status &cur, const Want &w, const Caps &c) {
  Target t;
  if (w.has_power && !w.power) {
    t.power_on = false;
    t.code = c.off_code;
  } else if (w.has_mode) {
    t.power_on = true;
    t.code = mode_code(w.mode);
  } else if (w.has_power && w.power) {
    t.power_on = true;
    t.code = cur.power_on ? cur.code : mode_code(Mode::AUTO);
  } else {
    t.power_on = cur.power_on;
    t.code = cur.mode == Mode::OFF ? c.off_code : cur.code;  // unbekannte Codes (4, 6) bleiben, wie gelesen
  }
  t.night = t.power_on && (w.has_night ? w.night : (cur.power_on && cur.night));
  t.fridge = w.has_fridge ? w.fridge : (level_valid(cur.fridge_level) ? cur.fridge_level : 1);
  t.freezer = w.has_freezer ? w.freezer : (level_valid(cur.freezer_level) ? cur.freezer_level : 1);
  t.door = w.has_door ? w.door : cur.door_heater;
  t.door_checked = c.door_heater;
  return t;
}

void build_control(const Target &t, uint8_t out[8]) {
  out[0] = (uint8_t) ((t.code & 0x07) | (t.night ? 0x08 : 0x00));
  out[1] = (uint8_t) ((((t.freezer - 1) & 0x0F) << 4) | ((t.fridge - 1) & 0x0F));
  out[2] = t.door ? 0x01 : 0x00;
  out[3] = out[4] = out[5] = out[6] = out[7] = 0xFF;
}

bool target_reached(const Status &now, const Target &t) {
  if (now.power_on != t.power_on)
    return false;
  if (t.power_on && (now.code != t.code || now.night != t.night))
    return false;
  if (now.fridge_level != t.fridge || now.freezer_level != t.freezer)
    return false;
  if (t.door_checked && now.door_heater != t.door)
    return false;
  return true;
}

const char *mode_text(Mode m) {
  switch (m) {
    case Mode::OFF: return "off";
    case Mode::AUTO: return "auto";
    case Mode::GAS: return "gas";
    case Mode::DC12: return "dc12";
    case Mode::AC230: return "ac230";
    default: return "unknown";
  }
}

bool parse_mode(const std::string &s, Mode *out) {
  if (strcasecmp(s.c_str(), "off") == 0) { *out = Mode::OFF; return true; }
  if (strcasecmp(s.c_str(), "auto") == 0) { *out = Mode::AUTO; return true; }
  if (strcasecmp(s.c_str(), "gas") == 0) { *out = Mode::GAS; return true; }
  if (strcasecmp(s.c_str(), "dc12") == 0) { *out = Mode::DC12; return true; }
  if (strcasecmp(s.c_str(), "ac230") == 0) { *out = Mode::AC230; return true; }
  return false;
}

bool parse_onoff(const std::string &s, bool *out) {
  if (strcasecmp(s.c_str(), "ON") == 0) { *out = true; return true; }
  if (strcasecmp(s.c_str(), "OFF") == 0) { *out = false; return true; }
  return false;
}

bool parse_level(const std::string &s, uint8_t *out) {
  if (s.size() != 1 || s[0] < '1' || s[0] > '5')
    return false;
  *out = (uint8_t) (s[0] - '0');
  return true;
}

std::string error_text(uint8_t code) {
  // Quelle: Community-Tabelle (docs/CIBUS_THETFORD.md). 0..13 "Errorcode All", 14..27 "Errorcode Comp." (Kompressor-Modelle).
  switch (code) {
    case 0: return "none";
    case 1: return "Gas on when not expected";
    case 2: return "Incorrect feedback BCM";
    case 3: return "Gas lockout";
    case 4: return "DC heater failure";
    case 5: return "DC on when not expected";
    case 6: return "DC voltage out of range";
    case 7: return "No D+ signal";
    case 8: return "AC heater failure";
    case 9: return "AC on when not expected";
    case 10: return "AC voltage out of range";
    case 11: return "Auto mode, no power available";
    case 12: return "No communication";
    case 13: return "No thermistor";
    case 14: return "Cabinet fan defective";
    case 15: return "Condenser fan defective";
    case 17: return "Freezer fan defective";
    case 19: return "2-way valve defective";
    case 20: return "Cabinet thermistor defective";
    case 21: return "Freezer thermistor defective";
    case 22: return "Ambient thermistor defective";
    case 23: return "CI error";
    case 25: return "Voltage out of range";
    case 26: return "Defrost heater defective";
    case 27: return "Compressor thermal overload";
    default: return "unknown";
  }
}

uint8_t mode_to_rs485(Mode m) { return (uint8_t) m; }

bool rs485_to_mode(uint8_t v, Mode *out) {
  if (v > 4)
    return false;
  *out = (Mode) v;
  return true;
}

uint16_t status_word(const Status &s, const Caps &c) {
  uint16_t w = 0;
  w |= s.power_on ? 0x0001 : 0;
  w |= s.night ? 0x0002 : 0;
  w |= (uint16_t) (s.fridge_level & 0x07) << 2;
  w |= (uint16_t) (s.freezer_level & 0x07) << 5;
  w |= (uint16_t) (mode_to_rs485(s.mode) & 0x07) << 8;
  w |= s.error_code != 0 ? 0x0800 : 0;
  w |= (c.door_heater && s.door_heater) ? 0x1000 : 0;
  w |= (c.d_plus && s.d_plus) ? 0x2000 : 0;
  return w;
}

static std::string hex_frame(const uint8_t *d) {
  std::string s;
  char b[4];
  for (int i = 0; i < 8; i++) {
    snprintf(b, sizeof(b), "%s%02X", i ? " " : "", d[i]);
    s += b;
  }
  return s;
}

std::string state_json(Variant v, const Status &s, bool online) {
  const Caps c = caps(v);
  Json st;
  st.b("power_on", s.power_on).s("mode", mode_text(s.mode)).b("night", s.night).n("fridge_level", s.fridge_level).n("freezer_level", s.freezer_level);
  st.n("dc_voltage", s.dc_volt_x10 / 10.0);
  if (c.ac_voltage)
    st.n("ac_voltage", s.ac_volt);
  if (c.d_plus)
    st.b("d_plus", s.d_plus);
  if (c.door_heater)
    st.b("door_heater", s.door_heater);
  Json dg;
  // Offline (keine Antwort auf dem Bus): der Text nennt das, der Code bleibt der zuletzt gelesene (0 ohne je einen Status gelesen zu haben)
  dg.s("alive", online ? "online" : "offline").n("error_code", s.error_code).s("error", online ? error_text(s.error_code) : kOfflineText);
  dg.s("frame", s.valid ? hex_frame(s.raw) : std::string());
  Json j;
  j.obj("status", st).obj("diagnostics", dg);
  return j.str();
}

}  // namespace thetford
}  // namespace lin_bus_adapter
