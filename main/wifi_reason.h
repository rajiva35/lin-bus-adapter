#pragma once
// Klartext zum Trennungsgrund des WLAN (wifi_event_sta_disconnected_t.reason, Werte wie in esp_wifi_types.h).
// Ohne ESP-IDF-Abhängigkeit, damit es in den Host-Tests geprüft werden kann.

namespace lin_bus_adapter {

inline const char *wifi_disconnect_reason_text(int reason) {
  switch (reason) {
    case 2: return "Authentifizierung abgelaufen";
    case 3: return "vom Router getrennt (Deauthentifizierung)";
    case 4: return "Assoziation abgelaufen";
    case 8: return "vom Router getrennt (Disassoziation)";
    case 15: return "4-Wege-Handshake abgelaufen, Passwort falsch?";
    case 16: return "Gruppenschluessel-Aktualisierung abgelaufen";
    case 200: return "Beacon-Timeout, Netz ausser Reichweite";
    case 201: return "Netz nicht gefunden (SSID falsch oder ausser Reichweite)";
    case 202: return "Authentifizierung fehlgeschlagen, Passwort falsch?";
    case 203: return "Assoziation fehlgeschlagen";
    case 204: return "Handshake abgelaufen, Passwort falsch?";
    case 205: return "Verbindung fehlgeschlagen";
    default: return "unbekannt";
  }
}

}  // namespace lin_bus_adapter
