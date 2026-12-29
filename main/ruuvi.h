// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// BT-Device „ruuvi“: liest die Werbepakete von bis zu 8 Ruuvi-Sensoren (Format 5 und 3) passiv mit (Art ADVERTISE, keine Verbindung, kein Verbindungsplatz).
// Die MACs stehen in ruuvi.mac (mit Komma getrennt); die Reihenfolge dort legt den Platz („Tag“) 1..8 fest, unter dem ein Sensor in MQTT und RS485 erscheint.
//   MQTT  <base>/bt/ruuvi/<Platz>/…  (temperature, humidity, pressure, battery_voltage, rssi, movement_counter, acceleration_x/y/z, tx_power, measurement_sequence, bus_fault)
//   RS485 Ca, Adresse 1 (nur Daten): Funktion 0x10 + Platz * 16 + Feld (docs/BT_RUUVI.md)
// Ein Platz gilt als gestört, wenn 30 s lang kein gültiges Werbepaket kam; der BT-Busfehler des Geräts ist die ODER-Verknüpfung aller Plätze.
#include <mutex>
#include <string>
#include <vector>

#include "bt_registry.h"
#include "ruuvi_proto.h"

namespace lin_bus_adapter {

class RuuviDevice : public BtDevice, public Rs485Device, public MqttDevice {
 public:
  static constexpr const char *kId = "ruuvi";
  static constexpr const char *kName = "Ruuvi sensors";
  static constexpr const char *kVersion = "1.0";
  static constexpr size_t kMaxTags = kBtMaxMacs;
  static constexpr uint32_t kPublishMs = 10000;  // Standard: je Tag höchstens alle 10 s neue Werte nach MQTT (die Sensoren senden etwa jede Sekunde); ruuvi.interval ändert das
  // Mindestabstand zwischen zwei Veröffentlichungen je Tag in Sekunden (1..3600, außerhalb wird begrenzt). Wirkt ab sofort.
  void set_publish_interval_s(long s) { publish_ms_ = static_cast<uint32_t>(s < 1 ? 1 : s > 3600 ? 3600 : s) * 1000u; }
  uint32_t publish_interval_ms() const { return publish_ms_; }

  // RS485: Funktion = 0x10 + Platz (0..7) * 16 + Feld
  enum Field : uint8_t {
    F_ALL = 0,    // alle Werte (21 Byte): Temperatur, Feuchte, Druck, Akku, Beschleunigung X Y Z, Bewegung, Laufnummer, Sendeleistung, RSSI, Alter
    F_TEMP = 1,   // int16, 0,01 °C
    F_HUM = 2,    // uint16, 0,01 %
    F_PRESS = 3,  // uint16, 0,1 hPa
    F_BATT = 4,   // uint16, mV
    F_MOVE = 5,   // uint8, Bewegungszähler
    F_RSSI = 6,   // int8, dBm
    F_AGE = 7,    // uint16, Sekunden seit dem letzten Werbepaket (höchstens 65534)
    F_ACC = 8,    // 3 x int16, mG (X, Y, Z)
    F_TX = 9,     // int8, dBm
    F_SEQ = 10,   // uint16, Laufnummer der Messung
  };
  static constexpr uint8_t kFnBase = 0x10;
  static constexpr uint8_t kFnPerTag = 16;
  static constexpr uint8_t kFieldCount = 11;
  static constexpr size_t kAllBytes = 21;
  static constexpr uint8_t fn(size_t slot, Field f) { return static_cast<uint8_t>(kFnBase + slot * kFnPerTag + f); }

  // BtDevice
  const char *id() const override { return kId; }
  void configure(const std::vector<BtAddr> &macs, std::function<uint32_t()> now_ms) override;
  void on_advert(const BtAdvert &a) override;
  bool bus_fault() const override;

  // Rs485Device (nur Lesen: das Gerät hat keine Einstellungen)
  bool rs485_online() const override;
  bool rs485_bus_fault() const override { return bus_fault(); }
  uint8_t rs485_write_state() const override { return 0; }
  uint8_t rs485_read(uint8_t fn, uint16_t *value) override;
  uint8_t rs485_write(uint8_t fn, uint8_t value) override;
  uint8_t rs485_read_bytes(uint8_t fn, std::vector<uint8_t> *out) override;

  // MqttDevice (nur Werte, keine Befehle)
  std::vector<std::string> command_suffixes() const override { return {}; }
  void on_command(const std::string &, const std::string &) override {}
  void collect(bool full, std::vector<MqttOut> *out) override;

 private:
  struct Tag {
    BtAddr mac;
    bool valid = false;  // mindestens ein Datensatz empfangen
    RuuviRecord rec;
    int8_t rssi = 0;
    uint32_t seen_ms = 0;
    uint32_t rev = 0, pub_rev = 0;  // Zähler der Datensätze und des zuletzt nach MQTT gesendeten
    uint32_t pub_ms = 0;
    bool pub_any = false;
    int last_fault = -1;
    bool force = false;  // nach dem Verbinden: unabhängig von Zähler und Intervall senden
  };
  size_t next_ = 0;  // Platz, mit dem die nächste Ausgabe beginnt (reihum)
  uint32_t now() const { return now_ ? now_() : 0; }

  mutable std::mutex mu_;
  std::function<uint32_t()> now_;
  std::vector<Tag> tags_;
  BtLiveness live_[kMaxTags];
  uint32_t publish_ms_ = kPublishMs;
  std::atomic<size_t> ntags_{0};
};

// Descriptor für die Tabelle der BT-Devices (bt_devices.cpp)
const BtDeviceDesc &ruuvi_descriptor();

// Discovery: je Platz ein eigenes Gerät in Home Assistant mit sechs Entitäten; nicht belegte Plätze werden entfernt (leere Nachricht).
void ruuvi_discovery(const AdapterDiscoveryConfig &cfg, const std::vector<BtAddr> &macs, std::vector<DiscoveryMessage> *out);

}  // namespace lin_bus_adapter
