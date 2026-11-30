// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
#include "config.h"

namespace lin_bus_adapter {

// ConfigStore auf NVS (Namespace "lba_cfg", je Schlüssel ein String-Eintrag). Die NVS-Partition liegt außerhalb der OTA-Slots und
// übersteht deshalb Updates.
class NvsConfigStore : public ConfigStore {
 public:
  bool read(const std::string &key, std::string *value) override;
  bool write(const std::string &key, const std::string &value) override;
  bool remove(const std::string &key) override;
};

}  // namespace lin_bus_adapter
