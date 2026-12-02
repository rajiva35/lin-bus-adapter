// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Alde-Heizung am CI-Bus (Compact 3020 und 3030 Plus) als Master-Device. Ein Code, zwei Descriptoren (alde_3020, alde_3030p): Sie belegen dieselben
// Frame-IDs (0x1A, 0x1B) und schließen sich deshalb in der Registry gegenseitig aus. Das Byte-Layout steht in alde_proto.* (reine Funktionen),
// der Bus-Ablauf hier. Alle Gerätewerte sind fest im Quelltext (constexpr). Veränderbar ist nur der Schalter dev.<id>.
//
// Ablauf (Master-Task, nie blockierend):
//   Anmelden:  solange das Gerät offline ist (auch vor dem ersten Lesen), geht jedem Statuslesen der Anmeldeframe 0x3C voraus (docs/ALDE_CI.md).
//              Die 3030 Plus nimmt Steuerframes sonst nicht an; für die 3020 ist die Function-ID 0x0001 eine Annahme.
//   Lesen:     alle kPollMs ein Slot "0x1B lesen". kOfflineAfter Fehler in Folge = offline, der erste gültige Frame = wieder online.
//   Schreiben: Der Steuerframe 0x1A trägt den GANZEN Wunschzustand. Deshalb nie ohne frisch gelesenen Status: Befehle werden vorgemerkt und
//              zusammengefasst, dann ein frischer Statuslesen-Slot (alle nicht geänderten Werte und die nicht schreibbaren Bits kommen aus ihm),
//              danach ein Slot mit dem Steuerframe, kSettleMs später (ohne den Bus zu blockieren) das Rücklesen. Weicht der Status vom Ziel ab,
//              wird der Frame wiederholt (höchstens kWriteTries). Es gibt keinen Heartbeat: gesendet wird nur auf Befehl.
//   Offline:   Befehle werden sofort abgelehnt.
// RS485 (Befehl CM): wie beim Dometic, derselbe Wunsch und dieselbe Zustandsmaschine; das Ergebnis steht im Schreibstatus (Meta-Funktion 0x03).
// Threads: next()/on_done() im Master-Task, die MqttDevice-Methoden in der Main-Loop, die Rs485Device-Methoden im RS485-Task; Zustand hinter mu_.
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "alde_proto.h"
#include "lin_master.h"
#include "lin_profile.h"
#include "master_device_mqtt.h"
#include "master_device_rs485.h"
#include "master_registry.h"

namespace lin_bus_adapter {

class AldeCi : public lin::MasterDevice, public MqttDevice, public Rs485Device {
 public:
  static constexpr const char *kId3020 = "alde_3020";
  static constexpr const char *kId3030P = "alde_3030p";
  static constexpr const char *kName3020 = "Alde Compact 3020";
  static constexpr const char *kName3030P = "Alde Compact 3030 Plus";
  static constexpr const char *kVersion = "0.1.0";
  static constexpr uint8_t kRs485Id3020 = 2;   // feste Adressen für #:CM (nie ändern)
  static constexpr uint8_t kRs485Id3030P = 3;
  // RS485-Funktionen (ab 0x10, docs/RS485.md)
  static constexpr uint8_t kFnPanel = 0x10;      // lesen/schreiben: 0 aus, 1 an
  static constexpr uint8_t kFnSetpoint = 0x11;   // lesen/schreiben: Sollwert Zone 1, (T-5)*2 = 0..50 (lesen: 0xFFFF = kein gültiger Wert)
  static constexpr uint8_t kFnGas = 0x12;        // lesen/schreiben: 0 aus, 1 an
  static constexpr uint8_t kFnPower = 0x13;      // lesen/schreiben: Strom 0..3 kW
  static constexpr uint8_t kFnWater = 0x14;      // lesen/schreiben: 0 aus, 1 normal, 2 boost, 3 auto (nur 3020)
  static constexpr uint8_t kFnStatus = 0x15;     // lesen: Statuswort (alde::status_word)
  static constexpr uint8_t kFnSetpoint2 = 0x16;  // nur 3020: wie kFnSetpoint für Zone 2
  static constexpr uint8_t kFnAcAuto = 0x17;     // nur 3020: 0 aus, 1 an
  // 19200 Baud 8N1, enhanced, Break 13,5 Bit (Annahme: die Referenzprojekte senden ein längeres Break, ob 13,5 Bit genügt, ist am Gerät zu prüfen)
  static constexpr lin::LinProfile kProfile{19200, 1, lin::Checksum::ENHANCED, 135, 0};
  static constexpr uint64_t kFrameIds = lin::ids({alde::kIdControl, alde::kIdInfo});

