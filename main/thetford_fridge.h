// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Thetford-Kühlschrank am CI-Bus (T2000 Kompressor und N4000 Absorber) als Master-Device. Ein Code, zwei Descriptoren (thet_t2000, thet_n4000):
// Sie belegen dieselben Frame-IDs (0x0B, 0x0C) und schließen sich deshalb in der Registry gegenseitig aus (ebenso mit dom_rc10). Das Byte-Layout
// steht in thetford_proto.* (reine Funktionen), der Bus-Ablauf hier. Alle Gerätewerte sind fest im Quelltext (constexpr). Veränderbar ist nur der
// Schalter dev.<id>. Quellen und offene Annahmen: docs/CIBUS_THETFORD.md.
//
// Ablauf (Master-Task, nie blockierend):
//   Wecken:    solange das Gerät offline ist (auch vor dem ersten Lesen), geht jedem Statuslesen ein Header ohne Daten (ID 0x00) voraus,
//              danach kWakeMs Pause (beide Quellen senden ihn vor dem ersten Lesen).
//   Lesen:     alle kPollMs ein Slot "0x0C lesen". kOfflineAfter Fehler in Folge = offline, der erste gültige Frame = wieder online.
//   Prüfsumme: Enhanced ist der Anfang. Antwortet das Gerät mit falscher Prüfsumme (Status CHECKSUM) und war noch keine Antwort gültig,
//              wechselt das Gerät zur klassischen und zurück (sofort erneut lesen nach kRetryMs, je Variante einmal). Die erste gültige
//              Antwort legt die Variante für Lesen und Schreiben fest. Das Leitungsprofil bleibt "enhanced" (nur der Standard).
//   Schreiben: Der Steuerframe 0x0B trägt den GANZEN Wunschzustand. Deshalb nie ohne frisch gelesenen Status: Befehle werden vorgemerkt und
//              zusammengefasst, dann ein frischer Statuslesen-Slot (alle nicht geänderten Werte kommen aus ihm), danach ein Slot mit dem
//              Steuerframe, kVerifyMs später (ohne den Bus zu blockieren) das Rücklesen. Weicht der Status vom Ziel ab, wird der Frame
//              wiederholt (höchstens kWriteTries). Es gibt keinen SYNC-Impuls und keinen Heartbeat: gesendet wird nur auf Befehl.
//   Offline:   Befehle werden sofort abgelehnt.
// RS485 (Befehl CM): wie beim Dometic, derselbe Wunsch und dieselbe Zustandsmaschine; das Ergebnis steht im Schreibstatus (Meta-Funktion 0x03).
// Threads: next()/on_done() im Master-Task, die MqttDevice-Methoden in der Main-Loop, die Rs485Device-Methoden im RS485-Task; Zustand hinter mu_.
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "lin_master.h"
#include "lin_profile.h"
#include "master_device_mqtt.h"
#include "master_device_rs485.h"
#include "master_registry.h"
#include "thetford_proto.h"

namespace lin_bus_adapter {

class ThetfordFridge : public lin::MasterDevice, public MqttDevice, public Rs485Device {
 public:
  static constexpr const char *kIdT2000 = "thet_t2000";
  static constexpr const char *kIdN4000 = "thet_n4000";
  static constexpr const char *kNameT2000 = "Thetford T2000";
  static constexpr const char *kNameN4000 = "Thetford N4000";
  static constexpr const char *kVersion = "0.1.0";
  static constexpr uint8_t kRs485IdT2000 = 4;  // feste Adressen für #:CM (nie ändern)
  static constexpr uint8_t kRs485IdN4000 = 5;
  // RS485-Funktionen (ab 0x10, docs/RS485.md). 0x17..0x19 gibt es nur beim N4000.
  static constexpr uint8_t kFnPower = 0x10;     // lesen/schreiben: 0 aus, 1 ein
  static constexpr uint8_t kFnNight = 0x11;     // lesen/schreiben: 0 aus, 1 an (Einschalten nur bei laufendem Gerät)
  static constexpr uint8_t kFnFridge = 0x12;    // lesen/schreiben: Stufe Kühlteil 1..5 (lesen: 0 = nicht plausibel)
  static constexpr uint8_t kFnFreezer = 0x13;   // lesen/schreiben: Stufe Gefrierfach 1..5 (lesen: 0 = nicht plausibel)
  static constexpr uint8_t kFnStatus = 0x14;    // lesen: Statuswort (thetford::status_word)
  static constexpr uint8_t kFnError = 0x15;     // lesen: Fehlercode 0..255
  static constexpr uint8_t kFnVoltage = 0x16;   // lesen: Bordspannung in 0,1 V (Byte 5)
  static constexpr uint8_t kFnMode = 0x17;      // N4000, lesen/schreiben: 0 aus, 1 Auto, 2 Gas, 3 12 V, 4 230 V (lesen: 5 = unbekannt)
  static constexpr uint8_t kFnDoor = 0x18;      // N4000, lesen/schreiben: Türheizung 0 aus, 1 an
  static constexpr uint8_t kFnAcVolt = 0x19;    // N4000, lesen: Netzspannung in V (Byte 4)
  // 19200 Baud 8N1, enhanced, Break 13,5 Bit (Annahme wie bei den übrigen CI-Geräten, docs/CIBUS_THETFORD.md). Das Profil gibt nur den Standard vor;
  // die Prüfsumme der Anfragen entscheidet das Gerät selbst (siehe oben), damit bleibt es mit anderen CI-Geräten (Alde) auf einer Leitung verträglich.
  static constexpr lin::LinProfile kProfile{19200, 1, lin::Checksum::ENHANCED, 135, 0};
  static constexpr uint64_t kFrameIds = lin::ids({thetford::kIdWake, thetford::kIdControl, thetford::kIdStatus});

