#pragma once
// Reine Logik für die erweiterte Ausgabe des Konsolenbefehls "status" (keine ESP-IDF-Aufrufe, host-testbar):
// Task-Namen und Stack-Größen an einer Stelle (damit Task-Erzeugung und Anzeige nicht auseinanderlaufen) sowie die Formatierung
// der Stack-Zeilen und der Netzwerkzeile. Die Messwerte liefert main.cpp über SystemOps (debug_commands.h).
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace lin_bus_adapter {

struct TaskSpec {
  const char *name;  // FreeRTOS-Name (höchstens 15 Zeichen), nach ihm sucht "status" den Task (xTaskGetHandle)
  uint32_t stack;    // Stack-Größe in Byte
};

// Eigene Tasks in main/. Die Erzeugung (xTaskCreatePinnedToCore) benutzt diese Werte, "status" zeigt dieselben.
constexpr TaskSpec kTaskConsole{"console", 8192};
constexpr TaskSpec kTaskRs485{"rs485", 6144};
constexpr TaskSpec kTaskNetWorker{"lba_netw", 8192};
constexpr TaskSpec kTaskMain{"lba_main", 8192};
constexpr TaskSpec kTaskOta{"ota_pull", 10240};  // läuft nur während eines Updates

// Freier Stack unter dieser Schwelle gilt als knapp (Markierung in "status"). Eigene Festlegung, kein Herstellerwert.
constexpr uint32_t kStackLowBytes = 512;

struct TaskStackInfo {
  std::string name;
  uint32_t total = 0;     // Stack-Größe in Byte
  int64_t free_min = -1;  // kleinster freier Rest seit Start des Tasks in Byte; -1 = nicht gemessen
  bool running = true;    // Task existiert gerade
};

inline std::string format_task_stack(const TaskStackInfo &t) {
  char b[128];
  if (t.free_min < 0) {
    snprintf(b, sizeof(b), "  %-16s %s", t.name.c_str(), t.running ? "läuft, Stack nicht gemessen" : "nicht aktiv (noch nicht gelaufen)");
    return b;
  }
  const uint32_t free_b = t.free_min > (int64_t) t.total ? t.total : (uint32_t) t.free_min;  // gegen unplausible Werte absichern
  const unsigned used_pct = t.total > 0 ? (unsigned) (((uint64_t) (t.total - free_b) * 100 + t.total / 2) / t.total) : 0u;
  if (t.running)
    snprintf(b, sizeof(b), "  %-16s mind. %5u von %5u Byte frei (Spitze %u %% belegt)%s", t.name.c_str(), (unsigned) free_b, (unsigned) t.total, used_pct,
             free_b < kStackLowBytes ? "  <-- KNAPP" : "");
  else
    snprintf(b, sizeof(b), "  %-16s nicht aktiv, letzter Lauf: mind. %5u von %5u Byte frei (Spitze %u %% belegt)%s", t.name.c_str(), (unsigned) free_b,
             (unsigned) t.total, used_pct, free_b < kStackLowBytes ? "  <-- KNAPP" : "");
  return b;
}

// Mehrzeiliger Text: Überschrift + eine Zeile je Task (Console::print setzt das Präfix je Zeile).
inline std::string format_task_stacks(const std::vector<TaskStackInfo> &tasks) {
  std::string s = "Stack je Task (kleinster freier Rest seit Start des Tasks):";
  for (const auto &t : tasks)
    s += "\n" + format_task_stack(t);
  return s;
}

struct NetStatus {
  uint8_t wifi_state = 0;  // 0 aus, 1 an (nicht verbunden), 2 an und verbunden (wie NetControl::wifi_state())
  std::string ip;
  int rssi = 0;            // dBm, 0 = unbekannt
  bool mqtt_connected = false;
  std::string ota;         // Kurztext, z. B. "bereit", "Download 45 %"
};

inline std::string format_net_status(const NetStatus &n) {
  std::string s = "Netz: WLAN ";
  if (n.wifi_state == 0)
    return s + "aus";
  if (n.wifi_state == 1) {
    s += "an, nicht verbunden";
  } else {
    s += "verbunden";
    if (!n.ip.empty() || n.rssi != 0) {
      s += " (";
      if (!n.ip.empty())
        s += n.ip;
      if (n.rssi != 0)
        s += std::string(n.ip.empty() ? "" : ", ") + std::to_string(n.rssi) + " dBm";
      s += ")";
    }
  }
  s += std::string(" | MQTT ") + (n.mqtt_connected ? "verbunden" : "nicht verbunden");
  if (!n.ota.empty())
    s += " | OTA " + n.ota;
  return s;
}

}  // namespace lin_bus_adapter
