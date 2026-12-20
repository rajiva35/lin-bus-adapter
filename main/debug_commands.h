// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Debugger-Befehle für die USB-Konsole: Rolle, Logsteuerung, Systemstatus und (im Master-Betrieb) alle "lin ..."-Befehle.
// Reine Logik ohne ESP-IDF-Aufrufe; Systemfunktionen kommen über SystemOps (host-testbar).
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "console.h"
#include "lin_master.h"
#include "lin_scheduled.h"
#include "ota_control.h"
#include "pin_control.h"
#include "role.h"
#include "sdkconfig.h"
#include "status_info.h"

namespace lin_bus_adapter {

struct SystemOps {
  std::function<void()> reboot;
  std::function<bool(LinRole)> store_role;
  std::function<bool()> factory_reset;  // löscht die komplette NVS-Konfiguration (Rolle, cfg, WLAN, Token); false = misslungen
  // Laufzeit-Log-Level in der Skala von ESP-IDF: 0 none, 1 error, 2 warn, 3 info, 4 debug, 5 verbose.
  // tag leer = alle Komponenten (Netzwerk-Stack bleibt bei INFO), sonst nur dieser Tag.
  std::function<void(int, const std::string &)> set_log_level;
  std::function<std::string()> bt_status;   // Zeile "Bluetooth: ..." für status; leer = Bluetooth gehört nicht zum Build
  std::function<void(int)> save_log_level;  // "log level save": Level für Softwareneustarts sichern, -1 = Sicherung löschen (nicht gesetzt: Befehl nicht verfügbar)
  std::function<int()> saved_log_level;     // gesicherter Level (0..5) oder -1; nicht gesetzt = keine Angabe in "status"
  std::function<int()> get_log_level;  // aktueller Laufzeit-Level (ESP-IDF-Skala); nicht gesetzt = keine Log-Zeile in "status"
  std::function<uint32_t()> free_heap;
  std::function<uint32_t()> uptime_s;
  // Weitere Angaben für "status". Alle optional: nicht gesetzt = die Zeile fehlt.
  std::function<uint32_t()> min_free_heap;                // kleinster freier Heap seit dem Start
  std::function<uint32_t()> largest_free_block;           // größter zusammenhängender freier Heap-Block (Fragmentierung)
  std::function<std::string()> reset_reason;              // Grund des letzten Neustarts (Klartext)
  std::function<std::string()> firmware_info;             // z. B. "Version 0.1.0, Image ota_0, bestätigt"
  std::function<bool(NetStatus *)> net_status;            // false = Netzwerk-Teil nicht vorhanden
  std::function<bool()> config_dirty;                     // ungespeicherte cfg-Änderungen vorhanden
  std::function<std::vector<TaskStackInfo>()> task_stacks;  // freier Stack aller eigenen Tasks
  std::function<std::string()> debug_info;                // weitere Zeilen, nur bei Log-Stufe debug (z. B. MQTT-Outbox, Discovery-Größe); leer = keine
  // OTA-Update per Konsole (Befehl "ota"). Alle drei müssen gesetzt sein, sonst gibt es den Befehl nicht.
  std::function<std::string()> ota_status;  // Klartext des Zustands
  std::function<OtaTrigger()> ota_start;
  std::function<OtaCancel()> ota_cancel;
};

struct DebugContext {
  Console *console = nullptr;
  lin::LinMaster *master = nullptr;  // nur im Master-Betrieb gesetzt
#if CONFIG_LIN_MASTER_BREAK_TESTER
  lin::ScheduledFrame *hdr = nullptr;  // Break-Test: periodisch Header senden ("lin hdr"), läuft im Master-Task
#endif
  static constexpr size_t kRepeatSlots = 8;
  lin::ScheduledFrame *rep[kRepeatSlots] = {};  // "lin repeat": bis zu 8 wiederholte Aufträge nebeneinander, jeder ein Master-Gerät im Master-Task
  LinRole requested = LinRole::SLAVE;  // in NVS/Konfiguration gewählte Rolle
  LinRole active = LinRole::SLAVE;     // tatsächlich laufende Rolle (kann abweichen, z. B. wenn die Bus-Prüfung scheitert)
  int max_log_level = -1;              // höchster einkompilierter Level (CONFIG_LOG_MAXIMUM_LEVEL), -1 = unbekannt
  int default_log_level = 3;           // Level (ESP-IDF-Skala), auf das "log on" zurückschaltet
  int core_compile_level = 5;          // LBA_LIN_CORE_LOG_LEVEL (Übersetzungszeit, ESPHome-Skala 3 INFO … 7 VERY_VERBOSE), nur für Hinweise
  SystemOps ops;
  PinControl *pins = nullptr;  // Befehl "pin" (freie GPIO-Pins ändern); nicht gesetzt = es gibt den Befehl nicht
  bool safe_mode = false;      // dieser Start ignoriert die gespeicherte Konfiguration und Rolle (Start-Schutz, boot_guard.h)
  int safe_mode_starts = 0;    // Anzahl der Fehlstarts in Folge, die den Safe Mode ausgelöst haben (nur für die Anzeige)
  // Kennungen der aktiven Master-Geräte ("a, b"); leer = keine. Mit aktiven Geräten geben diese die Leitung vor: lin baud/brk/cs ändern nichts.
  std::function<std::string()> line_owners;
  int fault_pin = -1;                    // GPIO des Fault-Pins (-1 = nicht konfiguriert), nur für die Anzeige in "lin status"
  std::function<void()> master_changed;  // nach lin brk/cs/echo/baud: Stand des Masters in die Konfiguration übernehmen (ungespeichert)
};

// Registriert help-ergänzende Befehle: status, role, reboot, ota (nur mit ops.ota_*), pin (nur mit pins), factory-reset, log, lin.
void register_debug_commands(DebugContext &ctx);

// Eine Zeile pro Transaktion, z. B.:  LIN SUB id=0x21 pid=0x61 enhanced len=3 [11 22 33] crc=0xAB -> OK 12.3 ms
std::string format_lin_result(const lin::Request &rq, const lin::Result &r);

}  // namespace lin_bus_adapter
