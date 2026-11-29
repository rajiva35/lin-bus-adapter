#pragma once
// Tabelle der Slave-Devices, die in dieser Firmware stecken (Reihenfolge = Vorrang, wenn beim Start mehrere eingeschaltet sind).
#include "slave_registry.h"

namespace lin_bus_adapter {

const SlaveTable &slave_device_table();

}  // namespace lin_bus_adapter
