// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

// Protocol after prebsit/dometic-fjx7-ha (https://github.com/prebsit/dometic-fjx7-ha), rewritten. That project: MIT License, Copyright (c) 2026 prebsit.

#include "freshjet_proto.h"

namespace lin_bus_adapter {

std::array<uint8_t, kFjSubscribeLen> fj_subscribe_frame(uint8_t param) { return {kFjSubscribe, param, 0x00, 0x02, 0x01}; }

std::array<uint8_t, kFjValueLen> fj_value_frame(uint8_t cmd, uint8_t param, uint32_t v) {
  return {cmd,  param, 0x00, 0x02, 0x01, static_cast<uint8_t>(v), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 24)};
}

bool fj_decode(uint8_t cmd, const uint8_t *d, size_t len, uint8_t *param, uint32_t *value) {
  if (d == nullptr || len < kFjValueLen || d[0] != cmd)
    return false;
  *param = d[1];
  *value = static_cast<uint32_t>(d[5]) | static_cast<uint32_t>(d[6]) << 8 | static_cast<uint32_t>(d[7]) << 16 | static_cast<uint32_t>(d[8]) << 24;
  return true;
}

}  // namespace lin_bus_adapter
