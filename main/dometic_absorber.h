// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Dometic-Absorberkühlschrank der 10er-Serie (RM 10 / RML 10, CI-Bus) als Master-Device dom_rm10. Eigenes Gerät neben dem Kompressor-Kühlschrank
// DometicFridge (dom_rc10): dieselben Frame-IDs (0x0B, 0x0C), aber ein anderes Byte-Layout, deshalb schließen sich beide (und die Thetford-Kühlschränke) in
// der Registry gegenseitig aus. Das Byte-Layout steht in dometic_absorber_proto.* (reine Funktionen), der Bus-Ablauf hier. Alle Gerätewerte sind fest im
// Quelltext (constexpr). Veränderbar ist nur der Schalter dev.dom_rm10. Quellen und offene Annahmen: docs/CIBUS_DOMETIC.md (Teil Absorber).
//
// Version 1 kann nur LESEN: Der Steuerframe 0x0B ist beim RM nirgends gelungen (docs/CIBUS_DOMETIC.md). Es gibt deshalb keine MQTT-Befehle,
// und alle RS485-Funktionen sind nur lesbar. Der Adapter sendet nie etwas außer dem Statusheader.
//
// Ablauf (Master-Task, nie blockierend):
//   Lesen:     alle kPollMs ein Slot "0x0C lesen". kOfflineAfter Fehler in Folge = offline, der erste gültige Frame = wieder online.
//   Prüfsumme: Enhanced ist der Anfang. Antwortet das Gerät mit falscher Prüfsumme (Status CHECKSUM) und war noch keine Antwort gültig, wechselt das Gerät zur
//              klassischen und zurück (sofort erneut lesen nach kRetryMs, je Variante einmal). Die erste gültige Antwort legt die Variante fest.
//              Das Leitungsprofil bleibt "enhanced" (nur der Standard).
//   Kein Weckheader, kein SYNC, kein Heartbeat: Die Quelle fragt nur den Status ab.
// RS485 (Befehl CM): lesen liefert den Stand der zyklischen Abfrage, schreiben gibt es nicht (BAD_PARAM).
// Threads: next()/on_done() im Master-Task, die MqttDevice-Methoden in der Main-Loop, die Rs485Device-Methoden im RS485-Task; Zustand hinter mu_.
#include <mutex>
#include <string>
#include <vector>

#include "dometic_absorber_proto.h"
#include "lin_master.h"
#include "lin_profile.h"
#include "master_device_mqtt.h"
#include "master_device_rs485.h"
#include "master_registry.h"

namespace lin_bus_adapter {

class DometicAbsorber : public lin::MasterDevice, public MqttDevice, public Rs485Device {
 public:
  static constexpr const char *kId = "dom_rm10";
  static constexpr const char *kName = "Dometic RM 10";
  static constexpr const char *kVersion = "0.1.0";
  static constexpr uint8_t kRs485Id = 6;  // feste Adresse für #:CM (nie ändern)
  // RS485-Funktionen (ab 0x10, docs/RS485.md), alle nur lesbar
  static constexpr uint8_t kFnPower = 0x10;   // 0 aus, 1 ein
  static constexpr uint8_t kFnMode = 0x11;    // 0 aus, 1 Auto, 2 Gas, 3 12 V, 4 230 V, 5 unbekannt
  static constexpr uint8_t kFnLevel = 0x12;   // Stufe 1..5 (0 = nicht plausibel gelesen)
  static constexpr uint8_t kFnSource = 0x13;  // genutzte Energiequelle: 0 keine, 1 Gas, 2 12 V, 3 230 V (Annahme)
  static constexpr uint8_t kFnStatus = 0x14;  // Statuswort (dometic_absorber::status_word)
  static constexpr uint8_t kFnError = 0x15;   // Fehlercode 0..255
  // 19200 Baud 8N1, enhanced, Break 13,5 Bit (Annahme wie beim RC 10, docs/CIBUS_DOMETIC.md). Das Profil gibt nur den Standard vor; die Prüfsumme der
  // Anfragen entscheidet das Gerät selbst (siehe oben), damit bleibt es mit anderen CI-Geräten (Alde) auf einer Leitung verträglich.
  static constexpr lin::LinProfile kProfile{19200, 1, lin::Checksum::ENHANCED, 135, 0};
  static constexpr uint64_t kFrameIds = lin::ids({dometic_absorber::kIdControl, dometic_absorber::kIdStatus});

  static constexpr uint32_t kPollMs = 1000;    // Abstand der Statuslesungen (Annahme; das RML-Projekt fragt alle 200 ms)
  static constexpr uint32_t kRetryMs = 500;    // erneuter Leseversuch nach einem Prüfsummenwechsel
  static constexpr uint8_t kOfflineAfter = 3;  // Fehler in Folge bis "offline"
  static constexpr uint8_t kPrioStatus = 100;

  lin::MASTER_DEVICE type() const override { return lin::MASTER_DEVICE::DEVICE; }
  const char *name() const override { return kId; }
  bool next(uint32_t now_ms, lin::Slot *out) override;
  void on_done(const lin::Slot &slot, const lin::Result *results, size_t n, uint32_t now_ms) override;

  // MqttDevice: nur Zustand, keine Befehle
  std::vector<std::string> command_suffixes() const override { return {}; }
  void on_command(const std::string &, const std::string &) override {}
  void collect(bool full, std::vector<MqttOut> *out) override;

  // Rs485Device
  bool rs485_online() const override { return online(); }
  bool rs485_bus_fault() const override { return bus_fault(); }
  uint8_t rs485_write_state() const override { return RS485_WS_IDLE; }
  uint8_t rs485_read(uint8_t fn, uint16_t *value) override;
  uint8_t rs485_write(uint8_t fn, uint8_t value) override;

  // Zustand (Tests, Diagnose)
  bool online() const;
  bool has_status() const;
  dometic_absorber::Status status() const;
  bool checksum_enhanced() const;  // Prüfsumme, die das Gerät gerade benutzt

 private:
  lin::Request status_request() const;       // mu_ gehalten (Prüfsumme)
  bool handle_status(const lin::Result &r);  // mu_ gehalten; true = Prüfsumme gewechselt (bald erneut lesen)

  mutable std::mutex mu_;
  bool have_deadline_ = false;
  uint32_t next_poll_ms_ = 0;
  uint8_t fails_ = 0;
  bool have_status_ = false;
  bool online_ = false;
  lin::Checksum cs_ = lin::Checksum::ENHANCED;
  bool cs_detected_ = false;  // eine Antwort war gültig: die Prüfsumme steht fest
  uint8_t cs_flips_ = 0;      // Wechsel ohne gültige Antwort (zählt bis 255)
  dometic_absorber::Status st_;
  std::string last_state_, last_avail_;
};

static_assert(master_id_valid(DometicAbsorber::kId), "DometicAbsorber::kId: 1..11 characters a-z 0-9 _ (cfg key dev.<id> <= 15 characters)");

const MasterDeviceDesc &dometic_rm10_desc();
// Home-Assistant-Discovery (dometic_absorber_discovery.cpp)
void dometic_rm10_discovery(const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out);

}  // namespace lin_bus_adapter
