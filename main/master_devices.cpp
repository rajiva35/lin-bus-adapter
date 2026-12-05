// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "master_devices.h"

#include "alde_ci.h"
#include "dometic_absorber.h"
#include "dometic_fridge.h"
#include "thetford_fridge.h"

namespace lin_bus_adapter {

const MasterTable &master_device_table() {
  static const MasterTable t = {
      &dometic_rc10_desc(),
      &alde_3020_desc(),
      &alde_3030p_desc(),
      &thetford_t2000_desc(),
      &thetford_n4000_desc(),
      &dometic_rm10_desc(),
  };
  return t;
}

}  // namespace lin_bus_adapter
