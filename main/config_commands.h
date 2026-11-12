#pragma once
// Konsolenbefehl "cfg": list, get, set, save, reset. Reine Logik, host-testbar.
#include <functional>
#include <string>

#include "config.h"
#include "console.h"

namespace lin_bus_adapter {

// on_changed(key) wird nach jedem erfolgreichen set/reset eines Schlüssels aufgerufen, der ohne Neustart wirkt (reboot == false).
// Die Rückgabe (falls nicht leer) wird als zusätzliche Zeile ausgegeben, z. B. eine Fehlermeldung beim Anwenden.
using ConfigChangedFn = std::function<std::string(const std::string &key)>;

void register_config_commands(Console &console, Config &config, ConfigChangedFn on_changed = nullptr);

}  // namespace lin_bus_adapter
