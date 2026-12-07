// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Konsolenbefehl "slave": listet die Slave-Devices der Firmware mit fester LIN-Konfiguration und Zustand. Reine Logik, host-testbar.
#include <string>

#include "console.h"
#include "lin_responder.h"
#include "slave_registry.h"

namespace lin_bus_adapter {

struct SlaveCommandContext {
  const SlaveTable *table = nullptr;
  EnabledFn enabled;               // RAM-Stand von dev.<id> (cfg)
  bool requested_slave = false;    // gewählte Rolle ist Slave
  bool boot_slave = false;         // Adapter läuft seit dem Start in der Slave-Rolle
  std::function<int(const std::string &id)> tap_pin_of;  // optional: GPIO des Beobachter-Eingangs, an dem das Gerät in der Master-Rolle läuft, sonst -1
  SlaveSelection boot;             // Auswahl beim Start
  lin::LinResponder *responder = nullptr;  // nur wenn der Debug-Slave (dbg_slave) läuft: Tabelle der festen Antworten ("slave resp ...")
  std::function<std::string()> cfg_line;   // Leitung aus slave.baud/stop/checksum als Text, z. B. "9600 8N2, enhanced" (für Geräte mit slave_line_from_cfg)
};

// slave [list [<id>]] — ohne Argument wie "list".
// slave resp set <id> <byte> [<byte> ...] | del <id> | clear | list — feste Antworten des Debug-Slaves (nur wenn er läuft).
void register_slave_commands(Console &console, SlaveCommandContext &ctx);

}  // namespace lin_bus_adapter
