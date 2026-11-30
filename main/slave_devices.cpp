// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "slave_devices.h"

#include "sdkconfig.h"
#include "version.h"  // TRUMA_INETBOX_VERSION (components/truma_inetbox)

namespace lin_bus_adapter {

namespace {

// Emulation der Truma iNet Box (Kennung inetbox, Gegenstück am CP Plus): 9600 8N2. Die Prüfsumme ist der Kconfig-Standard (LBA_TRUMA_LIN_CHECKSUM_V1 = classic, V2 = enhanced-np: Master-Frames
// mit der PID ohne Paritätsbits, Slave-Frames enhanced). Das Profil ist verbindlich: der Start des Geräts (main.cpp, start_slave) und der
// Observer neben dem Gerät benutzen es, slave.baud/stop/checksum gelten nicht für ein aktives Slave-Gerät.
const SlaveDeviceDesc kTruma = {
    "inetbox",
    "Truma iNet Box (CP Plus)",
    esphome::truma_inetbox::TRUMA_INETBOX_VERSION,
    {9600, 2, 8,
#ifdef CONFIG_LBA_TRUMA_LIN_CHECKSUM_V1
     SlaveChecksum::CLASSIC
#else
     SlaveChecksum::ENHANCED_NP
#endif
    }};
static_assert(slave_id_valid("inetbox"), "Kennung inetbox ungueltig");

}  // namespace

const SlaveTable &slave_device_table() {
  static const SlaveTable t = {
      &kTruma,
  };
  return t;
}

}  // namespace lin_bus_adapter
