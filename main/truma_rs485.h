// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// RS485-Schnittstelle (Befehl CS, Adresse 1) der iNet-Box-Emulation (Slave-Device inetbox): Lesen und Steuern der Heizung, des Warmwassers, des
// Energiemix und der Aventa-Klimaanlage. Reine Logik ohne Truma-Kern (host-testbar): Die Bridge (truma_bridge.cpp) liefert die Werte als einfache Zahlen
// und führt die Wünsche aus.
//
// Threads: Die Methoden von Rs485Device laufen im RS485-Task, set_*() und process() in der Main-Loop (TrumaBridge::loop). Alles hinter einem Mutex.
//   Lesen:     Schnappschuss der letzten Statusframes des CP Plus, nie Busverkehr. Solange der CP Plus nicht verbunden ist (set_online(false)) oder noch kein
//              Status kam: Rs485Device-Fehler OFFLINE (0x0F); die Werte werden beim Verlust der Verbindung verworfen, es gibt keine veralteten Werte.
//   Schreiben: Die Truma-Actions dürfen nur in der Main-Loop laufen. rs485_write() prüft, merkt den Wunsch vor und antwortet sofort; process() führt ihn
//              in der Main-Loop über dieselben Wege aus wie ein MQTT-Befehl. Mehrere Wünsche für dieselbe Funktion vor dem nächsten Lauf werden zusammengefasst
//              (der letzte gilt), die Reihenfolge verschiedener Funktionen bleibt erhalten.
//   Schreibstatus (Meta-Funktion 0x03): RUNNING ab der Annahme, am Ende OK, wenn alle Wünsche des Auftrags von der Truma-Anwendung angenommen wurden
//              (wie "command_result" bei MQTT: angenommen heißt nicht, dass der CP Plus den Wert schon übernommen hat), sonst FAILED. Den Wert liest der Client
//              nach einigen Sekunden zurück.
#include <cstdint>
#include <functional>
#include <mutex>
#include <vector>

#include "rs485_device.h"

namespace lin_bus_adapter {

namespace truma_rs485 {

// Funktionen (Teil des RS485-Protokolls, nie ändern). Zahlen in der Zeile = Wertebereich beim Schreiben.
constexpr uint8_t FN_ROOM_TARGET = 0x10;  // r/w  Raum-Soll: 0 aus, 5..30 °C
constexpr uint8_t FN_FAN = 0x11;          // r/w  Gebläse: 0 aus, 1 eco/night, 2 high/auto, 3 boost
constexpr uint8_t FN_WATER = 0x12;        // r/w  Warmwasser-Soll: 0 aus, 1 eco (40 °C), 2 high (60 °C), 3 boost (80 °C)
constexpr uint8_t FN_MIX = 0x13;          // r/w  Energiemix: 0 gas/diesel, 1 mix_1 (900 W), 2 mix_2 (1800 W), 3 electric_1, 4 electric_2
constexpr uint8_t FN_STATUS = 0x14;       // r    Statuswort (BIT_*)
constexpr uint8_t FN_ERROR = 0x15;        // r    Fehlercode (high * 100 + low, 0 = kein Fehler)
constexpr uint8_t FN_ROOM_TEMP = 0x16;    // r    Ist-Temperatur Raum in 0,1 °C (int16, 0xFFFF = unbekannt)
constexpr uint8_t FN_WATER_TEMP = 0x17;   // r    Ist-Temperatur Warmwasser in 0,1 °C (int16, 0xFFFF = unbekannt)
constexpr uint8_t FN_POWER = 0x18;        // r    Elektro-Leistung in W (0, 900, 1800)
constexpr uint8_t FN_AC_MODE = 0x20;      // r/w  Klima: 0 aus, 1 Lüftung, 2 Kühlen, 3 Heizen, 4 Auto            (nur mit gemeldeter Klimaanlage)
constexpr uint8_t FN_AC_VENT = 0x21;      // r/w  Klima-Gebläse: 0 low, 1 mid, 2 high, 3 night, 4 auto
constexpr uint8_t FN_AC_TARGET = 0x22;    // r/w  Klima-Soll: 0 aus, 16..31 °C
constexpr uint8_t FN_AC_TEMP = 0x23;      // r    Klima-Ist-Temperatur in 0,1 °C (int16, 0xFFFF = unbekannt)
constexpr uint8_t FN_AC_LIGHT = 0x24;     // r/w  Klima-Beleuchtung: 0..5
// Timer der iNet Box (wie die gestagten MQTT-Werte timer/*: Werte vormerken, "aktiv" schickt sie an den CP Plus, bei laufendem Timer gilt jede Änderung sofort).
// Start und Stopp sind breite Funktionen (11 Bit, rs485_device.h): eine Uhrzeit auf die Minute in einem Schreibzugriff, ohne unsinnige Zwischenzeiten.
constexpr uint8_t FN_TIMER_START = rs485_wide_fn(0);  // 0xC0 r/w  Timer-Start in Minuten seit 00:00 (0..1439)
constexpr uint8_t FN_TIMER_STOP = rs485_wide_fn(1);   // 0xC8 r/w  Timer-Stopp in Minuten seit 00:00 (0..1439)
constexpr uint8_t FN_TIMER_ROOM = 0x30;               // r/w  Timer Raum-Soll: 0 aus, 5..30 °C
constexpr uint8_t FN_TIMER_FAN = 0x31;                // r/w  Timer Gebläse: 1 eco/night, 2 high/auto, 3 boost (0 gibt es hier nicht)
constexpr uint8_t FN_TIMER_WATER = 0x32;              // r/w  Timer Warmwasser: 0 aus, 1 eco (40 °C), 2 high (60 °C), 3 boost (80 °C)
constexpr uint8_t FN_TIMER_MIX = 0x33;                // r/w  Timer Energiemix: 0 gas/diesel, 1 mix_1, 2 mix_2, 3 electric_1, 4 electric_2
constexpr uint8_t FN_TIMER_ACTIVE = 0x34;             // r/w  Timer aktiv: 1 = die vorgemerkten Werte an den CP Plus schicken, 0 = Timer ausschalten

constexpr uint16_t kUnknown = 0xFFFF;  // Temperatur unbekannt

// Statuswort (Bit 0 ist das niedrigste, Bits 4..15 immer 0)
constexpr uint16_t BIT_ROOM_ACTIVE = 1u << 0;   // Raumheizung hat ein Soll
constexpr uint16_t BIT_WATER_ACTIVE = 1u << 1;  // Boiler hat ein Soll
constexpr uint16_t BIT_ERROR = 1u << 2;         // Heizung meldet einen Fehler
constexpr uint16_t BIT_AIRCON = 1u << 3;        // der CP Plus meldet eine Klimaanlage

bool is_known_fn(uint8_t fn);
bool is_aircon_fn(uint8_t fn);
bool is_timer_fn(uint8_t fn);
bool is_writable_fn(uint8_t fn);
bool value_valid(uint8_t fn, uint8_t value);       // Wertebereich beim Schreiben, 8 Bit (streng, anders als MQTT wird nichts gerundet oder begrenzt)
bool value_valid16(uint8_t fn, uint16_t value);    // dasselbe für die breiten Funktionen (Start/Stopp 0..1439)

// Zustand der Heizung (vom letzten Statusframe), von der Bridge in die RS485-Codes umgerechnet
struct Heater {
  uint8_t room_target = 0;  // 0 aus, 5..30
  uint8_t fan = 0;          // 0..3
  uint8_t water = 0;        // 0..3
  uint8_t mix = 0;          // 0..4
  bool room_active = false, water_active = false, has_error = false;
  uint16_t error_code = 0;
  uint16_t room_temp = kUnknown, water_temp = kUnknown;  // 0,1 °C (int16 als uint16)
  uint16_t power_w = 0;
};

// Zustand der Klimaanlage (Aventa, manuell)
struct Aircon {
  uint8_t mode = 0, vent = 0;  // 0..4
  uint8_t target = 0;          // 0 aus, 16..31
  uint8_t light = 0;           // 0..5
  uint16_t temp = kUnknown;    // 0,1 °C
};

// Timer der iNet Box (gestagte Werte wie bei MQTT, in RS485-Codes umgerechnet)
struct Timer {
  bool active = false;
  uint16_t start = 0, stop = 0;  // Minuten seit 00:00
  uint8_t room = 0;              // 0 aus, 5..30
  uint8_t fan = 1;               // 1..3
  uint8_t water = 0;             // 0..3
  uint8_t mix = 0;               // 0..4
};

}  // namespace truma_rs485

class TrumaRs485 : public Rs485Device {
 public:
  // Führt einen Wunsch aus (Main-Loop): true = von der Truma-Anwendung angenommen.
  using ApplyFn = std::function<bool(uint8_t fn, uint16_t value)>;

