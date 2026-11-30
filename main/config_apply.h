// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Verbindung zwischen Konfiguration (config.h) und LIN-Master (host-testbar, ohne ESP-IDF-Aufrufe außer denen des Masters).
#include "config.h"
#include "lin_master.h"

namespace lin_bus_adapter {

// Start: schreibt alle master.*-Werte in die MasterConfig (Pins/UART bleiben unverändert).
void apply_master_config(const Config &cfg, lin::MasterConfig &mc);

// Laufzeit ("cfg set master.*"): übernimmt die Werte in den laufenden Master; die Leitung (Baud/Stoppbits) per LinMaster::set_line().
// Rückgabe: Ergebnis von set_line (ESP_OK, wenn sich die Leitung nicht ändern musste).
// line_locked: aktive Master-Geräte geben die Leitung vor, dann wirken nur Echo/Antwortfaktor/Frame-Abstand (die Leitungswerte bleiben gespeichert).
esp_err_t apply_master_live(const Config &cfg, lin::LinMaster &master, bool line_locked = false);

// Umgekehrt: übernimmt den aktuellen Stand des Masters (z. B. nach "lin brk bits 18") als ungespeicherte Änderung in die Konfiguration.
// line_locked: Leitungswerte (Baud, Stoppbits, Prüfsumme, Break, Delimiter) NICHT übernehmen (sie gehören den Geräten, nicht dem Debugger).
void capture_master_config(Config &cfg, const lin::MasterConfig &mc, bool line_locked = false);

}  // namespace lin_bus_adapter
