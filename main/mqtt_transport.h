// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Abstraktion der MQTT-Verbindung. Die Bridge (truma_bridge.*) kennt nur dieses Interface;
// die echte Implementierung (esp-mqtt) steht in mqtt_esp.cpp, im Host-Test ein Fake.
#include <string>

namespace lin_bus_adapter {

// Empfänger der MQTT-Ereignisse (TrumaBridge im Slave-Betrieb, MasterMqtt im Master-Betrieb).
// Die Methoden werden aus dem MQTT-Task aufgerufen und dürfen nur Flags/Queues setzen (nicht selbst publizieren).
class MqttListener {
 public:
  virtual ~MqttListener() = default;
  virtual void on_mqtt_connected() = 0;
  virtual void on_mqtt_disconnected() = 0;
  virtual void on_mqtt_message(const std::string &topic, const std::string &payload, bool retained) = 0;
};

class MqttTransport {
 public:
  virtual ~MqttTransport() = default;
  virtual bool connected() const = 0;
  // Nicht blockierend. Rückgabe false = nicht angenommen (dann später erneut versuchen).
  virtual bool publish(const std::string &topic, const std::string &payload, int qos, bool retain) = 0;
  virtual bool subscribe(const std::string &topic, int qos) = 0;
};

}  // namespace lin_bus_adapter
