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
#include "discovery_store.h"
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
  // Fehlersuche (Heap): step läuft von 1 bis steps, je Aufruf ist eine Discovery-Gruppe an den Sender übergeben (der letzte Schritt ist der dauerhafte
  // Speicher). Vor dem Start des Netzwerks setzen, Aufruf aus loop().
  using DiscoveryHook = std::function<void(unsigned step, unsigned steps)>;
  void set_discovery_hook(DiscoveryHook h) { disc_hook_ = std::move(h); }
  // Für "status" (Debug): Anzahl und Bytes (Topic + Nutzlast) der dauerhaft gehaltenen Discovery-Nachrichten.
  void discovery_stats(size_t *count, size_t *bytes, size_t *sources = nullptr) const {
    *count += discovery_.count();
    *bytes += discovery_.text_bytes();
    if (sources != nullptr)
      *sources += sources_.size();
  }
  // Die Nachrichten werden kompakt gespeichert (DiscoveryStore); der Aufrufer kann seine Quelle danach freigeben. Einzeln eingefügte Nachrichten
  // (add_discovery_message, z. B. aus for_each_master_discovery) mit finish_discovery() abschließen.
  void add_discovery(const std::vector<DiscoveryMessage> &m) {
    discovery_.add(m);
    discovery_.finish();
  }
  void add_discovery_message(const DiscoveryMessage &m) { discovery_.add(m); }  // einzeln (anderer Name: add_discovery({...}) bleibt eindeutig)
  void finish_discovery() { discovery_.finish(); }
  // Quelle von Discovery-Nachrichten, die nicht dauerhaft gehalten, sondern nach jedem Verbinden (und nach dem HA-Neustart) erzeugt wird: gen läuft hier einmal,
  // die Nachrichten ohne Nutzlast (Entfernen) bleiben kompakt gespeichert, der Rest wird verworfen und später wieder erzeugt. Gleiche Regeln wie add_discovery
  // (vor dem Start des Netzwerks aufrufen). Hat gen keine Nachricht mit Inhalt, wird sie nicht behalten.
  void add_discovery_source(DiscoveryGen gen);
  // active == false: ein Gerät, das nicht läuft: gen wird nur jetzt aufgerufen, aus den Nachrichten bleiben die Entfernen-Nachrichten (leere Nutzlast).
  void add_discovery_group(bool active, DiscoveryGen gen);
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
  DiscoveryStore discovery_;  // dauerhaft gehalten: Entfernen-Nachrichten (nur Topics) und feste Listen (add_discovery)
  std::vector<DiscoveryGen> sources_;  // werden beim Senden aufgerufen, ihr Ergebnis gilt nur für eine Gruppe
  // Senden nach dem Verbinden: erst jede Quelle (eine Gruppe nach der anderen), dann der dauerhafte Speicher. Eine Gruppe liegt nur so lange im RAM, bis
  // sie ganz gesendet ist.
  enum class DiscPhase { DONE, SOURCES, STORE };
  DiscPhase disc_phase_{DiscPhase::DONE};
  size_t disc_src_{0};    // Quelle, die gerade gesendet wird
  size_t disc_msg_{0};    // nächste Nachricht in disc_cur_ bzw. im Speicher
  std::vector<DiscoveryMessage> disc_cur_;  // Nachrichten der aktuellen Quelle (nur die mit Inhalt)
  bool disc_cur_valid_{false};
  void reset_discovery_(DiscPhase phase);
  bool send_discovery_();  // true: fertig (oder nichts zu senden); false: Sender nimmt nichts mehr an, später erneut
  std::map<std::string, std::string> info_;
  std::map<std::string, std::string> pending_;  // noch nicht erfolgreich veröffentlicht
  std::atomic<bool> connected_event_{false};
  std::atomic<bool> disconnected_event_{false};
  std::atomic<bool> ha_online_event_{false};
  bool synced_{false};
  bool devices_only_{false};  // siehe set_devices_only
  DiscoveryHook disc_hook_;
  std::deque<std::string> sub_pending_;  // noch nicht erfolgreich abonniert (HA-Status, Adapter-Befehle)
  AdapterCommands *commands_{nullptr};

  struct Dev {
    std::string id;
    MqttDevice *dev;
    std::string root;  // <base>/master/<id>
    std::function<bool()> bus_fault;
    int last_fault;  // zuletzt gemeldeter Busfehler (-1 = noch nichts)
    std::string fault_suffix;  // Endstück des Busfehler-Topics unter der Wurzel
    bool full = true;          // nächste Abfrage liefert alle retained Werte (nach dem Verbinden)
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
  std::deque<Rx> rx_work_;  // Arbeitspuffer der Main-Loop (Tauschen statt jedes Mal ein neues deque: ein leeres deque belegt schon Heap)
  std::deque<Out> dev_out_;  // noch nicht erfolgreich veröffentlicht (nur Main-Loop)
  size_t next_dev_{0};       // Gerät, das als nächstes abgefragt wird (reihum)
  void request_full_();      // alle Geräte: beim nächsten Abfragen alles erneut
  bool flush_devices_();     // true: Warteschlange leer
  static constexpr size_t kMaxDevRx = 16;
  static constexpr size_t kMaxDevOut = 64;
};

}  // namespace lin_bus_adapter
