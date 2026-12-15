// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "bt_devices.h"

namespace lin_bus_adapter {

const BtTable &bt_device_table() {
  static const BtTable table = {};  // noch keine Geräte: das Gerüst (Registry, Host, bt scan, CA/Ca) steht, die Geräte kommen einzeln dazu
  return table;
}

}  // namespace lin_bus_adapter
