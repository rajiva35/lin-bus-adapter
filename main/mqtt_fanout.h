// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Verteilt die Ereignisse der einen MQTT-Verbindung an mehrere Empfänger. Der Transport kennt nur einen MqttListener; im Slave-Betrieb mit iNet Box gehören die
// Topics des Adapters der TrumaBridge und die der BT-Devices einer zweiten Instanz (MasterMqtt im Modus nur Geräte).
// Wie die Listener selbst: aus dem MQTT-Task aufrufen, die Empfänger setzen nur Flags und Warteschlangen.
#include <string>
#include <vector>

#include "mqtt_transport.h"

namespace lin_bus_adapter {

class MqttFanout : public MqttListener {
 public:
  void add(MqttListener *l) {
    if (l != nullptr)
      listeners_.push_back(l);
  }
  void on_mqtt_connected() override {
    for (MqttListener *l : listeners_)
      l->on_mqtt_connected();
  }
  void on_mqtt_disconnected() override {
    for (MqttListener *l : listeners_)
      l->on_mqtt_disconnected();
  }
  void on_mqtt_message(const std::string &topic, const std::string &payload, bool retained) override {
    for (MqttListener *l : listeners_)
      l->on_mqtt_message(topic, payload, retained);
  }

 private:
  std::vector<MqttListener *> listeners_;  // nur vor dem Start des Transports verändert
};

}  // namespace lin_bus_adapter
