#pragma once
// Verbindung zwischen Konfiguration (config.h) und LIN-Master (host-testbar, ohne ESP-IDF-Aufrufe außer denen des Masters).
#include "config.h"
#include "lin_master.h"

namespace lin_bus_adapter {

// Start: schreibt alle master.*-Werte in die MasterConfig (Pins/UART bleiben unverändert).
void apply_master_config(const Config &cfg, lin::MasterConfig &mc);

// Laufzeit ("cfg set master.*"): übernimmt die Werte in den laufenden Master; die Leitung (Baud/Stoppbits) per LinMaster::set_line().
// Rückgabe: Ergebnis von set_line (ESP_OK, wenn sich die Leitung nicht ändern musste).
esp_err_t apply_master_live(const Config &cfg, lin::LinMaster &master);

// Umgekehrt: übernimmt den aktuellen Stand des Masters (z. B. nach "lin brk bits 18") als ungespeicherte Änderung in die Konfiguration.
void capture_master_config(Config &cfg, const lin::MasterConfig &mc);

}  // namespace lin_bus_adapter
