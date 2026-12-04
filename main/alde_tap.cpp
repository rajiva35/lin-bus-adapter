// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "alde_tap.h"

namespace lin_bus_adapter {

TapPinCheck alde_tap_pin_check(int pin, const std::vector<ProtectedPin> &taken) {
  TapPinCheck r;
  if (pin < 0)
    return r;  // OFF
  if (!PinControl::exists(pin)) {
    r.status = TapPinStatus::NOT_AVAILABLE;
    return r;
  }
  for (const ProtectedPin &p : taken) {
    if (p.pin == pin) {
      r.status = TapPinStatus::IN_USE;
      r.used_by = p.name;
      return r;
    }
  }
  r.status = TapPinStatus::OK;
  return r;
}

}  // namespace lin_bus_adapter
