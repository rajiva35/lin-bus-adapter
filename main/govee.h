// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// BT-Device „govee“: Govee-Thermometer/Hygrometer, bis zu 8, ohne Verbindung. Einige Modelle senden die Werte nur in der Scan-Antwort: solange
// dieses Gerät läuft, scannt der Adapter aktiv (BtDeviceDesc::active_scan).
//   MQTT  <base>/bt/govee/<Platz>/…     RS485  Ca, Adresse 8 (docs/BT_GOVEE.md)
#include <array>
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#include "bt_registry.h"

namespace lin_bus_adapter {

// Werte stehen auch in RS485 (Ca, Feld Modell); Zahlen nie ändern.
enum class GoveeModel : uint8_t { H5075 = 1, H5074 = 2, H510X = 3, H5179 = 4 };
const char *govee_model_name(GoveeModel m);

struct GoveeRecord {
  int16_t temp_c100 = 0;
  uint16_t hum_c100 = 0;  // 0,01 %
  uint8_t batt_pct = 0;
  GoveeModel model = GoveeModel::H5075;
};
// Reiner Dekoder: alle Herstellerdaten-Strukturen des Pakets werden geprüft. false = kein Govee-Messpaket.
bool govee_decode_adv(const std::vector<uint8_t> &adv, GoveeRecord *out);

class GoveeDevice : public BtDevice, public Rs485Device, public MqttDevice {
 public:
  static constexpr const char *kId = "govee";
  static constexpr const char *kName = "Govee thermometer";
  static constexpr const char *kVersion = "1.0";
  static constexpr size_t kMaxSensors = kBtMaxMacs;
  static constexpr uint32_t kPublishMs = 10000;
  static constexpr uint32_t kStaleMs = 10u * 60u * 1000u;

  void set_publish_interval_s(long s) { publish_ms_ = static_cast<uint32_t>(s < 1 ? 1 : s > 3600 ? 3600 : s) * 1000u; }

  // RS485 (Ca): Funktion = 0x10 + Platz*16 + Feld
  static constexpr uint8_t kFnBase = 0x10, kFnPerSlot = 16;
  enum Field : uint8_t { F_ALL = 0, F_TEMP, F_HUM, F_BATT, F_RSSI, F_AGE, F_MODEL, kFieldCount };
  bool rs485_online() const override;
  bool rs485_bus_fault() const override { return bus_fault(); }
  uint8_t rs485_write_state() const override { return 0; }
  uint8_t rs485_read(uint8_t, uint16_t *) override { return rs485_dev::UNKNOWN_FUNCTION; }
  uint8_t rs485_write(uint8_t fn, uint8_t) override { return fn >= kFnBase ? rs485_dev::BAD_PARAM : rs485_dev::UNKNOWN_FUNCTION; }
  uint8_t rs485_read_bytes(uint8_t fn, std::vector<uint8_t> *out) override;

  const char *id() const override { return kId; }
  void configure(const std::vector<BtAddr> &macs, std::function<uint32_t()> now_ms) override;
  void on_advert(const BtAdvert &a) override;
  bool bus_fault() const override;
  std::vector<std::string> command_suffixes() const override { return {}; }
  void on_command(const std::string &, const std::string &) override {}
  void collect(bool full, std::vector<MqttOut> *out) override;

 private:
  struct Slot {
    BtAddr mac;
    GoveeRecord rec;
    bool valid = false, pub_any = false;
    int8_t rssi = 0;
    uint32_t seen_ms = 0, rev = 0, pub_rev = 0, pub_ms = 0;
    int last_fault = -1;
    bool force = false;  // nach dem Verbinden: unabhängig von Zähler und Intervall senden
  };
  size_t next_ = 0;  // Platz, mit dem die nächste Ausgabe beginnt (reihum)
  uint32_t now() const { return now_ ? now_() : 0; }
  mutable std::mutex mu_;
  std::function<uint32_t()> now_;
  std::vector<Slot> slots_;
  std::array<BtLiveness, kMaxSensors> live_;
  uint32_t publish_ms_ = kPublishMs;
};

void govee_discovery(const AdapterDiscoveryConfig &cfg, const std::vector<BtAddr> &macs, std::vector<DiscoveryMessage> *out);
const BtDeviceDesc &govee_descriptor();

}  // namespace lin_bus_adapter
