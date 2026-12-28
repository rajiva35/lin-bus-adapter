// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)
#pragma once
// BT-Device „truma_lc“: Truma LevelControl (Art POLL: kurze Verbindung je Messung). Konfiguration, Werte, MQTT, RS485 (Ca 9) wie die
// anderen Gassensoren (gas_sensor.h); Protokoll in lc_proto.h, Beschreibung in docs/BT_GAS.md.
#include "gas_sensor.h"
#include "lc_proto.h"

namespace lin_bus_adapter {

class TrumaLcDevice : public GasDevice {
 public:
  static constexpr uint32_t kPollDefaultS = 600;
  static constexpr uint32_t kTriggerGapMs = 400;
  static constexpr uint32_t kMeasureWaitMs = 3000;
  static constexpr uint32_t kSessionMs = 30000;  // eine Messung dauert höchstens so lange
  static constexpr uint32_t kRetryMs = 60000;    // nach einem Fehlschlag
  static constexpr uint8_t kSilentFails = 3;     // so viele Fehlversuche in Folge: eine Warnung

  TrumaLcDevice() : GasDevice(kGasTrumaLc) { set_poll_s(kPollDefaultS); }
  void set_poll_s(long s);

  void on_advert(const BtAdvert &a) override;  // nur Signalstärke: die Werte kommen über die Verbindung
  bool wants_connection(const BtAddr &peer) override;
  void on_connected(BtConn *c) override;
  void on_gatt(const BtAddr &peer, bool ok, const uint8_t *data, size_t len) override;
  void on_disconnected(const BtAddr &peer) override;
  void on_connect_failed(const BtAddr &peer) override;
  bool poll_info(const BtAddr &peer, uint32_t now_ms, BtPollInfo *out) const override;
  void tick(uint32_t now_ms) override;

 private:
  enum class Step : uint8_t { IDLE, PASSWORD, INIT, GAP, GO, WAIT, READ };
  void fail(uint32_t now, const char *reason);  // Verbindung beenden, in kRetryMs erneut
  void count_failure(size_t slot, const char *reason);
  void measured(size_t slot, const GasReading &r);
  const char *step_reason() const;

  // Zustand der einen laufenden Messung; nur die Main-Loop greift zu.
  Step step_ = Step::IDLE;
  int slot_ = -1;
  BtConn *conn_ = nullptr;
  uint32_t step_ms_ = 0, start_ms_ = 0;
  uint8_t key_[5] = {};
  uint32_t poll_ms_ = kPollDefaultS * 1000u;
  std::array<uint32_t, kGasSlots> next_ms_{};
  std::array<bool, kGasSlots> scheduled_{};  // false = sofort fällig
  std::array<BtAddr, kGasSlots> addr_{};      // zuletzt benutzte Adresse je Platz (für die Meldungen)
  std::array<uint32_t, kGasSlots> ok_ms_{};   // Zeit der letzten Messung
  std::array<bool, kGasSlots> measured_{}, warned_{};
  std::array<uint8_t, kGasSlots> fails_{};    // Fehlversuche in Folge
};

const BtDeviceDesc &truma_lc_descriptor();

}  // namespace lin_bus_adapter
