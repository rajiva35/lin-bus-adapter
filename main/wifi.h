#pragma once
#include <string>

namespace lin_bus_adapter {
struct WifiCredentials {
  std::string ssid, pass;    // primäres Netz (Pflicht)
  std::string ssid2, pass2;  // zweites Netz, leer = keins
};

// Startet WLAN (STA) mit automatischem Reconnect und startet SNTP, sobald eine IP vorliegt. Nur aufrufen, wenn eine SSID gesetzt ist.
void wifi_start(const WifiCredentials &creds);
bool wifi_connected();
std::string wifi_ip();
int wifi_rssi();  // dBm, 0 wenn nicht verbunden
}  // namespace lin_bus_adapter
