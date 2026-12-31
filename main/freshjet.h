// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)


#pragma once
// BT-Device „freshjet“: Dachklimaanlage Dometic FreshJet FJX / FJZ, feste und verschlüsselte BLE-Verbindung (Art CONNECT).
// Werte abonnieren, Befehle senden, MQTT mit Home-Assistant-Discovery und RS485 (CA, Adresse 3). Einzelheiten: docs/BT_FRESHJET.md
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "bt_host.h"
#include "bt_registry.h"
#include "freshjet_proto.h"
#include "master_device_mqtt.h"
#include "rs485_device.h"

namespace lin_bus_adapter {

class FreshJet : public BtDevice, public Rs485Device, public MqttDevice {
 public:
  static constexpr const char *kVersion = "1.0";
  static constexpr uint32_t kSetupMs = 30000;        // Koppeln und Suchen der Merkmale
  static constexpr uint32_t kSubscribeGapMs = 200;   // Abstand der Abonnements
  static constexpr uint32_t kRefreshMs = 30000;      // alle Werte erneut abonnieren
  static constexpr uint32_t kStaleMs = 90000;        // Busfehler-Frist
  static constexpr uint32_t kLogSettleMs = 1000;     // Zustand ins Log, wenn so lange nichts Neues kam
  static constexpr uint32_t kRefetchMs = 1000;       // nach einem Befehl den Wert erneut abonnieren (Bestätigung)
  static constexpr uint32_t kConfirmMs = 8000;       // ohne passende Meldung gilt der Befehl als gescheitert
  static constexpr int kMinC = 16, kMaxC = 31;

  enum Fn : uint8_t { FN_POWER = 0x10, FN_MODE = 0x11, FN_TARGET = 0x12, FN_FAN = 0x13, FN_SLEEP = 0x14, FN_LIGHT_IN = 0x15, FN_LIGHT_OUT = 0x16, FN_LIMIT = 0x17, FN_ROOM = 0x18, FN_FAN_PCT = 0x19 };

  // Wunsch (beliebiger Task): Parameter und Rohwert wie im Protokoll. Ergebnis: rs485_dev::…
  uint8_t request(uint8_t param, uint32_t value);
  void set_discovery(const AdapterDiscoveryConfig &cfg);  // für die Entität "Current limit" (erst bei Meldung)

  bool rs485_online() const override;
  bool rs485_bus_fault() const override { return bus_fault(); }
  uint8_t rs485_write_state() const override;
  uint8_t rs485_read(uint8_t fn, uint16_t *value) override;
  uint8_t rs485_write(uint8_t fn, uint8_t value) override;

  std::vector<std::string> command_suffixes() const override;
  void on_command(const std::string &suffix, const std::string &payload) override;
  void collect(bool full, std::vector<MqttOut> *out) override;

  const char *id() const override { return "freshjet"; }
  void configure(const std::vector<BtAddr> &macs, std::function<uint32_t()> now_ms) override;
  void on_connected(BtConn *c) override;
  void on_setup(const BtAddr &peer, bool ok, uint16_t write_handle, uint16_t notify_handle) override;
  void on_disconnected(const BtAddr &peer) override;
  void on_notify(const BtAddr &peer, uint16_t handle, const uint8_t *data, size_t len) override;
  void tick(uint32_t now_ms) override;
  bool bus_fault() const override { return live_.fault(now()); }

  bool ready() const;
  bool value(uint8_t param, uint32_t *v) const;  // false = noch nicht gemeldet
  std::string state_line() const;                // alle gemeldeten Werte, für das Log

 private:
  struct Wish {
    bool active = false, sent = false, tried = false;
    bool refetch = false;
    uint32_t value = 0, tried_ms = 0, sent_ms = 0;
  };
  bool online_locked() const;
  bool get_locked(uint8_t param, uint32_t *v) const;    // gemeldeter Wert
  bool shown_locked(uint8_t param, uint32_t *v) const;  // wie gemeldet, ein wartender Wunsch geht vor
  uint8_t request_locked(uint8_t param, uint32_t value);
  void drop_wish_locked(size_t i, bool ok);
  bool command_locked(const std::string &suffix, const std::string &payload);
  uint32_t now() const { return now_ ? now_() : 0; }
  std::string state_locked() const;

  mutable std::mutex mu_;
  std::function<uint32_t()> now_;
  bool forgotten_locked() const;
  uint32_t generation_ = 0;  // Stand von freshjet_forget() beim Start
  BtLiveness live_;
  BtConn *conn_ = nullptr;
  std::string mac_;
  bool ready_ = false, dirty_ = false, first_logged_ = false;
  uint16_t write_handle_ = 0, notify_handle_ = 0;
  uint32_t setup_deadline_ = 0, next_subscribe_ = 0, change_ms_ = 0;
  size_t index_ = 0;  // nächstes Abonnement
  uint32_t values_[kFjParams.size()] = {};
  uint16_t have_ = 0;  // Bit je Eintrag in kFjParams
  Wish wish_[kFjParams.size()];
  uint8_t write_state_ = RS485_WS_IDLE;
  bool failed_ = false;    // ein Wunsch der laufenden Gruppe ist gescheitert
  uint32_t last_write_ms_ = 0;
  bool wrote_ = false;
  std::map<std::string, std::string> published_;
  bool republish_ = false, limit_announced_ = false;
  bool disc_enabled_ = false;
  std::string disc_topic_, disc_payload_;
};

const BtDeviceDesc &freshjet_descriptor();
// Reset der Kopplung: wird freshjet.mac geleert ("cfg set freshjet.mac """, "cfg reset"), alle gespeicherten Schlüssel löschen. Das laufende Gerät trennt
// und koppelt bis zum Neustart nicht wieder. value = neuer Wert; name "" = alle Werte zurückgesetzt.
void freshjet_on_config(const std::string &name, const std::string &value, BtLink *link);
// Entitäten: aktiv mit Inhalt (die Strombegrenzung meldet das Gerät selbst an), inaktiv leer = entfernen
void freshjet_discovery(const AdapterDiscoveryConfig &cfg, const std::vector<BtAddr> &macs, std::vector<DiscoveryMessage> *out);

}  // namespace lin_bus_adapter
