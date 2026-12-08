// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "slave_devices.h"

#include "alde_ci.h"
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
    },
    SlaveKind::TX_STACK,
    1};  // RS485-Adresse für #:CS (nie ändern)
static_assert(slave_id_valid("inetbox"), "Kennung inetbox ungueltig");

// Alde-Heizung, interner Bus als reiner Empfänger (Art RX_ONLY, Beobachter einer zweiten Box in der Slave-Rolle). Dieselben Kennungen und Namen wie die CI-Master-Geräte:
// dev.<id> gilt dann in beiden Rollen (Master: CI-Master, Slave: Beobachter). Die Leitung ist je Modell verschieden: die 3020 HE sendet 9600 8N2, die 3030 Plus 9600 8N1
// (beide enhanced). Siehe docs/CIBUS_ALDE.md, Abschnitt 7.
const SlaveDeviceDesc kAlde3020 = {AldeCi::kId3020, AldeCi::kName3020, alde::kBusVersion, {9600, 2, 8, SlaveChecksum::ENHANCED}, SlaveKind::RX_ONLY, 2};  // RS485-Adresse für #:CS (nie ändern)
const SlaveDeviceDesc kAlde3030P = {AldeCi::kId3030P, AldeCi::kName3030P, alde::kBusVersion, {9600, 1, 8, SlaveChecksum::ENHANCED}, SlaveKind::RX_ONLY, 3};  // RS485-Adresse für #:CS (nie ändern)
static_assert(slave_id_valid(AldeCi::kId3020) && slave_id_valid(AldeCi::kId3030P), "Kennung der Alde-Geraete ungueltig");

// Debug-Slave (Kennung dbg_slave, Art RESPONDER): antwortet auf eingestellte Frame-IDs mit festen Daten, für die Entwicklung eines Masters mit zwei Adaptern am Bus.
// Die Leitung kommt aus slave.baud/slave.stop/slave.checksum (kein festes Profil, das hier ist nur ein Platzhalter), die Antworten aus "slave resp ...".
const SlaveDeviceDesc kDbgSlave = {"dbg_slave", "Debug slave (fixed responses)", "1.0", {9600, 2, 8, SlaveChecksum::ENHANCED}, SlaveKind::RESPONDER};
static_assert(slave_id_valid("dbg_slave"), "Kennung dbg_slave ungueltig");

}  // namespace

const SlaveTable &slave_device_table() {
  static const SlaveTable t = {
      &kTruma,
      &kAlde3020,
      &kAlde3030P,
      &kDbgSlave,
  };
  return t;
}

}  // namespace lin_bus_adapter
