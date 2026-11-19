#include "adapter_discovery.h"

#include "json.h"
#include "lba_version.h"

namespace lin_bus_adapter {

namespace {

std::string object_id(const std::string &key) {
  std::string o = key;
  for (auto &c : o)
    if (c == '/')
      c = '_';
  return o;
}

// Ein Diagnose-Sensor des Adapters. Reihenfolge der JSON-Felder wie bisher in der TrumaBridge (disc_base_ + disc_sensor_).
DiscoveryMessage sensor(const AdapterDiscoveryConfig &cfg, const std::string &key, const std::string &name,
                        const char *unit, const char *dev_class) {
  Json j;
  j.s("name", name).s("unique_id", cfg.node_id + "_" + object_id(key));
  j.s("state_topic", cfg.base_topic + "/" + key);
  j.s("availability_topic", cfg.base_topic + "/status").s("payload_available", "online").s("payload_not_available", "offline");
  j.s("entity_category", "diagnostic");
  Json dev;
  dev.arr("identifiers", {cfg.node_id});
  // manufacturer und configuration_url sind feste Herkunftsangaben (Zusatzbedingung zur GPL-3.0, siehe README, Abschnitt Lizenz): nicht ändern.
  dev.s("name", cfg.device_name)
      .s("manufacturer", "Rajiva Stevenson")
      .s("model", "ESP32 LIN-Bus-Adapter")
      .s("sw_version", PROJECT_VER)          // Image version (from CMakeLists.txt, matches esp_app_desc_t.version)
      .s("hw_version", LBA_ADAPTER_VERSION)  // Adapter version
      .s("configuration_url", "https://github.com/rajiva35/lin-bus-adapter");
  j.obj("device", dev);
  if (unit && *unit) {
    j.s("unit_of_measurement", unit);
    j.s("state_class", "measurement");
  }
  if (dev_class && *dev_class)
    j.s("device_class", dev_class);
  return DiscoveryMessage{cfg.discovery_prefix + "/sensor/" + cfg.node_id + "/" + object_id(key) + "/config", j.str()};
}

}  // namespace

std::vector<DiscoveryMessage> build_adapter_discovery(const AdapterDiscoveryConfig &cfg) {
  std::vector<DiscoveryMessage> out;
  if (!cfg.enabled)
    return out;
  // Keine Firmware-Entität: die Adapter-Version steht schon im Gerät (sw_version). Das Topic <base>/info/version bleibt.
  // Keine Entität für Slot und Status: Die Topics <base>/info/slot und <base>/info/fw_status werden aber publiziert.
  out.push_back(sensor(cfg, "info/role", "Role", "", ""));
  out.push_back(sensor(cfg, "info/ip", "IP Address", "", ""));
  out.push_back(sensor(cfg, "info/wifi_rssi", "WiFi Signal", "dBm", "signal_strength"));
  out.push_back(sensor(cfg, "info/uptime", "Uptime", "s", "duration"));
  return out;
}

}  // namespace lin_bus_adapter
