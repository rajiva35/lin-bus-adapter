// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Reine Logik für die erweiterte Ausgabe des Konsolenbefehls "status" (keine ESP-IDF-Aufrufe, host-testbar):
// Task-Namen und Stack-Größen an einer Stelle (damit Task-Erzeugung und Anzeige nicht auseinanderlaufen) sowie die Formatierung
// der Stack-Zeilen und der Netzwerkzeile. Die Messwerte liefert main.cpp über SystemOps (debug_commands.h).
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include "lba_text.h"

namespace lin_bus_adapter {

struct TaskSpec {
  const char *name;  // FreeRTOS-Name (höchstens 15 Zeichen), nach ihm sucht "status" den Task (xTaskGetHandle)
  uint32_t stack;    // Stack-Größe in Byte
};

// Eigene Tasks in main/. Die Erzeugung (xTaskCreatePinnedToCore) benutzt diese Werte, "status" zeigt dieselben.
constexpr TaskSpec kTaskConsole{"console", 6144};  // gemessen (Master-Rolle, WLAN+MQTT+BT): höchstens 2,9 KB belegt
constexpr TaskSpec kTaskRs485{"rs485", 4096};  // gemessen (Master-Rolle): höchstens 0,75 KB belegt; Slave-Rolle mit iNet Box noch nicht gemessen
constexpr TaskSpec kTaskNetWorker{"lba_netw", 6144};  // gemessen: höchstens 2,4 KB belegt
constexpr TaskSpec kTaskMain{"lba_main", 6144};  // gemessen (Master-Rolle): höchstens 2,8 KB belegt; Slave-Rolle mit iNet Box noch nicht gemessen
constexpr TaskSpec kTaskOta{"ota_pull", 10240};  // läuft nur während eines Updates
constexpr TaskSpec kTaskLinObsRx{"lin_obs_rx", 3072};  // Lese-Task des Observers ohne Slave-Gerät (lin_observer_port.cpp)
constexpr TaskSpec kTaskLinEdgeRx{"lin_edge_rx", 3072};  // Flanken-Task des Alde-Beobachter-Eingangs in der Master-Rolle (lin_edge_port.cpp)

// Log-Zeile für "status": ob die Ausgabe an ist, aktueller Laufzeit-Level, der höchste einkompilierte Level (CONFIG_LOG_MAXIMUM_LEVEL,
// darüber ist keine Ausgabe möglich) und der Level beim Start (er gilt nach jedem Neustart wieder; "log level" wirkt nur bis dahin).
// Skala wie ESP-IDF: 0 none, 1 error, 2 warn, 3 info, 4 debug, 5 verbose. max_level < 0 = unbekannt.
inline const char *log_level_name(int l) {
  static const char *const names[] = {"none", "error", "warn", "info", "debug", "verbose"};
  return l >= 0 && l <= 5 ? names[l] : "?";
}
inline std::string format_log_status(int level, int max_level, int default_level, int saved_level = -1) {
  std::string s = LBA_T_SI_LOG_PREFIX;
  s += level > 0 ? LBA_T_SI_LOG_ON : LBA_T_SI_LOG_OFF;
  s += std::string(" | ") + LBA_T_SI_LOG_LEVEL + log_level_name(level);
  if (max_level >= 0)
    s += std::string(" | ") + LBA_T_SI_LOG_MAX + log_level_name(max_level);
  s += std::string(" | ") + LBA_T_SI_LOG_START + log_level_name(default_level);
  if (saved_level >= 0)
    s += std::string(" | ") + LBA_T_SI_LOG_SAVED + log_level_name(saved_level);
  if (level <= 0)
    s += std::string(" | ") + LBA_T_SI_LOG_HINT;
  return s;
}

// IDF-Version für "status": die Zahl aus den Versionsmakros der IDF (ESP_IDF_VERSION_*), z. B. "5.5.6". Die Beschreibung im Image
// (esp_app_desc_t.idf_ver, "git describe" des IDF-Verzeichnisses beim Build) wird nur angehängt, wenn sie mehr sagt als "v5.5.6", z. B.
// "5.5.6, v5.5.6-12-gabcdef" oder bei einem Checkout ohne Tags "5.5.6, 3ea97e75" (dann steht dort nur der Commit-Hash).
inline std::string format_idf_version(int major, int minor, int patch, const std::string &described) {
  char buf[32];
  snprintf(buf, sizeof(buf), "%d.%d.%d", major, minor, patch);
  const std::string v = buf;
  if (described.empty() || described == v || described == "v" + v)
    return v;
  return v + ", " + described;
}

// Freier Stack unter dieser Schwelle gilt als knapp (Markierung in "status"). Eigene Festlegung, kein Herstellerwert.
constexpr uint32_t kStackLowBytes = 512;

// Meldung zwischendurch (Log) zum Stack-Minimum eines Tasks: nur im kritischen Bereich (freier Rest unter kStackLowBytes) und nur, wenn der
// Wert seit der letzten Meldung um mindestens kStackReportStepBytes gesunken ist. Sonst genügt die Zusammenfassung in "status".
// lowest_reported: Stand der letzten Meldung, am Anfang die Stack-Größe des Tasks.
constexpr uint32_t kStackReportStepBytes = 64;

inline bool stack_report_due(uint32_t free_now, uint32_t &lowest_reported) {
  if (free_now >= kStackLowBytes || free_now + kStackReportStepBytes > lowest_reported)
    return false;
  lowest_reported = free_now;
  return true;
}

struct TaskStackInfo {
  std::string name;
  uint32_t total = 0;     // Stack-Größe in Byte
  int64_t free_min = -1;  // kleinster freier Rest seit Start des Tasks in Byte; -1 = nicht gemessen
  bool running = true;    // Task existiert gerade
};

inline std::string format_task_stack(const TaskStackInfo &t) {
  char b[128];
  if (t.free_min < 0) {
    snprintf(b, sizeof(b), "  %-16s %s", t.name.c_str(), t.running ? LBA_T_SI_RUNNING_UNMEASURED : LBA_T_SI_NOT_RUN);
    return b;
  }
  const uint32_t free_b = t.free_min > (int64_t) t.total ? t.total : (uint32_t) t.free_min;  // gegen unplausible Werte absichern
  const unsigned used_pct = t.total > 0 ? (unsigned) (((uint64_t) (t.total - free_b) * 100 + t.total / 2) / t.total) : 0u;
  if (t.running)
    snprintf(b, sizeof(b), LBA_T_SI_STACK_RUNNING, t.name.c_str(), (unsigned) free_b, (unsigned) t.total, used_pct,
             free_b < kStackLowBytes ? LBA_T_SI_LOW : "");
  else
    snprintf(b, sizeof(b), LBA_T_SI_STACK_LAST, t.name.c_str(), (unsigned) free_b,
             (unsigned) t.total, used_pct, free_b < kStackLowBytes ? LBA_T_SI_LOW : "");
  return b;
}

// Mehrzeiliger Text: Überschrift + eine Zeile je Task (Console::print setzt das Präfix je Zeile).
inline std::string format_task_stacks(const std::vector<TaskStackInfo> &tasks) {
  std::string s = LBA_T_SI_STACK_HEADER;
  for (const auto &t : tasks)
    s += "\n" + format_task_stack(t);
  return s;
}

// Urheber- und Herkunftsangabe: erscheint in "status" (immer, über der Versionszeile) und ist nach der Lizenz (README, Abschnitt
// Lizenz) ein Teil der Urheber- und Herkunftsangaben, der nicht entfernt werden darf. Bewusst nicht in den Sprachtabellen:
// in jeder Sprache derselbe Wortlaut.
constexpr const char *kAuthorLine = "Author: Rajiva Stevenson, Support: https://github.com/rajiva35/lin-bus-adapter";

struct NetStatus {
  uint8_t wifi_state = 0;  // 0 aus, 1 an (nicht verbunden), 2 an und verbunden (wie NetControl::wifi_state())
  std::string ssid;        // nur bei wifi_state 2: Netz, mit dem verbunden ist (wifi.ssid oder wifi.ssid2); leer = unbekannt
  std::string ip;
  int rssi = 0;            // dBm, 0 = unbekannt
  bool mqtt_connected = false;
  bool mqtt_enabled = true;  // mqtt.enable
  bool mqtt_uri_set = true;  // mqtt.uri nicht leer
  std::string ota;         // Kurztext, z. B. "bereit", "Download 45 %"
};

inline std::string format_net_status(const NetStatus &n) {
  std::string s = LBA_T_SI_NET_PREFIX;
  if (n.wifi_state == 0) {
    s += std::string(LBA_T_SI_WIFI_LABEL) + LBA_T_OFF;
  } else if (n.wifi_state == 1) {
    s += std::string(LBA_T_SI_WIFI_LABEL) + LBA_T_SI_WIFI_ON_DISCONNECTED;
  } else {
    // Verbunden: statt "Wi-Fi" der Netzname, damit man sieht, über welches der beiden Netze (wifi.ssid / wifi.ssid2) die Verbindung läuft.
    // Steuerzeichen im Namen (SSIDs sind beliebige Bytes) würden die Konsolenausgabe stören und werden durch '?' ersetzt.
    std::string name;
    for (char ch : n.ssid)
      name += ((unsigned char) ch < 0x20 || ch == 0x7f) ? '?' : ch;
    s += name.empty() ? std::string(LBA_T_SI_WIFI_LABEL) : name + " ";
    s += LBA_T_SI_CONNECTED;
    if (!n.ip.empty() || n.rssi != 0) {
      s += " (";
      if (!n.ip.empty())
        s += n.ip;
      if (n.rssi != 0)
        s += std::string(n.ip.empty() ? "" : ", ") + std::to_string(n.rssi) + " dBm";
      s += ")";
    }
  }
  // MQTT: immer angeben, ob an oder aus (mqtt.enable, mqtt.uri), auch bei ausgeschaltetem WLAN.
  s += " | MQTT ";
  if (!n.mqtt_enabled)
    s += LBA_T_SI_MQTT_DISABLED;
  else if (!n.mqtt_uri_set)
    s += LBA_T_SI_MQTT_NO_URI;
  else
    s += n.mqtt_connected ? LBA_T_SI_CONNECTED : LBA_T_SI_WIFI_ON_DISCONNECTED;  // "on, not connected"
  if (!n.ota.empty())
    s += " | OTA " + n.ota;
  return s;
}

}  // namespace lin_bus_adapter
