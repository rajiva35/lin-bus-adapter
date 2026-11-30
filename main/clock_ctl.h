// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Uhr-Steuerung des Slave-Betriebs (host-testbar, ohne ESP-IDF-Aufrufe; alles Plattformnahe kommt über Hooks).
//
//   * Zeit direkt setzen (MQTT clock/set_time/set, RS485 #:Ct>HHMMSS#): stellt die System-Uhr des ESP auf die Uhrzeit und schreibt sie
//     anschließend in den CP Plus. Das Datum behält die System-Uhr; ist sie noch nicht gültig (kein NTP), dient das Build-Datum als
//     Platzhalter, damit die Uhr als gültig gilt (Jahr >= 2019, wie bei ESPHome). Der CP Plus braucht nur die Uhrzeit.
//   * Richtung: Flag "clock.from_cp" (RS485 #:Ct<1#, MQTT clock/from_cp/set). Aus (Standard) = die ESP-Uhr (SNTP oder gesetzt) stellt den
//     CP Plus. An = der CP Plus stellt die ESP-Uhr; SNTP wird dann nicht benutzt (zwei Quellen würden sich überschreiben).
//     Das Flag gilt nur im Slave-Betrieb und nicht im Observer-Modus (set_available).
#include <cstdint>
#include <ctime>
#include <functional>
#include <string>

namespace lin_bus_adapter {

struct ClockHms {
  int h = 0, m = 0, s = 0;
};

constexpr int CLOCK_MIN_YEAR = 2019;     // erst ab diesem Jahr gilt die System-Uhr als gültig (wie ESPHome)
constexpr int CLOCK_CP_TOLERANCE_S = 2;  // CP Plus -> ESP: erst ab dieser Abweichung wird die ESP-Uhr nachgestellt

// "HH:MM:SS", "HH:MM" oder sechs Ziffern "HHMMSS" (Home-Assistant-Textfeld bzw. Handeingabe). false = ungültig.
bool clock_parse_time(const std::string &in, ClockHms *out);
// Dezimalzahl HHMMSS (RS485): 0..235959, die Ziffern müssen gültige Stunden/Minuten/Sekunden ergeben.
bool clock_hms_from_int(int32_t v, ClockHms *out);
std::string clock_format(const ClockHms &t);  // "HH:MM:SS"

// Zeitpunkt (lokale Zeit laut TZ) für die Uhrzeit t. now ungültig (Jahr < CLOCK_MIN_YEAR) -> Datum von fallback.
// nearest = false: Datum von now. nearest = true: gestern/heute/morgen, je nachdem was now am nächsten liegt (Mitternachtswechsel).
time_t clock_target(time_t now, const ClockHms &t, time_t fallback, bool nearest);
bool clock_time_valid(time_t t);
time_t clock_build_time();  // Übersetzungszeitpunkt (__DATE__/__TIME__) als Platzhalter

enum class ClockResult : uint8_t {
  OK = 0,
  NOT_AVAILABLE,  // nicht im Slave-Betrieb (Master oder Observer)
  CP_NOT_READY,   // CP Plus unbekannt, C3-Version, Gerät nicht bereit oder Uhr nicht gültig
  BAD_TIME,       // ungültige Uhrzeit
  INTERNAL,       // z. B. Speichern fehlgeschlagen
};

class ClockControl {
 public:
  struct Hooks {
    std::function<time_t()> now;                  // Standard: ::time
    std::function<void(time_t)> set_system;       // System-Uhr stellen (settimeofday)
    std::function<bool()> write_cp;               // ESP-Uhr in den CP Plus schreiben (action_write_time)
    std::function<void(bool)> sntp_enable;        // SNTP erlauben (true) / nicht benutzen (false)
    std::function<bool(bool)> persist_from_cp;    // Flag dauerhaft speichern (false = misslungen)
    std::function<void(bool)> on_from_cp_changed; // Zustand geändert (z. B. für MQTT), optional
  };

  explicit ClockControl(Hooks h, time_t fallback = 0);

  // Slave-Betrieb ohne Observer. Nur dann wirken Flag und Befehle.
  void set_available(bool a);
  bool available() const { return this->available_; }

  bool from_cp() const { return this->from_cp_; }  // gespeicherte Einstellung
  bool effective() const { return this->available_ && this->from_cp_; }

  // Einstellung übernehmen (Start, cfg set): ohne Speichern.
  void apply_from_cp(bool on);
  // Einstellung übernehmen und dauerhaft speichern (RS485 Ct<, MQTT).
  ClockResult set_from_cp(bool on);

  // Uhrzeit setzen: ESP-Uhr stellen, dann in den CP Plus schreiben.
  ClockResult set_time(const ClockHms &t);
  // Aktuelle ESP-Uhr in den CP Plus schreiben (wie clock/sync/set).
  ClockResult sync_to_cp();

  // Status-Frame des CP Plus (Uhrzeit). Bei effective() wird die ESP-Uhr nachgestellt.
  void on_cp_time(int h, int m, int s);

 protected:
  time_t now_() const;

  Hooks hooks_;
  time_t fallback_;
  bool available_{false};
  bool from_cp_{false};
};

}  // namespace lin_bus_adapter
