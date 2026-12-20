// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Konsolenbefehl "bt": bt list [<id>] zeigt die BT-Devices der Firmware (Konfiguration, Zustand, MACs, Verbindungen), bt scan [Sekunden] sucht BLE-Geräte in der
// Umgebung, damit die MAC ohne Handy-App zu finden ist. Das Gegenstück zu master list und slave list.
#include <functional>
#include <string>

#include "bt_host.h"
#include "bt_registry.h"
#include "console.h"

namespace lin_bus_adapter {

struct BtCommandContext {
  const BtTable *table = nullptr;
  BtHost *host = nullptr;               // nullptr = Bluetooth gehört nicht zu diesem Build
  BtCfgView cfg;                        // aktueller (RAM-)Stand der Konfiguration
  const BtSelection *boot = nullptr;    // Auswahl beim Start
  size_t max_conn = 0;
  std::function<void(uint32_t ms)> sleep_ms;  // Konsole läuft in einem eigenen Task: bt scan darf warten, während die Main-Loop weiterläuft
};

void register_bt_commands(Console &console, BtCommandContext &ctx);

// Zeile für "status": Zustand des Bluetooth-Stacks, aktive Geräte (mit Zahl der MACs) und belegte Verbindungsplätze. Leer, wenn Bluetooth nicht zum Build gehört.
std::string bt_status_text(const BtCommandContext &ctx);

}  // namespace lin_bus_adapter
