// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// BT-Devices „cooler_c44“ und „cooler_c69“: Truma-Kühlboxen mit fester BLE-Verbindung (Art CONNECT, ein Verbindungsplatz je Gerät).
//   MQTT  <base>/bt/<id>/…            RS485 CA, Adresse 1 (C44) bzw. 2 (C69)          Einzelheiten: docs/BT_COOLER.md
// Befehle (MQTT, RS485) legen nur einen Wunsch ab (beliebiger Task); gesendet wird aus tick() (Main-Loop). Ein Wunsch gilt erst als erledigt, wenn eine
// Statusmeldung ihn zeigt, sonst nach 8 s als gescheitert. Ein Sollwert bei ausgeschalteter Box wird vorgemerkt und erst nach dem Einschalten gesendet (ein
// Sollwert an eine ausgeschaltete Box bringt sie laut Quelle in den Eingabemodus, ein folgendes EIN ginge verloren).
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "bt_cooler_proto.h"
#include "bt_registry.h"

namespace lin_bus_adapter {

class TrumaCooler : public BtDevice, public Rs485Device, public MqttDevice {
 public:
  static constexpr const char *kVersion = "1.0";
  static constexpr uint32_t kDefaultPollS = 10;       // <id>.poll ändert das
  static constexpr uint32_t kSubscribeRetryMs = 1000;
  static constexpr uint32_t kFirstPollMs = 1000;      // nach dem Einschalten der Meldungen bzw. nach einem Befehl
  static constexpr uint32_t kFollowUpMs = 1500;       // Abfragen, solange eine Bestätigung aussteht
  static constexpr uint32_t kWriteGapMs = 300;
  static constexpr uint32_t kTurboResetMs = 500;      // C44: nach EIN ein Turbo-AUS (Verhalten der Quelle)
  static constexpr uint32_t kConfirmMs = 8000;

  enum Fn : uint8_t { FN_POWER = 0x10, FN_SET1 = 0x11, FN_SET2 = 0x12, FN_TEMP1 = 0x13, FN_TEMP2 = 0x14, FN_COMPRESSOR = 0x15, FN_TURBO = 0x16, FN_RAW = 0x20 };

  explicit TrumaCooler(CoolerModel m) : model_(m) {}
  void set_poll_interval_s(long s);
  uint32_t poll_interval_ms() const { return poll_ms_; }
  uint32_t stale_ms() const { return poll_ms_ * 3 > BtLiveness::kStaleMs ? poll_ms_ * 3 : BtLiveness::kStaleMs; }

  // Wünsche (beliebiger Task). Ergebnis: rs485_dev::…
  uint8_t request_power(bool on);
  uint8_t request_setpoint(size_t zone, int celsius);
  uint8_t request_turbo(bool on);

  const char *id() const override { return model_ == CoolerModel::C44 ? "cooler_c44" : "cooler_c69"; }
  void configure(const std::vector<BtAddr> &macs, std::function<uint32_t()> now_ms) override;
  void on_connected(BtConn *c) override;
  void on_disconnected(const BtAddr &peer) override;
  void on_notify(const BtAddr &peer, uint16_t handle, const uint8_t *data, size_t len) override;
  void tick(uint32_t now_ms) override;
  bool bus_fault() const override { return live_.fault(now()); }

  bool rs485_online() const override;
  bool rs485_bus_fault() const override { return bus_fault(); }
  uint8_t rs485_write_state() const override;
  uint8_t rs485_read(uint8_t fn, uint16_t *value) override;
  uint8_t rs485_write(uint8_t fn, uint8_t value) override;
  uint8_t rs485_read_bytes(uint8_t fn, std::vector<uint8_t> *out) override;

  std::vector<std::string> command_suffixes() const override;
  void on_command(const std::string &suffix, const std::string &payload) override;
  void collect(bool full, std::vector<MqttOut> *out) override;

 private:
  struct Wish {
    bool active = false;
    bool sent = false;
    bool tried = false;  // ab dem ersten Sendeversuch läuft die Frist
    int value = 0;
    uint32_t tried_ms = 0;
  };
  uint32_t now() const { return now_ ? now_() : 0; }
  size_t zones() const { return model_ == CoolerModel::C69 ? 2 : 1; }
  bool online_locked() const { return conn_ != nullptr && have_status_; }
  bool write_locked(const CoolerFrame &f, uint32_t t);
  bool waiting_locked() const;  // ein gesendeter oder versuchter Wunsch wartet
  void settle_locked();         // Schreibstatus nach dem Wegfall eines Wunschs
  void set_wish_locked(Wish *w, int value);
  bool send_wish_locked(Wish *w, const CoolerFrame &f, uint32_t t);

  const CoolerModel model_;
  mutable std::mutex mu_;
  std::function<uint32_t()> now_;
  BtLiveness live_;
  std::atomic<uint32_t> poll_ms_{kDefaultPollS * 1000};
  BtConn *conn_ = nullptr;
  bool subscribed_ = false;
  bool have_status_ = false;
  CoolerStatus st_;
  std::vector<uint8_t> raw_;
  Wish power_, turbo_, set_[2];
  uint8_t write_state_ = RS485_WS_IDLE;
  bool failed_ = false;  // ein Wunsch der laufenden Gruppe ist gescheitert
  uint32_t next_subscribe_ms_ = 0, next_poll_ms_ = 0, last_write_ms_ = 0;
  bool wrote_ = false;
  bool reset_due_ = false;
  uint32_t reset_at_ms_ = 0;
  std::map<std::string, std::string> published_;
  bool republish_ = false;  // ein abgewiesener Befehl: den Stand erneut melden, damit die Oberfläche zurückspringt
};

const BtDeviceDesc &cooler_c44_descriptor();
const BtDeviceDesc &cooler_c69_descriptor();
void cooler_c44_discovery(const AdapterDiscoveryConfig &cfg, const std::vector<BtAddr> &macs, std::vector<DiscoveryMessage> *out);
void cooler_c69_discovery(const AdapterDiscoveryConfig &cfg, const std::vector<BtAddr> &macs, std::vector<DiscoveryMessage> *out);

}  // namespace lin_bus_adapter
