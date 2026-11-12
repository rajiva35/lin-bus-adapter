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
