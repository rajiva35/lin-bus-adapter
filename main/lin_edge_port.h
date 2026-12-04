// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// ESP-IDF-Teil des Flanken-Eingangs (GPIO-Interrupt auf beide Flanken, Ring, Task), ohne Logik: Die Flanken gehen an LinEdgeDecoder (lin_edge.*), die Bytes
// an den Observer (LinObserver::tap). Nur lesen: der Pin ist ein Eingang ohne Pull.
#include <cstddef>
#include <cstdint>

namespace lin_bus_adapter {

using LinEdgeByteFn = void (*)(void *ctx, const uint8_t *data, size_t len, uint32_t t_us);

// Startet den Eingang an gpio (reiner Eingang oder Eingang mit externem Teiler) für die Baudrate baud. byte_fn bekommt jedes Byte (Break als 0x00) mit dem Zeitstempel
// in µs (esp_timer-Zeit) im Kontext des Tasks. false bei Fehler.
bool lin_edge_rx_start(int gpio, uint32_t baud, LinEdgeByteFn byte_fn, void *ctx);

struct LinEdgeStats {
  uint32_t edges = 0;           // Flanken im Ring (seit dem Start)
  uint32_t dropped = 0;         // Flanken, die der Ring nicht mehr aufnehmen konnte (Task zu langsam)
  uint32_t bytes = 0;
  uint32_t breaks = 0;
  uint32_t framing_errors = 0;
  uint32_t glitches = 0;
  uint32_t repeated_edges = 0;
};
LinEdgeStats lin_edge_rx_stats();
int64_t lin_edge_rx_stack_free_min();  // -1 = Task läuft nicht

}  // namespace lin_bus_adapter
