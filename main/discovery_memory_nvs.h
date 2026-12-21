// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// DiscoveryMemoryStore im NVS. Eigener Namensraum: „cfg reset“ der Konfiguration lässt den Stand stehen, damit danach noch gelöscht werden kann.
#include "discovery_memory.h"

namespace lin_bus_adapter {

class NvsDiscoveryStore : public DiscoveryMemoryStore {
 public:
  bool load(std::vector<uint8_t> *blob) override;
  bool save(const std::vector<uint8_t> &blob) override;
};

}  // namespace lin_bus_adapter
