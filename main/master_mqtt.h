#pragma once
// MQTT im Master-Betrieb: Verfügbarkeit (status), Info-Topics und die Home-Assistant-Discovery des Adapter-Geräts.
// Die Truma-Topics und -Entitäten (TrumaBridge) gibt es nur im Slave-Betrieb; Topics und Entitäten der einzelnen
// Master-Geräte (z. B. Dometic) kommen mit den Geräten dazu. Der Adapter selbst erscheint in HA immer, auch ohne Master-Geräte.
#include <atomic>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include "adapter_discovery.h"
#include "mqtt_transport.h"

namespace lin_bus_adapter {

class MasterMqtt : public MqttListener {
 public:
  MasterMqtt(MqttTransport *transport, const AdapterDiscoveryConfig &cfg);

  void on_mqtt_connected() override { connected_event_ = true; }
  void on_mqtt_disconnected() override { disconnected_event_ = true; }
  // Aus dem MQTT-Task: nur die HA-Birth-Message (<prefix>/status = online, nicht retained) wird ausgewertet. Befehle gibt es noch nicht.
  void on_mqtt_message(const std::string &topic, const std::string &payload, bool retained) override;

  // Main-Loop (nicht aus dem MQTT-Task): Abgleich nach dem Verbinden und Veröffentlichen geänderter Werte.
  void loop();
  void set_info(const std::string &key, const std::string &value);  // <base>/info/<key>, retained

 private:
  MqttTransport *transport_;
  AdapterDiscoveryConfig cfg_;
  std::vector<DiscoveryMessage> discovery_;
  std::deque<size_t> disc_pending_;  // Indizes in discovery_, noch nicht erfolgreich veröffentlicht
  std::map<std::string, std::string> info_;
  std::map<std::string, std::string> pending_;  // noch nicht erfolgreich veröffentlicht
  std::atomic<bool> connected_event_{false};
  std::atomic<bool> disconnected_event_{false};
  std::atomic<bool> ha_online_event_{false};
  bool synced_{false};
  bool subscribed_{false};
};

}  // namespace lin_bus_adapter
