#pragma once
#include <atomic>
#include <string>

#include "mqtt_client.h"
#include "mqtt_transport.h"

namespace lin_bus_adapter {

// MqttTransport auf Basis des ESP-IDF-Moduls esp-mqtt.
struct MqttCredentials {
  std::string uri;   // mqtt://host:1883 oder mqtts://host:8883
  std::string user;  // leer = anonym
  std::string pass;
};

class EspMqttTransport : public MqttTransport {
 public:
  // Startet den Client. Last-Will: <base>/status = "offline" (retained).
  void start(MqttListener *listener, const std::string &base_topic, const MqttCredentials &creds);

  bool connected() const override { return this->connected_; }
  bool publish(const std::string &topic, const std::string &payload, int qos, bool retain) override;
  bool subscribe(const std::string &topic, int qos) override;

 private:
  static void event_handler_(void *arg, esp_event_base_t base, int32_t id, void *data);
  esp_mqtt_client_handle_t client_{nullptr};
  MqttListener *listener_{nullptr};
  std::atomic<bool> connected_{false};
  std::string status_topic_;
  std::string client_id_;
  MqttCredentials creds_;  // Zeiger daraus gehen an esp-mqtt, deshalb als Member
};

}  // namespace lin_bus_adapter
