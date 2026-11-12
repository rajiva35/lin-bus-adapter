#pragma once
// Minimaler MQTT-Teil im Master-Betrieb: Verfügbarkeit (status) und Info-Topics. Die Truma-Topics (TrumaBridge) gibt es nur im
// Slave-Betrieb; Topics der einzelnen Master-Geräte kommen mit den Geräten dazu.
#include <atomic>
#include <map>
#include <string>

#include "mqtt_transport.h"

namespace lin_bus_adapter {

class MasterMqtt : public MqttListener {
 public:
  MasterMqtt(MqttTransport *transport, const std::string &base_topic) : transport_(transport), base_(base_topic) {}

  void on_mqtt_connected() override { connected_event_ = true; }
  void on_mqtt_disconnected() override { disconnected_event_ = true; }
  void on_mqtt_message(const std::string &, const std::string &, bool) override {}  // noch keine Befehle im Master-Betrieb

  // Main-Loop (nicht aus dem MQTT-Task): Abgleich nach dem Verbinden und Veröffentlichen geänderter Werte.
  void loop();
  void set_info(const std::string &key, const std::string &value);  // <base>/info/<key>, retained

 private:
  MqttTransport *transport_;
  std::string base_;
  std::map<std::string, std::string> info_;
  std::map<std::string, std::string> pending_;  // noch nicht erfolgreich veröffentlicht
  std::atomic<bool> connected_event_{false};
  std::atomic<bool> disconnected_event_{false};
  bool synced_{false};
};

}  // namespace lin_bus_adapter
