// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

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

std::string config_topic(const AdapterDiscoveryConfig &cfg, const char *component, const std::string &object) {
  return cfg.discovery_prefix + "/" + component + "/" + cfg.node_id + "/" + object + "/config";
}

Json device_block(const AdapterDiscoveryConfig &cfg) {
  Json dev;
  dev.arr("identifiers", {cfg.node_id});
  // manufacturer und configuration_url sind feste Herkunftsangaben (Zusatzbedingung zur GPL-3.0, siehe README, Abschnitt Lizenz): nicht ändern.
  // Dasselbe gilt für die Zeile "Author: ..., Support: ..." in der Ausgabe von "status" (status_info.h, kAuthorLine).
  dev.s("name", cfg.device_name)
      .s("manufacturer", "Rajiva Stevenson")
      .s("model", "ESP32 LIN-Bus-Adapter")
      .s("sw_version", PROJECT_VER)          // Image version (from CMakeLists.txt, matches esp_app_desc_t.version)
      .s("hw_version", LBA_ADAPTER_VERSION)  // Adapter version
      .s("configuration_url", "https://github.com/rajiva35/lin-bus-adapter");
  return dev;
}

// Ein Diagnose-Sensor des Adapters. Reihenfolge der JSON-Felder wie bisher in der TrumaBridge (disc_base_ + disc_sensor_).
DiscoveryMessage sensor(const AdapterDiscoveryConfig &cfg, const std::string &key, const std::string &name, const char *unit,
                        const char *dev_class) {
  Json j;
  j.s("name", name).s("unique_id", cfg.node_id + "_" + object_id(key));
  j.s("state_topic", cfg.base_topic + "/" + key);
  j.s("availability_topic", cfg.base_topic + "/status").s("payload_available", "online").s("payload_not_available", "offline");
  j.s("entity_category", "diagnostic");
  Json dev = device_block(cfg);
  j.obj("device", dev);
  if (unit && *unit) {
    j.s("unit_of_measurement", unit);
    j.s("state_class", "measurement");
  }
  if (dev_class && *dev_class)
    j.s("device_class", dev_class);
  return DiscoveryMessage{config_topic(cfg, "sensor", object_id(key)), j.str()};
}

// Binärsensor des Adapters (Diagnose), Zustand ON/OFF auf <base>/<key>.
DiscoveryMessage binary_sensor(const AdapterDiscoveryConfig &cfg, const std::string &key, const std::string &name, const char *dev_class) {
  Json j;
  j.s("name", name).s("unique_id", cfg.node_id + "_" + object_id(key));
  j.s("state_topic", cfg.base_topic + "/" + key).s("payload_on", "ON").s("payload_off", "OFF");
  j.s("availability_topic", cfg.base_topic + "/status").s("payload_available", "online").s("payload_not_available", "offline");
  j.s("entity_category", "diagnostic");
  Json dev = device_block(cfg);
  j.obj("device", dev);
  if (dev_class && *dev_class)
    j.s("device_class", dev_class);
  return DiscoveryMessage{config_topic(cfg, "binary_sensor", object_id(key)), j.str()};
}

// Ein Button des Adapters (Diagnose). Home Assistant sendet bei Druck "PRESS" an command_topic.
DiscoveryMessage button(const AdapterDiscoveryConfig &cfg, const std::string &object, const std::string &name,
                        const std::string &command_topic) {
  Json j;
  j.s("name", name).s("unique_id", cfg.node_id + "_" + object);
  j.s("command_topic", command_topic).s("payload_press", "PRESS");
  j.s("availability_topic", cfg.base_topic + "/status").s("payload_available", "online").s("payload_not_available", "offline");
  j.s("entity_category", "diagnostic");
  Json dev = device_block(cfg);
  j.obj("device", dev);
  j.s("device_class", "update");
  return DiscoveryMessage{config_topic(cfg, "button", object), j.str()};
}

}  // namespace

std::vector<DiscoveryMessage> build_adapter_discovery(const AdapterDiscoveryConfig &cfg) {
  std::vector<DiscoveryMessage> out;
  if (!cfg.enabled)
    return out;
  // Nur die Nachrichten des verlangten Ausschnitts erzeugen (cfg.in_part): so liegt nie der Text aller zugleich im RAM.
  size_t index = 0;
  auto add = [&](auto make) {
    if (cfg.in_part(index++))
      out.push_back(make());
  };
  // Keine Firmware-Entität: die Adapter-Version steht schon im Gerät (sw_version). Das Topic <base>/info/version bleibt.
  // Keine Entität für Slot und Status: Die Topics <base>/info/slot und <base>/info/fw_status werden aber publiziert.
  add([&] { return sensor(cfg, "info/role", "Role", "", ""); });
  add([&] { return sensor(cfg, "info/ip", "IP Address", "", ""); });
  add([&] { return sensor(cfg, "info/wifi_rssi", "WiFi Signal", "dBm", "signal_strength"); });
  add([&] { return sensor(cfg, "info/uptime", "Uptime", "s", "duration"); });
  if (cfg.bus_fault)
    add([&] { return binary_sensor(cfg, "lin/bus_fault", "LIN bus fault", "problem"); });
  add([&] {  // BT: nur mit laufenden BT-Devices; sonst die Entität entfernen, falls sie früher angelegt wurde
    DiscoveryMessage bt = binary_sensor(cfg, "bt/bus_fault", "BT bus fault", "problem");
    if (!cfg.bt_bus_fault)
      bt.payload.clear();
    return bt;
  });

  add([&] { return button(cfg, "restart", "Restart", restart_topic(cfg.base_topic)); });

  // OTA über MQTT: nur mit ota.mqtt. Ohne: leere retained Nachricht entfernt Entitäten, die früher angelegt wurden (sonst bliebe ein
  // toter Button in Home Assistant stehen, der nichts mehr auslöst).
  auto ota = [&](auto make) {
    add([&] {
      DiscoveryMessage m = make();
      if (!cfg.ota_mqtt)
        m.payload.clear();
      return m;
    });
  };
  ota([&] { return button(cfg, "ota_start", "Firmware Update", ota_start_topic(cfg.base_topic)); });
  ota([&] { return button(cfg, "ota_cancel", "Cancel Firmware Update", ota_cancel_topic(cfg.base_topic)); });
  ota([&] { return sensor(cfg, "info/ota", "OTA State", "", ""); });
  ota([&] { return sensor(cfg, "info/ota_progress", "OTA Progress", "%", ""); });
  ota([&] { return sensor(cfg, "info/ota_message", "OTA Message", "", ""); });
  return out;
}

}  // namespace lin_bus_adapter
