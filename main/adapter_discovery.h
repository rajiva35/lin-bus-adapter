#pragma once
// Home-Assistant-Discovery des Adapter-Geräts (<base>/info/...). Rollenunabhängig: wird im Slave-Betrieb von der TrumaBridge
// und im Master-Betrieb von MasterMqtt verwendet, damit der Adapter in Home Assistant immer erscheint, auch ohne
// angeschlossene Geräte (Truma-Entitäten gibt es nur im Slave-Betrieb, Entitäten der Master-Geräte kommen mit den Geräten).
#include <string>
#include <vector>

namespace lin_bus_adapter {

struct AdapterDiscoveryConfig {
  std::string base_topic = "lin_bus_adapter";      // Wurzel aller Topics (Status, info/...)
  std::string discovery_prefix = "homeassistant";  // Discovery-Präfix von Home Assistant
  std::string node_id = "lin_bus_adapter";         // Gerätekennung in HA (identifiers, unique_id-Präfix)
  std::string device_name = "LIN-Bus-Adapter";     // Gerätename in HA
  bool enabled = true;                             // false: keine Discovery-Nachrichten
};

struct DiscoveryMessage {
  std::string topic;    // <prefix>/<komponente>/<node_id>/<objekt>/config
  std::string payload;  // JSON
};

// Alle Discovery-Nachrichten des Adapter-Geräts (leer, wenn cfg.enabled == false). Publish: QoS 1, retained.
std::vector<DiscoveryMessage> build_adapter_discovery(const AdapterDiscoveryConfig &cfg);

}  // namespace lin_bus_adapter
