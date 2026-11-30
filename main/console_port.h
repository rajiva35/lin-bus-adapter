// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Anbindung der Console an UART0 (USB-Seriell des Entwicklungsboards).
#include "console.h"
#include "esp_err.h"

namespace lin_bus_adapter {

// Installiert (falls nötig) den UART0-Treiber für den Empfang und startet den Lese-Task (Core 1, Priorität 3).
// Ausgabe über stdout (wie die ESP-Logs). Es werden KEINE Parameter der UART geändert.
esp_err_t console_start_uart0(Console &console);

// Standard-Ausgabefunktion: schreibt auf stdout und leert den Puffer.
void console_stdout_write(const std::string &s);

}  // namespace lin_bus_adapter