  // ---- Main-Loop ----
  void set_online(bool online);       // CP Plus verbunden; beim Übergang auf false werden die Werte verworfen
  void set_bus_fault(bool fault);
  void set_aircon_present(bool present);  // der CP Plus meldet eine Klimaanlage (sonst antworten die Klimafunktionen mit UNKNOWN_FUNCTION)
  void set_heater(const truma_rs485::Heater &h);
  void set_aircon(const truma_rs485::Aircon &a);
  void set_timer(const truma_rs485::Timer &t);  // Timer-Status vom CP Plus ist da (die gestagten Werte sind geladen); bis dahin antworten die Timer-Funktionen mit OFFLINE
  // Führt die vorgemerkten Wünsche der Reihe nach aus und setzt danach den Schreibstatus. Ohne Wünsche passiert nichts.
  void process(const ApplyFn &apply);

  // ---- Rs485Device (RS485-Task) ----
  bool rs485_online() const override;
  bool rs485_bus_fault() const override;
  uint8_t rs485_write_state() const override;
  uint8_t rs485_read(uint8_t fn, uint16_t *value) override;
  uint8_t rs485_write(uint8_t fn, uint8_t value) override;
  uint8_t rs485_write16(uint8_t fn, uint16_t value) override;

 private:
  struct Req {
    uint8_t fn;
    uint16_t value;
  };
  uint8_t queue_(uint8_t fn, uint16_t value);  // gemeinsamer Teil von rs485_write/rs485_write16 (Prüfung vorher, Sperre wird hier genommen)
  mutable std::mutex mu_;
  bool online_ = false, fault_ = true, ac_present_ = false;
  bool heater_valid_ = false, ac_valid_ = false, timer_valid_ = false;
  truma_rs485::Heater heater_;
  truma_rs485::Aircon ac_;
  truma_rs485::Timer timer_;
  std::vector<Req> q_;                 // vorgemerkte Wünsche, je Funktion höchstens einer
  uint8_t write_state_ = RS485_WS_IDLE;
  bool batch_failed_ = false;          // im laufenden Auftrag wurde mindestens ein Wunsch nicht angenommen
};

}  // namespace lin_bus_adapter
