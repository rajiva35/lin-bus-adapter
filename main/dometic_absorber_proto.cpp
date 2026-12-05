// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "dometic_absorber_proto.h"

#include <cstdio>
#include <cstring>

#include "json.h"

namespace lin_bus_adapter {
namespace dometic_absorber {

bool operator==(const Status &a, const Status &b) {
  return a.valid == b.valid && a.code == b.code && a.mode == b.mode && a.power_on == b.power_on && a.source == b.source && a.level == b.level &&
         a.door_open == b.door_open && a.error_code == b.error_code && memcmp(a.raw, b.raw, sizeof(a.raw)) == 0;
}

static Mode mode_of_code(uint8_t code) {
  switch (code) {
    case 0x00: return Mode::OFF;  // Community-Tabelle; am Gerät nicht beobachtet
    case 0x01: return Mode::AUTO;
    case 0x03: return Mode::GAS;
    case 0x05: return Mode::DC12;
    case 0x07: return Mode::AC230;
    default: return Mode::UNKNOWN;  // 0x02, 0x04, 0x06: nicht beschrieben
  }
}

Status decode_status(const uint8_t d[8]) {
  Status s;
  s.valid = true;
  s.code = d[0] & 0x07;
  s.mode = mode_of_code(s.code);
  s.power_on = s.mode != Mode::OFF && s.mode != Mode::UNKNOWN;
  s.source = (Source) ((d[0] >> 3) & 0x03);
  s.level = (d[1] >= 1 && d[1] <= 5) ? d[1] : (uint8_t) 0;
  s.door_open = (d[4] & 0x10) != 0;
  s.error_code = d[3];
  memcpy(s.raw, d, 8);
  return s;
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

const char *source_text(Source s) {
  switch (s) {
    case Source::GAS: return "gas";
    case Source::DC12: return "dc12";
    case Source::AC230: return "ac230";
    default: return "none";
  }
}

std::string error_text(uint8_t code) {
  // Quelle: Beobachtungen am RML 10.4T (docs/CIBUS_DOMETIC.md, Teil Absorber). Weitere Codes sind nicht bekannt.
  switch (code) {
    case 0: return "none";
    case 6: return "12 V cables disconnected";
    case 50: return "No gas";
    default: return "unknown";
  }
}

uint8_t mode_to_rs485(Mode m) { return (uint8_t) m; }

uint16_t status_word(const Status &s) {
  uint16_t w = 0;
  w |= s.power_on ? 0x0001 : 0;
  w |= (uint16_t) (mode_to_rs485(s.mode) & 0x07) << 1;
  w |= (uint16_t) (s.level & 0x07) << 4;
  w |= (uint16_t) ((uint8_t) s.source & 0x03) << 7;
  w |= s.door_open ? 0x0200 : 0;
  w |= s.error_code != 0 ? 0x0400 : 0;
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

std::string state_json(const Status &s, bool online) {
  Json st;
  st.b("power_on", s.power_on).s("mode", mode_text(s.mode)).s("active_source", source_text(s.source)).n("level", s.level).b("door_open", s.door_open);
  Json dg;
  // Offline (keine Antwort auf dem Bus): der Text nennt das, der Code bleibt der zuletzt gelesene (0 ohne je einen Status gelesen zu haben)
  dg.s("alive", online ? "online" : "offline").n("error_code", s.error_code).s("error", online ? error_text(s.error_code) : kOfflineText);
  dg.s("frame", s.valid ? hex_frame(s.raw) : std::string());
  Json j;
  j.obj("status", st).obj("diagnostics", dg);
  return j.str();
}

}  // namespace dometic_absorber
}  // namespace lin_bus_adapter
