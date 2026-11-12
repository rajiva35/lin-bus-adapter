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
