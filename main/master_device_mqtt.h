// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// MQTT-Schnittstelle eines Master-Geräts (allgemein, nicht gerätespezifisch). Ein Gerät, das Werte veröffentlicht und Befehle annimmt, erbt
// zusätzlich von MqttDevice und meldet sich in seinem Descriptor (MasterDeviceDesc::mqtt_of). MasterMqtt übernimmt den Rest:
// Topic-Wurzel <base>/master/<id>/ (reine Empfänger-Geräte der Slave-Rolle: <base>/slave/<id>/), Abonnement der Befehle, Weiterleitung in die Main-Loop, Veröffentlichen mit Wiederholung.
// Das Gerät kennt nur Topic-Endstücke ("state", "power/set"), nie die Wurzel.
#include <string>
#include <vector>

namespace lin_bus_adapter {

struct MqttOut {
  std::string suffix;   // Endstück unterhalb der Geräte-Wurzel (<base>/master/<id>/ oder <base>/slave/<id>/); mit absolute das ganze Topic
  std::string payload;
  bool retained = false;
  bool absolute = false;  // suffix ist ein vollständiges Topic (z. B. eine Discovery-Nachricht eines Geräts, die nicht unter seiner Wurzel liegt)
  int qos = 0;
};

class MqttDevice {
 public:
  virtual ~MqttDevice() = default;
  // Endstücke der Befehls-Topics (z. B. "power/set"). Werden beim Verbinden abonniert.
  virtual std::vector<std::string> command_suffixes() const = 0;
  // Main-Loop (nicht aus dem MQTT-Task): ein Befehl ist eingetroffen (nicht retained). Kurz, nicht blockieren.
  virtual void on_command(const std::string &suffix, const std::string &payload) = 0;
  // Main-Loop: Was ist neu zu veröffentlichen? full == true nach (erneutem) Verbinden: alle retained Werte erneut liefern, auch unveränderte.
  virtual void collect(bool full, std::vector<MqttOut> *out) = 0;
};

}  // namespace lin_bus_adapter
