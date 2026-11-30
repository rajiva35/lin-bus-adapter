// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
#include "boot_guard.h"

namespace lin_bus_adapter {

// Zähler der Fehlstarts in NVS (Namespace "lba_boot", Schlüssel "cnt", u8). Eigener Namespace, damit "cfg" und die Rolle unberührt bleiben.
// Bleibt über OTA erhalten, "factory-reset confirm" löscht ihn mit dem Rest.
class NvsBootStore : public BootStore {
 public:
  bool read_count(uint8_t *count) override;
  bool write_count(uint8_t count) override;
};

}  // namespace lin_bus_adapter
