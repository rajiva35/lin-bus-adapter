// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Merkt sich, welche Discovery-Topics mit Inhalt veröffentlicht wurden, und lässt nur für diese die Löschnachricht (leere Nutzlast) durch.
// Sitzt als Transport zwischen den Sendern (TrumaBridge, MasterMqtt) und dem MQTT-Client und gilt damit für alle Geräte.
//   * Gemerkt wird je Topic ein 32-Bit-Hash (dauerhaft, siehe DiscoveryMemoryStore).
//   * Vergessen wird ein gelöschtes Topic erst, wenn die Outbox leer ist (der Broker hat bestätigt) und die Verbindung nicht abriss.
//   * Ohne gespeicherten Stand (erster Start, gelöschter Flash) gehen einmal alle Löschungen durch.
// Plattformunabhängig (host-testbar).
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "mqtt_transport.h"

namespace lin_bus_adapter {

class DiscoveryMemoryStore {
 public:
  virtual ~DiscoveryMemoryStore() = default;
  virtual bool load(std::vector<uint8_t> *blob) = 0;  // false: nichts gespeichert
  virtual bool save(const std::vector<uint8_t> &blob) = 0;
};

class DiscoveryMemory : public MqttTransport {
 public:
  static constexpr size_t kMaxTopics = 600;           // mehr als alle Geräte zusammen erzeugen
  static constexpr uint32_t kSettleMs = 10000;        // so lange nach der letzten Discovery-Nachricht gilt der Schub als beendet
  static constexpr uint32_t kMinSaveGapMs = 2000;

  DiscoveryMemory(MqttTransport *inner, DiscoveryMemoryStore *store, const std::string &discovery_prefix) : inner_(inner), store_(store), prefix_(discovery_prefix + "/") {}

  bool connected() const override { return inner_->connected(); }
  bool subscribe(const std::string &topic, int qos) override { return inner_->subscribe(topic, qos); }
  bool publish(const std::string &topic, const std::string &payload, int qos, bool retain) override;
  int pending_bytes() const override { return inner_->pending_bytes(); }
  bool published_before(const std::string &topic) override;
  bool removal_needed(const std::string &topic) override;  // zählt jedes false als ausgelassene Löschung

  // Aus der Main-Loop: Bestätigungen abwarten und speichern.
  void tick(uint32_t now_ms);

  size_t size() const;
  uint32_t skipped() const;  // unterdrückte Löschungen seit dem Start
  bool initialized() const;  // es gibt einen gespeicherten Stand

 private:
  void load_();
  void save_(uint32_t now_ms);

  MqttTransport *inner_;
  DiscoveryMemoryStore *store_;
  const std::string prefix_;
  mutable std::mutex mu_;
  bool loaded_ = false;
  bool initialized_ = false;
  bool overflow_ = false;
  bool dirty_ = false;
  bool saved_once_ = false;
  bool activity_ = false;  // seit dem letzten Abschluss ging eine Discovery-Nachricht raus
  bool stamp_ = false;     // tick() setzt die Zeit der letzten Nachricht
  uint32_t last_msg_ms_ = 0, last_save_ms_ = 0;
  uint32_t skipped_ = 0;
  std::vector<uint32_t> known_;    // sortiert
  std::vector<uint32_t> removed_;  // Löschung angenommen, Bestätigung steht aus
};

}  // namespace lin_bus_adapter
