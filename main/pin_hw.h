// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Hardware-Anbindung für PinControl (ESP-IDF GPIO-Treiber).
#include "pin_control.h"

namespace lin_bus_adapter {

PinHw make_gpio_pin_hw();

}  // namespace lin_bus_adapter
