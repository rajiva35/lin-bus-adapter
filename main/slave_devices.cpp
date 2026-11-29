#include "slave_devices.h"

#include "sdkconfig.h"
#include "version.h"  // TRUMA_INETBOX_VERSION (components/truma_inetbox)

namespace lin_bus_adapter {

namespace {

// Truma iNet Box (CP Plus): 9600 8N2. Die Prüfsumme ist der Kconfig-Standard (LBA_TRUMA_LIN_CHECKSUM_V1/V2). Bis zum Umbau des Observers
// liest der Start des Geräts weiter slave.checksum/slave.observer/slave.baud/slave.stop (main.cpp, start_slave); das Profil hier beschreibt
// den Standard und ist die Anzeige für "slave list".
const SlaveDeviceDesc kTruma = {
    "truma",
    "Truma iNet Box (CP Plus)",
    esphome::truma_inetbox::TRUMA_INETBOX_VERSION,
    {9600, 2, 8,
#ifdef CONFIG_LBA_TRUMA_LIN_CHECKSUM_V1
     SlaveChecksum::CLASSIC
#else
     SlaveChecksum::ENHANCED
#endif
    }};
static_assert(slave_id_valid("truma"), "Kennung truma ungueltig");

}  // namespace

const SlaveTable &slave_device_table() {
  static const SlaveTable t = {
      &kTruma,
  };
  return t;
}

}  // namespace lin_bus_adapter
