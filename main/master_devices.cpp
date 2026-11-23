#include "master_devices.h"

#include "dometic_fridge.h"

namespace lin_bus_adapter {

const MasterTable &master_device_table() {
  static const MasterTable t = {
      &dometic_rc10_desc(),
  };
  return t;
}

}  // namespace lin_bus_adapter
