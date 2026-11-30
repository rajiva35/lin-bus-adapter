// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Rolle am LIN-Bus: Slave (Truma iNet-Box-Emulation) oder Master. Die Rolle gilt ab dem Start; ein Wechsel erfordert
// einen Neustart. Auf der LIN-Hardware wählt IO27 die Rolle: High = Master, hochohmig (externer Pulldown) = Slave.
#include <cctype>
#include <cstdint>
#include <string>

namespace lin_bus_adapter {

enum class LinRole : uint8_t { SLAVE = 0, MASTER = 1 };

inline const char *role_name(LinRole r) { return r == LinRole::MASTER ? "master" : "slave"; }

inline bool role_parse(const std::string &s, LinRole *out) {
  std::string l;
  for (char c : s)
    l += static_cast<char>(tolower(static_cast<unsigned char>(c)));
  if (l == "master") { *out = LinRole::MASTER; return true; }
  if (l == "slave") { *out = LinRole::SLAVE; return true; }
  return false;
}

// --- ESP-IDF-Teil (role.cpp) ---
LinRole role_load(LinRole default_role);   // aus NVS (Namespace "lba_role", Schlüssel "role")
bool role_store(LinRole r);
void role_pin_release(int pin);            // Slave: Pin hochohmig, ohne Pull-up/-down
void role_pin_master(int pin);             // Master: Pin als Ausgang, High

}  // namespace lin_bus_adapter
