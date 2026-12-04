// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Beobachter-Eingang am internen Alde-Bus in der Master-Rolle (alde.tap_pin): Prüfung des Pins. Reine Logik, host-testbar.
// Der Pin ist ein Eingang ohne Pull; für den Spannungsteiler und die Klemmung siehe docs/CIBUS_ALDE.md. Reine Eingänge (GPIO 34..39) sind geeignet.
#include <string>
#include <vector>

#include "pin_control.h"

namespace lin_bus_adapter {

enum class TapPinStatus : uint8_t {
  OFF,            // pin < 0: Eingang ausgeschaltet
  OK,
  NOT_AVAILABLE,  // den GPIO gibt es nicht oder er ist reserviert (Flash 6..11)
  IN_USE,         // der Pin ist von der Firmware belegt (UART, LIN, Rollenpin, RS485, CS, Fehler-LED)
};

struct TapPinCheck {
  TapPinStatus status = TapPinStatus::OFF;
  std::string used_by;  // Name des Belegers bei IN_USE
};

// taken = alle Pins, die die Firmware selbst benutzt (mit Namen für die Meldung).
TapPinCheck alde_tap_pin_check(int pin, const std::vector<ProtectedPin> &taken);

}  // namespace lin_bus_adapter
