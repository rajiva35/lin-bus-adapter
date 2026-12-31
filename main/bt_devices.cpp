// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "bt_devices.h"

#include "bt_cooler.h"
#include "freshjet.h"
#include "gas_sensor.h"
#include "govee.h"
#include "truma_lc.h"
#include "ruuvi.h"
#include "tpms.h"
#include "victron.h"

namespace lin_bus_adapter {

const BtTable &bt_device_table() {
  static const BtTable table = {&ruuvi_descriptor(), &tpms_descriptor(), &cooler_c44_descriptor(), &cooler_c69_descriptor(), &victron_descriptor(),
                                &dimes_descriptor(), &mopeka_descriptor(), &mopeka_std_descriptor(), &senso4s_descriptor(), &govee_descriptor(), &truma_lc_descriptor(),
                                &freshjet_descriptor()};
  return table;
}

}  // namespace lin_bus_adapter
