// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Tabelle der Slave-Devices, die in dieser Firmware stecken (Reihenfolge = Vorrang, wenn beim Start mehrere eingeschaltet sind).
#include "slave_registry.h"

namespace lin_bus_adapter {

const SlaveTable &slave_device_table();

}  // namespace lin_bus_adapter
