// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Kennung des Adapters im Netz (MQTT-Topics, Home-Assistant-Node-ID, MQTT-Client-ID, Hostname). Mit Konfigurationsschlüssel
// id.suffix lassen sich mehrere Adapter an einem Broker betreiben, ohne die Firmware neu zu bauen (und ohne dass ein OTA es überschreibt):
//   Suffix leer: unveränderte Standardwerte aus der Kconfig.
//   Suffix "wohnmobil":  Base-Topic lin_bus_adapter_wohnmobil, Node-ID lin_bus_adapter_wohnmobil, Gerätename "LIN-Bus-Adapter wohnmobil",
//                        Client-ID lin-bus-adapter-wohnmobil, Hostname lin-bus-adapter-wohnmobil ("_" wird dort zu "-").
// Reine Logik ohne ESP-IDF (host-testbar).
#include <string>

namespace lin_bus_adapter {

struct AdapterIdentity {
  std::string base_topic;   // Wurzel aller MQTT-Topics
  std::string node_id;      // Gerätekennung in Home Assistant (identifiers, unique_id-Präfix)
  std::string device_name;  // Gerätename in Home Assistant
  std::string client_id;    // MQTT-Client-ID (muss je Broker eindeutig sein, sonst werfen sich zwei Adapter gegenseitig raus)
  std::string hostname;     // DHCP-/mDNS-Hostname
};

// Prüft einen Suffix (leer ist erlaubt): nur Buchstaben, Ziffern, "-" und "_", muss mit Buchstabe oder Ziffer beginnen und enden.
// Die Länge prüft die Konfigurationstabelle (1..16).
bool check_id_suffix(const std::string &suffix, std::string *err);

// Standardwerte + Suffix -> Kennung. Leerer Suffix liefert die Standardwerte unverändert.
AdapterIdentity make_adapter_identity(const AdapterIdentity &defaults, const std::string &suffix);

}  // namespace lin_bus_adapter