  static constexpr uint32_t kPollMs = 1000;      // Abstand der Statuslesungen
  static constexpr uint32_t kSettleMs = 300;     // Pause zwischen Steuerframe und Rücklesen (Annahme, das 3030-Skript wartet 0,3 s)
  static constexpr uint32_t kDiagSettleMs = 50;  // Pause nach dem Anmeldeframe (wie das 3030-Skript)
  static constexpr uint8_t kOfflineAfter = 3;    // Fehler in Folge bis "offline"
  static constexpr uint8_t kWriteTries = 3;      // Versuche je Schreibauftrag
  static constexpr uint8_t kPrioWrite = 50;      // kleiner = früher
  static constexpr uint8_t kPrioStatus = 100;
  static constexpr size_t kMaxResults = 16;

  AldeCi(alde::Variant v, const char *id);

  lin::MASTER_DEVICE type() const override { return lin::MASTER_DEVICE::DEVICE; }
  const char *name() const override { return id_; }
  bool next(uint32_t now_ms, lin::Slot *out) override;
  void on_done(const lin::Slot &slot, const lin::Result *results, size_t n, uint32_t now_ms) override;

  std::vector<std::string> command_suffixes() const override;
  void on_command(const std::string &suffix, const std::string &payload) override;
  void collect(bool full, std::vector<MqttOut> *out) override;

  // Rs485Device
  bool rs485_online() const override { return online(); }
  bool rs485_bus_fault() const override { return bus_fault(); }
  uint8_t rs485_write_state() const override;
  uint8_t rs485_read(uint8_t fn, uint16_t *value) override;
  uint8_t rs485_write(uint8_t fn, uint8_t value) override;

  // Zustand (Tests, Diagnose)
  bool online() const;
  bool has_status() const;
  alde::Status status() const;
  alde::Variant variant() const { return variant_; }

 private:
  enum class Phase : uint8_t { IDLE, PRE_READ, WRITE, VERIFY };

  static lin::Request status_request();
  static lin::Request control_request(const uint8_t data[8]);
  lin::Request diag_request() const;
  lin::Slot poll_slot(uint8_t prio, uint32_t due_ms) const;  // mit vorgeschaltetem Anmeldeframe, solange das Gerät offline ist
  void handle_status(const lin::Result &r);  // mu_ gehalten
  void add_result(const std::string &line);  // mu_ gehalten
  void finish_sources(std::vector<std::string> *src, const char *error);  // mu_ gehalten: OK (error == nullptr) oder ERROR je Befehl
  void finish_rs485(bool *flag, bool ok);    // mu_ gehalten (Muster wie beim Dometic)
  void finish_all(const char *error);        // mu_ gehalten: schließt den laufenden Auftrag ab (MQTT und RS485), phase_ = IDLE
  bool queue(const alde::Want &w, const std::string &src, bool rs485, std::string *why);  // mu_ gehalten
  std::string path(const std::string &suffix) const { return std::string("master/") + id_ + "/" + suffix; }

  const alde::Variant variant_;
  const alde::Caps caps_;
  const char *id_;
  mutable std::mutex mu_;
  Phase phase_ = Phase::IDLE;
  bool have_deadline_ = false;
  uint32_t next_poll_ms_ = 0;
  uint32_t verify_due_ms_ = 0;
  uint8_t fails_ = 0;
  bool have_status_ = false;
  bool online_ = false;
  alde::Status st_;
  alde::Want pending_, active_;
  std::vector<std::string> pending_src_, active_src_;  // Befehls-Topics (path), für command_result
  bool pending_rs485_ = false, active_rs485_ = false;
  uint8_t wstate_ = RS485_WS_IDLE;
  alde::Target target_;
  uint8_t tries_ = 0;
  lin::Slot write_slot_;
  std::deque<std::string> results_;
  std::string last_state_, last_avail_;
};

static_assert(master_id_valid(AldeCi::kId3020), "AldeCi::kId3020: 1..11 characters a-z 0-9 _ (cfg key dev.<id> <= 15 characters)");
static_assert(master_id_valid(AldeCi::kId3030P), "AldeCi::kId3030P: 1..11 characters a-z 0-9 _ (cfg key dev.<id> <= 15 characters)");

const MasterDeviceDesc &alde_3020_desc();
const MasterDeviceDesc &alde_3030p_desc();
// Home-Assistant-Discovery (alde_discovery.cpp)
void alde_3020_discovery(const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out);
void alde_3030p_discovery(const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out);

}  // namespace lin_bus_adapter
