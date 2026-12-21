// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
#include <atomic>
#include <mutex>
#include <string>

#include "esp_timer.h"
#include "mqtt_client.h"
#include "mqtt_transport.h"

namespace lin_bus_adapter {

// MqttTransport auf Basis des ESP-IDF-Moduls esp-mqtt.
struct MqttCredentials {
  std::string uri;   // mqtt://host:1883 oder mqtts://host:8883
  std::string user;  // leer = anonym
  std::string pass;
  std::string client_id;  // MQTT-Client-ID (Standard + id.suffix), leer = Standard aus der Kconfig
};

class EspMqttTransport : public MqttTransport {
 public:
  // Startet den Client. Last-Will: <base>/status = "offline" (retained).
  void start(MqttListener *listener, const std::string &base_topic, const MqttCredentials &creds);

  // Beendet den Client sauber: meldet vorher "offline" (retained) auf <base>/status, weil der Last-Will bei sauberem Trennen nicht
  // ausgelöst wird. Danach kann start() erneut aufgerufen werden. Nicht aus dem MQTT-Task (Listener-Methoden) aufrufen.
  void stop();

  bool connected() const override { return this->connected_; }
  int pending_bytes() const override;
  bool publish(const std::string &topic, const std::string &payload, int qos, bool retain) override;
  bool subscribe(const std::string &topic, int qos) override;
  // Für "status" (Debug): größte Outbox seit dem Start des Clients in Byte, und wie oft publish() wegen voller Outbox abgewiesen hat.
  int outbox_peak_bytes() const { return this->outbox_peak_; }
  uint32_t outbox_deferred() const { return this->outbox_deferred_; }
  uint32_t heap_deferred() const { return this->heap_deferred_; }  // publish() abgewiesen, weil zu wenig Heap frei war

 private:
  static void event_handler_(void *arg, esp_event_base_t base, int32_t id, void *data);
  static void retry_cb_(void *arg);  // esp_timer-Task: Client nach abgelehnter Anmeldung beenden und später neu starten
  void open_locked_();                // legt den Client an und startet ihn (mu_ gehalten)
  void close_locked_();               // beendet und zerstört den Client (mu_ gehalten)
  mutable std::mutex mu_;  // schützt client_ gegen stop() während publish()/subscribe()
  esp_mqtt_client_handle_t client_{nullptr};
  MqttListener *listener_{nullptr};
  std::atomic<bool> connected_{false};
  std::string status_topic_;
  std::string client_id_;
  MqttCredentials creds_;  // Zeiger daraus gehen an esp-mqtt, deshalb als Member
  // Abgelehnte Anmeldung: esp-mqtt würde alle 5 s neu versuchen. Stattdessen wird der Client beendet und nach einer längeren Wartezeit
  // neu gestartet (mqtt_backoff.h). start()/stop() setzen alles zurück.
  enum Retry : int { RETRY_NONE = 0, RETRY_STOP = 1, RETRY_START = 2 };
  esp_timer_handle_t retry_timer_{nullptr};
  std::atomic<int> retry_phase_{RETRY_NONE};
  std::atomic<uint64_t> retry_delay_us_{0};
  std::atomic<int> refused_count_{0};
  bool want_{false};  // start() ohne folgendes stop(); unter mu_
  std::atomic<int> outbox_peak_{0};
  std::atomic<uint32_t> outbox_deferred_{0};
  std::atomic<uint32_t> heap_deferred_{0};
  std::atomic<bool> heap_low_{false};  // für die einmalige Meldung beim Wechsel
};

}  // namespace lin_bus_adapter
