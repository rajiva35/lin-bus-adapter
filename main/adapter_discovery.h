// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Home-Assistant-Discovery des Adapter-Geräts (<base>/info/...). Rollenunabhängig: wird im Slave-Betrieb von der TrumaBridge
// und im Master-Betrieb von MasterMqtt verwendet, damit der Adapter in Home Assistant immer erscheint, auch ohne
// angeschlossene Geräte (Truma-Entitäten gibt es nur im Slave-Betrieb, Entitäten der Master-Geräte kommen mit den Geräten).
#include <functional>
#include <string>
#include <vector>

namespace lin_bus_adapter {

struct AdapterDiscoveryConfig {
  std::string base_topic = "lin_bus_adapter";      // Wurzel aller Topics (Status, info/...)
  std::string discovery_prefix = "homeassistant";  // Discovery-Präfix von Home Assistant
  std::string node_id = "lin_bus_adapter";         // Gerätekennung in HA (identifiers, unique_id-Präfix)
  std::string device_name = "LIN-Bus-Adapter";     // Gerätename in HA
  bool enabled = true;                             // false: keine Discovery-Nachrichten
  // OTA über MQTT (Konfiguration ota.mqtt): an = Buttons "Firmware Update"/"Cancel Firmware Update" + Sensoren OTA State/Progress/Message,
  // aus = diese Entitäten werden mit leerer retained Nachricht aus Home Assistant entfernt (falls früher angelegt), sonst nichts.
  bool ota_mqtt = false;
  // Globale Entität "LIN bus fault" (binary_sensor, <base>/lin/bus_fault, ON/OFF): in beiden Rollen, identisch mit Fault-Pin und RS485 CL.
  // Die Einzelwerte stehen in den Geräten (<base>/master/<id>/lin/bus_fault, <base>/slave/truma/lin/bus_fault).
  bool bus_fault = false;
  // Globale Entität "BT bus fault" (binary_sensor, <base>/bt/bus_fault, ON/OFF): nur wenn BT-Devices laufen; sonst wird sie mit leerer retained Nachricht entfernt.
  // Die Einzelwerte stehen in den Geräten (<base>/bt/<id>/bus_fault). Die LED zeigt LIN- oder BT-Fehler, <base>/lin/bus_fault nur LIN-Fehler.
  bool bt_bus_fault = false;
  // Ausschnitt für BT-Devices mit vielen Entitäten: nur die Nachrichten [part_first, part_first + part_count) erzeugen (Standard: alle).
  // So liegt nie der Text aller Sensoren zugleich im RAM (for_each_bt_discovery_group).
  size_t part_first = 0;
  size_t part_count = static_cast<size_t>(-1);
  bool in_part(size_t index) const { return index >= part_first && index - part_first < part_count; }
};

struct DiscoveryMessage {
  std::string topic;    // <prefix>/<komponente>/<node_id>/<objekt>/config
  std::string payload;  // JSON; leer = Entität in Home Assistant entfernen
  bool only_known = false;  // Löschung nur, wenn diese Firmware das Topic nachweislich gesendet hat (viele mögliche Topics, z. B. victron)
};

// MQTT-Topics der OTA-Befehle (Nutzlast "PRESS"), unterhalb von base_topic.
inline std::string ota_start_topic(const std::string &base) { return base + "/ota/start"; }
inline std::string ota_cancel_topic(const std::string &base) { return base + "/ota/cancel"; }
inline std::string restart_topic(const std::string &base) { return base + "/restart"; }

// Alle Discovery-Nachrichten des Adapter-Geräts (leer, wenn cfg.enabled == false). Publish: QoS 1, retained.
// Erzeugt die Discovery-Nachrichten einer Quelle (Adapter, ein Master-Gerät, ein BT-Device) bei Bedarf. Der Aufruf liefert bei gleicher Konfiguration
// immer dieselben Nachrichten. MasterMqtt ruft sie nach jedem Verbinden auf und gibt das Ergebnis gleich wieder frei, statt alle Texte dauerhaft im RAM
// zu halten (der Heap ist mit Bluetooth, WLAN und MQTT knapp).
using DiscoveryGen = std::function<void(const AdapterDiscoveryConfig &, std::vector<DiscoveryMessage> *)>;

std::vector<DiscoveryMessage> build_adapter_discovery(const AdapterDiscoveryConfig &cfg);
// Höchstzahl der Nachrichten daraus und die Zahl je Teil (MasterMqtt)
constexpr size_t kAdapterDiscoveryMessages = 12, kAdapterDiscoveryPart = 2;

}  // namespace lin_bus_adapter
