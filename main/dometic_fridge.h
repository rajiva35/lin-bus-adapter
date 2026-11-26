#pragma once
// Dometic-Kühlschrank der 10er-Serie (RC 10 / RCL 10, CI-Bus). Das Gerät liest alle 2 s den Status (Frame 0x0C), meldet Zustand und
// Verfügbarkeit per MQTT und schreibt Änderungen (Frame 0x0B mit SYNC-Impuls) auf Befehl. Das Byte-Layout steht in dometic_proto.*
// (reine Funktionen), der Bus-Ablauf hier. Alle Gerätewerte sind fest im Quelltext (constexpr). Veränderbar ist nur der Schalter dev.dom_rc10.
//
// Ablauf (Master-Task, nie blockierend):
//   Lesen:     alle kPollMs ein Slot "0x0C lesen". kOfflineAfter Fehler in Folge = offline, der erste gültige Frame = wieder online.
//   Schreiben: Befehle (MQTT) werden vorgemerkt und zusammengefasst. Dann: frischer Statuslesen-Slot (die Versorgungsbits und alle nicht
//              geänderten Werte kommen aus ihm), danach EIN Slot: SYNC-Frame, kSettleMs, derselbe Frame ohne SYNC, kSettleMs, Status lesen.
//              Weicht der Status vom Ziel ab, wird der Slot wiederholt (höchstens kWriteTries). Ein Heartbeat (zyklisch 0x0B) gibt es nicht.
//   Offline:   Befehle werden sofort abgelehnt, es wird nie ohne frisch gelesenen Status geschrieben.
// Threads: next()/on_done() im Master-Task, die MqttDevice-Methoden in der Main-Loop; der gemeinsame Zustand liegt hinter mu_.
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "dometic_proto.h"
#include "lin_master.h"
#include "lin_profile.h"
#include "master_device_mqtt.h"
#include "master_registry.h"

namespace lin_bus_adapter {

class DometicFridge : public lin::MasterDevice, public MqttDevice {
 public:
  static constexpr const char *kId = "dom_rc10";
  static constexpr const char *kName = "Dometic RC 10";
  static constexpr const char *kVersion = "0.1.0";
  // 19200 Baud 8N1, enhanced, Break 13,5 Bit (docs/CIBUS_DOMETIC.md).
  static constexpr lin::LinProfile kProfile{19200, 1, lin::Checksum::ENHANCED, 135, 0};
  static constexpr uint64_t kFrameIds = lin::ids({dometic::kIdControl, dometic::kIdStatus});

  static constexpr uint32_t kPollMs = 2000;   // Abstand der Statuslesungen
  static constexpr uint32_t kSettleMs = 40;   // Pause nach dem SYNC-Frame und vor dem Rücklesen
  static constexpr uint8_t kOfflineAfter = 3;  // Fehler in Folge bis "offline"
  static constexpr uint8_t kWriteTries = 3;    // Versuche je Schreibauftrag
  static constexpr uint8_t kPrioWrite = 50;    // kleiner = früher
  static constexpr uint8_t kPrioStatus = 100;
  static constexpr size_t kMaxResults = 16;

  lin::MASTER_DEVICE type() const override { return lin::MASTER_DEVICE::DEVICE; }
  const char *name() const override { return kId; }
  bool next(uint32_t now_ms, lin::Slot *out) override;
  void on_done(const lin::Slot &slot, const lin::Result *results, size_t n, uint32_t now_ms) override;

  std::vector<std::string> command_suffixes() const override;
  void on_command(const std::string &suffix, const std::string &payload) override;
  void collect(bool full, std::vector<MqttOut> *out) override;

  // Zustand (Tests, Diagnose)
  bool online() const;
  bool has_status() const;
  dometic::Status status() const;

 private:
  enum class Phase : uint8_t { IDLE, PRE_READ, WRITE };

  static lin::Request status_request();
  static lin::Request control_request(const uint8_t data[8]);
  void handle_status(const lin::Result &r);          // mu_ gehalten
  void add_result(const std::string &line);          // mu_ gehalten
  void finish_sources(std::vector<std::string> *src, const char *error);  // mu_ gehalten: OK (error == nullptr) oder ERROR je Befehl
  static std::string path(const std::string &suffix) { return std::string("master/") + kId + "/" + suffix; }

  mutable std::mutex mu_;
  Phase phase_ = Phase::IDLE;
  bool have_deadline_ = false;
  uint32_t next_poll_ms_ = 0;
  uint8_t fails_ = 0;
  bool have_status_ = false;
  bool online_ = false;
  dometic::Status st_;
  dometic::Want pending_, active_;
  std::vector<std::string> pending_src_, active_src_;  // Befehls-Topics (path), für command_result
  dometic::Target target_;
  uint8_t tries_ = 0;
  lin::Slot write_slot_;
  std::deque<std::string> results_;
  std::string last_state_, last_avail_;
};

static_assert(master_id_valid(DometicFridge::kId), "DometicFridge::kId: 1..11 characters a-z 0-9 _ (cfg key dev.<id> <= 15 characters)");

const MasterDeviceDesc &dometic_rc10_desc();
// Home-Assistant-Discovery (dometic_discovery.cpp)
void dometic_rc10_discovery(const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out);

}  // namespace lin_bus_adapter
