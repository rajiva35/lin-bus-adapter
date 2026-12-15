// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// NimBLE-Anbindung des BT-Hosts (BtLink, bt_host.h): BLE-Central und passiver Scan auf dem ESP32. Nur ESP-IDF; der Host-Test benutzt ein Fake.
#include "bt_host.h"

namespace lin_bus_adapter {

// Der Stack ist ein Singleton (die NimBLE-Rückrufe sind C-Funktionen). nullptr, wenn Bluetooth nicht zum Build gehört (Kconfig LBA_BT_ENABLE = n).
BtLink *bt_nimble_link();

}  // namespace lin_bus_adapter
