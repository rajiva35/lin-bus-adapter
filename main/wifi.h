// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
#include <string>

namespace lin_bus_adapter {
struct WifiCredentials {
  std::string ssid, pass;    // primäres Netz (Pflicht)
  std::string ssid2, pass2;  // zweites Netz, leer = keins
  std::string hostname;      // DHCP-Hostname (Standard + id.suffix), leer = Standard aus der Kconfig; gilt nur beim ersten Start nach dem Booten
};

// Startet WLAN (STA) mit automatischem Reconnect und startet SNTP, sobald eine IP vorliegt. Nur aufrufen, wenn eine SSID gesetzt ist.
// Beliebig oft wiederholbar (wifi_start / wifi_stop / wifi_start ...); die Zugangsdaten werden bei jedem Start neu übernommen.
// Läuft WLAN schon, passiert nichts. Nicht aus dem Event-Task aufrufen.
void wifi_start(const WifiCredentials &creds);
// Stoppt WLAN (kein Reconnect mehr, SNTP wird beendet). Läuft es nicht, passiert nichts.
void wifi_stop();
// SNTP erlauben (Standard) oder sperren (CP Plus stellt die Uhr). Wirkt auch bei laufendem WLAN sofort.
void wifi_sntp_enable(bool allowed);
bool wifi_running();
bool wifi_connected();
std::string wifi_ip();
int wifi_rssi();  // dBm, 0 wenn nicht verbunden
// Name des Netzes, mit dem verbunden ist (laut AP-Daten des Treibers, sonst das gerade benutzte aus wifi.ssid/wifi.ssid2); leer, wenn nicht verbunden.
std::string wifi_ssid();
}  // namespace lin_bus_adapter
