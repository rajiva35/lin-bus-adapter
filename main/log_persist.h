// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

// Gesicherter Log-Level für Softwareneustarts (Befehl "log level save"). Der Wert liegt im RTC-Speicher ohne Initialisierung (RTC_NOINIT_ATTR in
// main.cpp): er überlebt esp_restart(), Absturz (Panic) und Watchdog-Neustart, nicht aber das Abschalten der Spannung. Nach dem Einschalten ist der
// Inhalt zufällig; deshalb prüft diese Struktur Kennung und Prüfsumme, und main.cpp liest sie nur nach einem Neustart durch Software oder Watchdog.
// Hier nur die Logik ohne ESP-IDF, damit der Host-Test sie prüfen kann.
#pragma once

#include <cstdint>

namespace lin_bus_adapter {

struct LogSave {
  uint32_t magic;
  int32_t level;  // 0 none … 5 verbose (ESP-IDF-Skala)
  uint32_t check;
};

constexpr uint32_t kLogSaveMagic = 0x4C4C5356u;  // "LLSV"

inline uint32_t log_save_check(int32_t level) { return (kLogSaveMagic ^ 0x9E3779B9u) + (uint32_t) level * 2654435761u; }

// Sichert level (0..5). Andere Werte löschen den Eintrag. Gibt zurück, ob gesichert wurde.
inline bool log_save_set(LogSave *s, int level) {
  if (level < 0 || level > 5) {
    s->magic = 0;
    s->level = 0;
    s->check = 0;
    return false;
  }
  s->magic = kLogSaveMagic;
  s->level = level;
  s->check = log_save_check(level);
  return true;
}

inline void log_save_clear(LogSave *s) { log_save_set(s, -1); }

// Gesicherter Level (0..5) oder -1, wenn nichts oder Ungültiges drinsteht.
inline int log_save_get(const LogSave &s) {
  if (s.magic != kLogSaveMagic || s.level < 0 || s.level > 5 || s.check != log_save_check(s.level))
    return -1;
  return s.level;
}

}  // namespace lin_bus_adapter
