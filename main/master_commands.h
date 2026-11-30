// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Konsolenbefehl "master": listet die Master-Devices der Firmware mit fester LIN-Konfiguration und Zustand. Reine Logik, host-testbar.
#include <functional>
#include <string>

#include "console.h"
#include "lin_master.h"
#include "master_registry.h"

namespace lin_bus_adapter {

struct MasterCommandContext {
  const MasterTable *table = nullptr;
  EnabledFn enabled;                    // RAM-Stand von dev.<id> (cfg)
  bool requested_master = false;        // gewählte Rolle ist Master
  bool boot_master = false;             // Adapter läuft seit dem Start als Master
  MasterSelection boot;                 // Auswahl beim Start
  // Zähler des Schedulers (nur im Master-Betrieb). Wird nur für die Detailanzeige "master list <id>" aufgerufen und soll die Zähler dabei
  // zurücksetzen: die Anzeige gilt dann für das Intervall seit der letzten Anzeige.
  std::function<bool(const std::string &id, lin::DeviceStats *)> stats;
};

// master [list [<id>]] — ohne Argument wie "list".
void register_master_commands(Console &console, MasterCommandContext &ctx);

}  // namespace lin_bus_adapter
