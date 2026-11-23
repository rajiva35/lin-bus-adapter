#pragma once
// MQTT im Master-Betrieb: Verfügbarkeit (status), Info-Topics und die Home-Assistant-Discovery des Adapter-Geräts.
// Die Truma-Topics und -Entitäten (TrumaBridge) gibt es nur im Slave-Betrieb; Topics und Entitäten der einzelnen
// Master-Geräte (z. B. Dometic) kommen mit den Geräten dazu. Der Adapter selbst erscheint in HA immer, auch ohne Master-Geräte.
#include <atomic>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include "adapter_commands.h"
#include "adapter_discovery.h"
#include "mqtt_transport.h"

namespace lin_bus_adapter {

class MasterMqtt : public MqttListener {
 public:
  MasterMqtt(MqttTransport *transport, const AdapterDiscoveryConfig &cfg);

  void on_mqtt_connected() override { connected_event_ = true; }
  void on_mqtt_disconnected() override { disconnected_event_ = true; }
  // Aus dem MQTT-Task: die HA-Birth-Message (<prefix>/status = online, nicht retained) und Adapter-Befehle (adapter_commands.h).
  void on_mqtt_message(const std::string &topic, const std::string &payload, bool retained) override;

  // Main-Loop (nicht aus dem MQTT-Task): Abgleich nach dem Verbinden und Veröffentlichen geänderter Werte.
  void loop();
  // Befehle an den Adapter selbst (z. B. OTA). Vor dem Start des Netzwerks setzen; loop() abonniert die Topics und führt die Befehle aus.
  void set_adapter_commands(AdapterCommands *c) { commands_ = c; }
  void set_info(const std::string &key, const std::string &value);  // <base>/info/<key>, retained
  // Discovery-Nachrichten der Master-Geräte (build_master_discovery: aktive mit Entitäten, inaktive leer = entfernen). Vor dem Start des Netzwerks
  // aufrufen, nicht danach (kein Schutz gegen den MQTT-Task).
  void add_discovery(const std::vector<DiscoveryMessage> &m) { discovery_.insert(discovery_.end(), m.begin(), m.end()); }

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
  std::deque<std::string> sub_pending_;  // noch nicht erfolgreich abonniert (HA-Status, Adapter-Befehle)
  AdapterCommands *commands_{nullptr};
};

}  // namespace lin_bus_adapter
