// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "bt_cooler_proto.h"

namespace lin_bus_adapter {

namespace {
CoolerFrame blank(uint8_t type) {
  CoolerFrame f{};
  f[0] = 0xAA;
  f[1] = 0xC1;
  f[2] = type;
  return f;
}
CoolerFrame sealed(CoolerFrame f) {
  f[kCoolerFrameLen - 1] = cooler_checksum(f.data());
  return f;
}
}  // namespace

uint8_t cooler_checksum(const uint8_t *frame) {
  unsigned sum = 1;
  for (size_t i = 0; i + 1 < kCoolerFrameLen; i++)
    sum += frame[i];
  return static_cast<uint8_t>(sum);
}

CoolerFrame cooler_poll_frame() { return sealed(blank(0xF0)); }

CoolerFrame cooler_power_frame(bool on) {
  CoolerFrame f = blank(0xF1);
  f[3] = on ? 1 : 0;
  return sealed(f);
}

CoolerFrame cooler_turbo_frame(bool on) {
  CoolerFrame f = blank(0xF1);
  f[4] = on ? 1 : 0;
  f[9] = 3;
  return sealed(f);
}

CoolerFrame cooler_setpoint_frame(size_t zone, int celsius) {
  CoolerFrame f = blank(0xF1);
  f[zone == 0 ? 7 : 8] = static_cast<uint8_t>(static_cast<int8_t>(celsius));
  f[9] = zone == 0 ? 1 : 2;
  return sealed(f);
}

bool cooler_decode(CoolerModel model, const uint8_t *data, size_t len, CoolerStatus *out) {
  if (len < kCoolerFrameLen || data[0] != 0xAA || data[1] != 0xC1 || data[2] != 0xF2 || data[kCoolerFrameLen - 1] != cooler_checksum(data))
    return false;
  CoolerStatus s;
  s.temp[0] = static_cast<int8_t>(data[6]);
  s.setpoint[0] = static_cast<int8_t>(data[7]);
  if (model == CoolerModel::C44) {
    s.on = data[4] == 0x01;
    s.turbo = data[5] == 0x0D || data[5] == 0x05;
    s.compressor = data[5] == 0x01 || s.turbo;
  } else {
    s.on = (data[4] & 0x01) != 0;
    s.compressor = s.on && (data[5] & 0x08) == 0;
    s.temp[1] = static_cast<int8_t>(data[8]);
    s.setpoint[1] = static_cast<int8_t>(data[9]);
  }
  *out = s;
  return true;
}

}  // namespace lin_bus_adapter
