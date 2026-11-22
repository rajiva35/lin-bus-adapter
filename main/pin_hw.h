#pragma once
// Hardware-Anbindung für PinControl (ESP-IDF GPIO-Treiber).
#include "pin_control.h"

namespace lin_bus_adapter {

PinHw make_gpio_pin_hw();

}  // namespace lin_bus_adapter
