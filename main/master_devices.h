#pragma once
// Tabelle der Master-Devices, die in dieser Firmware stecken (Reihenfolge = Vorrang bei Konflikten beim Start).
#include "master_registry.h"

namespace lin_bus_adapter {

const MasterTable &master_device_table();

}  // namespace lin_bus_adapter
