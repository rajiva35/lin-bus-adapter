// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Konsolenbefehl "cfg": list, get, set, save, reset und (nur im Safe Mode) load. Reine Logik, host-testbar.
#include <functional>
#include <string>

#include "config.h"
#include "console.h"

namespace lin_bus_adapter {

// on_changed(key) wird nach jedem erfolgreichen set/reset eines Schlüssels aufgerufen, der ohne Neustart wirkt (reboot == false).
// Die Rückgabe (falls nicht leer) wird als zusätzliche Zeile ausgegeben, z. B. eine Fehlermeldung beim Anwenden.
using ConfigChangedFn = std::function<std::string(const std::string &key)>;

// safe_mode (optional): liefert true, wenn dieser Start die gespeicherte Konfiguration ignoriert (Start-Schutz). Nur dann lädt "cfg load"
// die gespeicherten Werte in den RAM (zum Ansehen und Korrigieren; wirksam erst nach dem nächsten Neustart).
void register_config_commands(Console &console, Config &config, ConfigChangedFn on_changed = nullptr, std::function<bool()> safe_mode = nullptr);

}  // namespace lin_bus_adapter
