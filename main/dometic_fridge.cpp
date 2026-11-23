#include "dometic_fridge.h"

namespace lin_bus_adapter {

namespace {
lin::MasterDevice *create() { return new DometicFridge(); }
}  // namespace

const MasterDeviceDesc &dometic_rc10_desc() {
  static const MasterDeviceDesc d{DometicFridge::kId, DometicFridge::kName, DometicFridge::kVersion, DometicFridge::kProfile,
                                  DometicFridge::kFrameIds, &create, /*discovery=*/nullptr};
  return d;
}

}  // namespace lin_bus_adapter
