// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Laufzeit-Steuerung von WLAN und MQTT (reine Logik, host-testbar; die ESP-IDF-Aufrufe kommen über NetOps).
//
// Der Schalter ist der Konfigurationsschlüssel "wifi.enable" (Standard aus). Drei Wege ändern ihn, alle wirken sofort und ohne Neustart:
//   * USB-Konsole: "cfg set wifi.enable on|off" (Config -> on_changed -> apply()); dauerhaft erst mit "cfg save"
//   * RS485:       "#:CW>#" / "#:CW<#" -> set_wifi(on, persist = true): setzt UND speichert nur diesen Schlüssel
//   * Start:       boot() startet WLAN, wenn der gespeicherte Wert "an" ist und eine SSID gesetzt ist
// Regeln: Einschalten braucht wifi.ssid. Ausschalten ist bei laufendem OTA nicht möglich (erst abbrechen).
// Beim Einschalten werden die Zugangsdaten (wifi.*, mqtt.*) aus dem aktuellen RAM-Stand der Konfiguration gelesen (auch ungespeichert).
// MQTT soll laufen, wenn WLAN läuft, mqtt.uri gesetzt ist und mqtt.enable an ist (Standard an; Schalter wirkt sofort, die Einstellungen bleiben
// gespeichert); gestartet wird es erst, wenn das WLAN verbunden ist (poll()).
// Ändern sich mqtt.uri/user/pass im Betrieb, wird MQTT mit den neuen Daten neu gestartet. WLAN-Zugangsdaten (wifi.*) gelten ab dem
// nächsten Einschalten.
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>

#include "config.h"

namespace lin_bus_adapter {

struct NetOps {
  std::function<void()> wifi_start;       // startet WLAN (liest die Zugangsdaten selbst aus der Konfiguration)
  std::function<void()> wifi_stop;        // stoppt WLAN
  std::function<bool()> wifi_connected;   // IP vorhanden
  std::function<void()> mqtt_start;       // startet den MQTT-Client (nur aufgerufen, wenn mqtt.uri gesetzt ist)
  std::function<void()> mqtt_stop;        // beendet MQTT sauber (meldet "offline")
  std::function<bool()> ota_busy;         // ein OTA-Update läuft
};

class NetControl {
 public:
  enum class Result : uint8_t { OK, NO_SSID, OTA_BUSY, SAVE_FAILED };

  NetControl(Config &cfg, NetOps ops);

  // Einmal beim Start: startet WLAN (und MQTT), wenn wifi.enable gespeichert an ist und eine SSID gesetzt ist.
  void boot();

  // RS485-Weg: setzt wifi.enable, schaltet um und speichert (persist) nur diesen Schlüssel. Idempotent.
  Result set_wifi(bool on, bool persist);

  // Konsolen-Weg: gleicht den laufenden Zustand mit dem RAM-Wert von wifi.enable ab. Rückgabe "" = ok, sonst Meldung für die Konsole.
  std::string apply();

  // Regelmäßig aufrufen (main-Schleife): startet MQTT, sobald das WLAN verbunden ist (vorher ist jeder Versuch zwecklos).
  void poll();

  bool running() const;        // WLAN ist gestartet
  uint8_t wifi_state() const;  // 0 aus, 1 an (nicht verbunden), 2 an und verbunden

 private:
  std::string apply_locked_();
  void mqtt_sync_locked_();               // gleicht MQTT mit mqtt.* ab (Neustart bei geänderten Daten, Start über poll())
  std::string mqtt_key_now_() const;
  Config &cfg_;
  NetOps ops_;
  mutable std::mutex mu_;
  bool running_{false};
  bool mqtt_running_{false};
  bool mqtt_pending_{false};  // MQTT soll laufen, wartet aber auf die WLAN-Verbindung
  std::string mqtt_key_;      // mqtt.uri/user/pass beim letzten Start
};

}  // namespace lin_bus_adapter
