#pragma once
// Dometic-Kühlschrank der 10er-Serie (RC 10 / RCL 10, CI-Bus). Aufbau-Stand: Das Gerät legt die LIN-Leitung fest (19200 8N1, enhanced),
// belegt die Frame-IDs 0x0B/0x0C und meldet sich in der Registry, sendet aber noch KEINE Frames. Das Protokoll wird zuerst am Gerät
// mit dem Debugger gelesen und bestätigt (docs/MASTER_HOWTO.md), danach kommt es hierher.
// Alle Gerätewerte sind fest im Quelltext (constexpr). Veränderbar ist nur der Schalter dom_rc10.enable.
#include "lin_master.h"
#include "lin_profile.h"
#include "master_registry.h"

namespace lin_bus_adapter {

class DometicFridge : public lin::MasterDevice {
 public:
  static constexpr const char *kId = "dom_rc10";
  static constexpr const char *kName = "Dometic RC 10";
  static constexpr const char *kVersion = "0.0.1";
  // 19200 Baud 8N1, enhanced, Break 13,5 Bit. Aus der Dokumentation (docs/CIBUS_DOMETIC.md), noch nicht am Gerät bestätigt.
  static constexpr lin::LinProfile kProfile{19200, 1, lin::Checksum::ENHANCED, 135, 0};
  static constexpr uint64_t kFrameIds = lin::ids({0x0B, 0x0C});

  lin::MASTER_DEVICE type() const override { return lin::MASTER_DEVICE::DEVICE; }
  const char *name() const override { return kId; }
  // next() bleibt vorerst leer (Basisklasse): kein Busverkehr, bis das Protokoll steht.
};

static_assert(master_id_valid(DometicFridge::kId), "DometicFridge::kId: 1..8 characters a-z 0-9 _ (cfg key <id>.enable <= 15 characters)");

const MasterDeviceDesc &dometic_rc10_desc();

}  // namespace lin_bus_adapter
