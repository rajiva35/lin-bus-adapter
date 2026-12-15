// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// MQTT im Master-Betrieb: Verfügbarkeit (status), Info-Topics und die Home-Assistant-Discovery des Adapter-Geräts.
// Die Truma-Topics und -Entitäten (TrumaBridge, <base>/slave/truma/...) gibt es nur im Slave-Betrieb. Master-Geräte mit MQTT (MqttDevice)
// liegen unter <base>/master/<id>/...: MasterMqtt abonniert ihre Befehle, leitet sie in die Main-Loop und veröffentlicht ihre Werte. Der Adapter selbst erscheint in HA immer, auch ohne Master-Geräte.
#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "adapter_commands.h"
#include "adapter_discovery.h"
#include "master_device_mqtt.h"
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
  void set_info(const std::string &key, const std::string &value);  // <base>/info/<key>, retained; Schlüssel mit "/" direkt als <base>/<key>
  // Discovery-Nachrichten der Master-Geräte (build_master_discovery: aktive mit Entitäten, inaktive leer = entfernen). Vor dem Start des Netzwerks
  // aufrufen, nicht danach (kein Schutz gegen den MQTT-Task).
  // Nur Geräte (BT-Devices im Slave-Betrieb mit iNet Box): Der Adapter selbst gehört dort der TrumaBridge (status, Adapter-Discovery, Befehle). Diese Instanz
  // veröffentlicht dann nur Geräte, deren Discovery und set_info-Werte, und sie stellt kein <base>/status. Beide hängen über MqttFanout an derselben Verbindung.
  void set_devices_only(bool v) { devices_only_ = v; }
  void add_discovery(const std::vector<DiscoveryMessage> &m) { discovery_.insert(discovery_.end(), m.begin(), m.end()); }
  // Ein aktives Master-Gerät mit MQTT (Wurzel <base>/master/<id>). Wie add_discovery: vor dem Start des Netzwerks aufrufen.
  // bus_fault (optional): Busfehler dieses Geräts; wird als <base>/master/<id>/lin/bus_fault (ON/OFF, retained, nur bei Änderung) veröffentlicht
  // (BT-Devices: <base>/bt/<id>/bus_fault).
  // kind: "master" (Standard, Wurzel <base>/master/<id>) oder "slave" (reiner Empfänger der Slave-Rolle, Wurzel <base>/slave/<id>).
  // kind "bt" (BT-Device, Wurzel <base>/bt/<id>): der Busfehler heißt <base>/bt/<id>/bus_fault (nicht .../lin/bus_fault, es ist kein LIN-Fehler).
  void add_device(const std::string &id, MqttDevice *d, std::function<bool()> bus_fault = nullptr, const char *kind = "master") {
    devs_.push_back({id, d, cfg_.base_topic + "/" + kind + "/" + id, std::move(bus_fault), -1, std::string(kind) == "bt" ? "bus_fault" : "lin/bus_fault"});
  }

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
  bool devices_only_{false};  // siehe set_devices_only
  std::deque<std::string> sub_pending_;  // noch nicht erfolgreich abonniert (HA-Status, Adapter-Befehle)
  AdapterCommands *commands_{nullptr};

  struct Dev {
    std::string id;
    MqttDevice *dev;
    std::string root;  // <base>/master/<id>
    std::function<bool()> bus_fault;
    int last_fault;  // zuletzt gemeldeter Busfehler (-1 = noch nichts)
    std::string fault_suffix;  // Endstück des Busfehler-Topics unter der Wurzel
  };
  struct Out {
    std::string topic, payload;
    bool retained;
    int qos;
  };
  std::vector<Dev> devs_;
  std::mutex rx_mu_;  // schützt dev_rx_ (MQTT-Task schreibt, Main-Loop liest)
  struct Rx {
    size_t dev;          // Index in devs_
    std::string suffix;  // Endstück ohne Wurzel
    std::string payload;
  };
  std::deque<Rx> dev_rx_;  // eingetroffene Geräte-Befehle, nicht retained
  std::deque<Out> dev_out_;  // noch nicht erfolgreich veröffentlicht (nur Main-Loop)
  bool dev_full_{true};      // nächste Abfrage der Geräte liefert alle retained Werte (nach dem Verbinden)
  static constexpr size_t kMaxDevRx = 16;
  static constexpr size_t kMaxDevOut = 64;
};

}  // namespace lin_bus_adapter