  static constexpr uint32_t kPollMs = 5000;    // Abstand der Statuslesungen (beide Quellen: 5 s)
  static constexpr uint32_t kWakeMs = 200;     // Pause nach dem Weckheader (horchi: 0,2 s)
  static constexpr uint32_t kRetryMs = 500;    // erneuter Leseversuch nach einem Prüfsummenwechsel
  static constexpr uint32_t kVerifyMs = 1000;  // Pause zwischen Steuerframe und Rücklesen (Annahme)
  static constexpr uint8_t kOfflineAfter = 3;  // Fehler in Folge bis "offline"
  static constexpr uint8_t kWriteTries = 3;    // Versuche je Schreibauftrag
  static constexpr uint8_t kPrioWrite = 50;    // kleiner = früher
  static constexpr uint8_t kPrioStatus = 100;
  static constexpr size_t kMaxResults = 16;

  ThetfordFridge(thetford::Variant v, const char *id);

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
  thetford::Status status() const;
  thetford::Variant variant() const { return variant_; }
  bool checksum_enhanced() const;  // Prüfsumme, die das Gerät gerade benutzt

 private:
  enum class Phase : uint8_t { IDLE, PRE_READ, WRITE, VERIFY };

  lin::Request status_request() const;                   // mu_ gehalten (Prüfsumme)
  lin::Request control_request(const uint8_t data[8]) const;  // mu_ gehalten
  static lin::Request wake_request();
  lin::Slot poll_slot(uint8_t prio, uint32_t due_ms) const;   // mit vorgeschaltetem Weckheader, solange das Gerät offline ist; mu_ gehalten
  bool handle_status(const lin::Result &r);  // mu_ gehalten; true = Prüfsumme gewechselt (bald erneut lesen)
  void add_result(const std::string &line);  // mu_ gehalten
  void finish_sources(std::vector<std::string> *src, const char *error);  // mu_ gehalten: OK (error == nullptr) oder ERROR je Befehl
  void finish_rs485(bool *flag, bool ok);    // mu_ gehalten (Muster wie beim Dometic)
  void finish_all(const char *error);        // mu_ gehalten: schließt den laufenden Auftrag ab (MQTT und RS485), phase_ = IDLE
  bool night_needs_power(const thetford::Want &w) const;  // mu_ gehalten: Nacht einschalten bei (künftig) ausgeschaltetem Gerät
  std::string path(const std::string &suffix) const { return std::string("master/") + id_ + "/" + suffix; }

  const thetford::Variant variant_;
  const thetford::Caps caps_;
  const char *id_;
  mutable std::mutex mu_;
  Phase phase_ = Phase::IDLE;
  bool have_deadline_ = false;
  uint32_t next_poll_ms_ = 0;
  uint32_t verify_due_ms_ = 0;
  uint8_t fails_ = 0;
  bool have_status_ = false;
  bool online_ = false;
  lin::Checksum cs_ = lin::Checksum::ENHANCED;
  bool cs_detected_ = false;  // eine Antwort war gültig: die Prüfsumme steht fest
  uint8_t cs_flips_ = 0;      // Wechsel ohne gültige Antwort (zählt bis 255)
  thetford::Status st_;
  thetford::Want pending_, active_;
  std::vector<std::string> pending_src_, active_src_;  // Befehls-Topics (path), für command_result
  bool pending_rs485_ = false, active_rs485_ = false;
  uint8_t wstate_ = RS485_WS_IDLE;
  thetford::Target target_;
  uint8_t tries_ = 0;
  lin::Slot write_slot_;
  std::deque<std::string> results_;
  std::string last_state_, last_avail_;
};

static_assert(master_id_valid(ThetfordFridge::kIdT2000), "ThetfordFridge::kIdT2000: 1..11 characters a-z 0-9 _ (cfg key dev.<id> <= 15 characters)");
static_assert(master_id_valid(ThetfordFridge::kIdN4000), "ThetfordFridge::kIdN4000: 1..11 characters a-z 0-9 _ (cfg key dev.<id> <= 15 characters)");

const MasterDeviceDesc &thetford_t2000_desc();
const MasterDeviceDesc &thetford_n4000_desc();
// Home-Assistant-Discovery (thetford_discovery.cpp)
void thetford_t2000_discovery(const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out);
void thetford_n4000_discovery(const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out);

}  // namespace lin_bus_adapter
