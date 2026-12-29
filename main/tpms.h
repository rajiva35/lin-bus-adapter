// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// BT-Device „tpms“: bis zu 8 Reifendrucksensoren, passiv (Art ADVERTISE, kein Verbindungsplatz). Formate siehe tpms_proto.h; sie dürfen gemischt sein und
// werden je Werbepaket erkannt. Die MACs stehen in tpms.mac; die Reihenfolge dort legt den Platz 1..8 fest (die Radposition benennt man in Home Assistant).
//   MQTT  <base>/bt/tpms/<Platz>/…  (pressure in bar, temperature, battery_voltage, rssi, format, bus_fault)
//   RS485 Ca, Adresse 2 (nur Daten): Funktion 0x10 + Platz * 16 + Feld (docs/BT_TPMS.md)
// Ein Platz gilt als gestört, wenn 30 Minuten lang kein gültiges Werbepaket kam (im Stand senden die Sensoren selten).
#include <mutex>
#include <string>
#include <vector>

#include "bt_registry.h"
#include "tpms_proto.h"

namespace lin_bus_adapter {

class TpmsDevice : public BtDevice, public Rs485Device, public MqttDevice {
 public:
  static constexpr const char *kId = "tpms";
  static constexpr const char *kName = "Tire pressure sensors";
  static constexpr const char *kVersion = "1.0";
  static constexpr size_t kMaxSensors = kBtMaxMacs;
  static constexpr uint32_t kStaleMs = 30u * 60u * 1000u;
  static constexpr uint32_t kPublishMs = 10000;  // je Platz höchstens alle 10 s neue Werte nach MQTT; tpms.interval ändert das
  void set_publish_interval_s(long s) { publish_ms_ = static_cast<uint32_t>(s < 1 ? 1 : s > 3600 ? 3600 : s) * 1000u; }
  uint32_t publish_interval_ms() const { return publish_ms_; }

  enum Field : uint8_t {
    F_ALL = 0,     // 10 Byte: Druck, Temperatur, Akku, RSSI, Alter, Format
    F_PRESS = 1,   // uint16, 0,01 bar (Überdruck)
    F_TEMP = 2,    // int16, 0,01 °C
    F_BATT = 3,    // uint16, mV
    F_RSSI = 4,    // int8, dBm
    F_AGE = 5,     // uint16, Sekunden seit dem letzten Werbepaket (höchstens 65534)
    F_FORMAT = 6,  // uint8, TpmsFormat
  };
  static constexpr uint8_t kFnBase = 0x10;
  static constexpr uint8_t kFnPerSlot = 16;
  static constexpr uint8_t kFieldCount = 7;
  static constexpr size_t kAllBytes = 10;
  static constexpr uint8_t fn(size_t slot, Field f) { return static_cast<uint8_t>(kFnBase + slot * kFnPerSlot + f); }

  // BtDevice
  const char *id() const override { return kId; }
  void configure(const std::vector<BtAddr> &macs, std::function<uint32_t()> now_ms) override;
  void on_advert(const BtAdvert &a) override;
  bool bus_fault() const override;

  // Rs485Device (nur Lesen)
  bool rs485_online() const override;
  bool rs485_bus_fault() const override { return bus_fault(); }
  uint8_t rs485_write_state() const override { return 0; }
  uint8_t rs485_read(uint8_t fn, uint16_t *value) override;
  uint8_t rs485_write(uint8_t fn, uint8_t value) override;
  uint8_t rs485_read_bytes(uint8_t fn, std::vector<uint8_t> *out) override;

  // MqttDevice (nur Werte)
  std::vector<std::string> command_suffixes() const override { return {}; }
  void on_command(const std::string &, const std::string &) override {}
  void collect(bool full, std::vector<MqttOut> *out) override;

 private:
  struct Slot {
    BtAddr mac;
    bool valid = false;
    TpmsRecord rec;
    int8_t rssi = 0;
    uint32_t seen_ms = 0;
    uint32_t rev = 0, pub_rev = 0;
    uint32_t pub_ms = 0;
    bool pub_any = false;
    int last_fault = -1;
    bool force = false;  // nach dem Verbinden: unabhängig von Zähler und Intervall senden
  };
  size_t next_ = 0;  // Platz, mit dem die nächste Ausgabe beginnt (reihum)
  uint32_t now() const { return now_ ? now_() : 0; }

  mutable std::mutex mu_;
  std::function<uint32_t()> now_;
  std::vector<Slot> slots_;
  BtLiveness live_[kMaxSensors];
  uint32_t publish_ms_ = kPublishMs;
  std::atomic<size_t> nslots_{0};
};

const BtDeviceDesc &tpms_descriptor();

// Discovery: je belegtem Platz ein Gerät in Home Assistant (Druck, Temperatur, Batterie, Signal, bus_fault); freie Plätze werden entfernt.
void tpms_discovery(const AdapterDiscoveryConfig &cfg, const std::vector<BtAddr> &macs, std::vector<DiscoveryMessage> *out);

}  // namespace lin_bus_adapter
