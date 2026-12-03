// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Alde-Heizung am CI-Bus (Compact 3020 und 3030 Plus): Protokoll als reine Funktionen (nur Bytes rein, Bytes raus, kein Bus, kein MQTT).
// Quellen (Sekundärquellen, nicht von Alde): daviddootson/alde_3030_plus (PROTOCOL.md, alde_mqtt.py), holdestmade/esphome-alde-3020, CI-Alde.md des Nutzers.
// Die 3020 ist NICHT am Gerät geprüft: Ihr Anmeldeframe (Function-ID 0x0001) und das Gasventil-Bit sind Annahmen (docs/ALDE_CI.md). Host-testbar.
#include <cstdint>
#include <string>

namespace lin_bus_adapter {
namespace alde {

constexpr uint8_t kIdControl = 0x1A;  // Steuerung, vom Master (Wunschzustand komplett)
constexpr uint8_t kIdInfo = 0x1B;     // Status, vom Panel (PID 0x5B)
constexpr uint8_t kIdDiag = 0x3C;     // Anmeldung (Read By Identifier), vom Master; keine Antwort nötig
constexpr uint8_t kFrameLen = 8;

enum class Variant : uint8_t { A3020, A3030P };

constexpr const char *kBusVersion = "0.1.0";  // Version des Beobachter-Codes für den internen Bus (alde_bus.*, alde_bus_mqtt.*), Anzeige in slave list und Home Assistant

// Unterschiede der Modelle. Nicht unterstützte Felder werden gelesen, aber nie aus einem Wunsch geschrieben.
struct Caps {
  bool zone2;            // zweite Zone (Sollwert Byte 4, Istwert Byte 1)
  bool ac_auto;          // Byte 5 Bit 6 schreibbar (AC-Automatik)
  bool water_auto;       // Wassermodus 3 = Auto
  uint16_t function_id;  // Function-ID im Anmeldeframe (little-endian in Byte 6/7)
};
Caps caps(Variant v);

// Temperaturwert mit Sonderfällen (Istwerte: 0xFB..0xFF, Sollwerte: 0x3B..0x3F).
enum class TempState : uint8_t { VALUE, BELOW, ABOVE, NO_SENSOR, UNUSED, INVALID };
struct Temp {
  TempState state = TempState::INVALID;
  int16_t x10 = 0;  // nur bei VALUE: Zehntel Grad Celsius
  bool valid() const { return state == TempState::VALUE; }
};
bool operator==(const Temp &a, const Temp &b);

Temp decode_actual(uint8_t raw);    // 0x00..0xFA = raw*0,5-42 °C; FB unter -42, FC über 83, FD kein Fühler, FE nicht benutzt, FF ungültig
Temp decode_setpoint(uint8_t raw6);  // Bit 0-5: 0x00..0x32 = 5..30 °C in 0,5-Schritten; 3B unter 5, 3C über 30, 3D Fühler, 3E unbenutzt, 3F ungültig, Rest ungültig
bool encode_setpoint(int16_t x10, uint8_t *raw6);  // 50..300 in Schritten zu 5, sonst false

enum class Water : uint8_t { OFF = 0, NORMAL = 1, BOOST = 2, AUTO = 3 };

struct Status {
  Temp zone1_temp, zone2_temp, outdoor_temp;  // Byte 0..2
  Temp zone1_set, zone2_set;                  // Byte 3 / 4 (Bit 0-5)
  bool gas_on = false;                        // Byte 3 Bit 6
  bool gas_valve_open = false;                // Byte 3 Bit 7 (Rückmeldung des Panels)
  uint8_t electric_kw = 0;                    // Byte 4 Bit 6-7
  bool panel_on = false;                      // Byte 5 Bit 0
  bool panel_busy = false;                    // Byte 5 Bit 1
  bool error = false;                         // Byte 5 Bit 2
  Water water = Water::OFF;                   // Byte 5 Bit 3-4
  bool ac_available = false;                  // Byte 5 Bit 5
  bool ac_auto = false;                       // Byte 5 Bit 6
  bool pump_running = false;                  // Byte 5 Bit 7
  uint8_t raw3 = 0, raw4 = 0, raw5 = 0;       // Rohbytes für das Zurückschreiben (Lesen-Ändern-Schreiben)
};
Status decode_status(const uint8_t d[8]);

// Gewünschte Änderung: nur die gesetzten Felder werden gegenüber dem gelesenen Status geändert.
struct Want {
  bool has_set1 = false;
  int16_t set1_x10 = 0;
  bool has_set2 = false;
  int16_t set2_x10 = 0;
  bool has_gas = false, gas = false;
  bool has_kw = false;
  uint8_t kw = 0;
  bool has_panel = false, panel = false;
  bool has_water = false;
  Water water = Water::OFF;
  bool has_ac_auto = false, ac_auto = false;
  bool any() const;
  void merge(const Want &o);  // Felder von o überschreiben
  // Wünsche, die das Modell nicht kennt (Zone 2, AC-Automatik, Wassermodus Auto), entfernen. true = alles blieb erhalten.
  bool restrict_to(const Caps &c);
};

// Zielwerte: der gelesene Status, darüber die gewünschte Änderung.
struct Target {
  int16_t set1_x10 = 50;
  uint8_t set1_raw = 0, set2_raw = 0;
  bool gas = false;
  uint8_t kw = 0;
  bool panel = false;
  Water water = Water::OFF;
  bool ac_auto = false;
};
// Ohne gelesenen gültigen Sollwert: 5,0 °C (Frostschutz, die kleinste Annahme). Zone 2 und AC-Automatik bleiben wie gelesen.
Target make_target(const Status &cur, const Want &w, const Caps &c);

// Steuerframe 0x1A (8 Bytes): Byte 0..2 = 0, Byte 3/4/5 aus dem Ziel, alle nicht schreibbaren Bits (Gasventil, Busy, Fehler, AC, Pumpe) aus dem gelesenen Status.
void build_control(const Status &cur, const Target &t, uint8_t out[8]);
// Anmeldeframe 0x3C: 10 06 B2 00 DE 41 <Function-ID lo> <hi>
void build_diag(const Caps &c, uint8_t out[8]);

// Stimmt der gelesene Status mit dem Ziel überein?
bool target_reached(const Status &now, const Target &t, const Caps &c);

// Texte für MQTT (feste englische Texte)
const char *water_text(Water w);  // "off", "normal", "boost", "auto"
bool parse_onoff(const std::string &s, bool *out);       // ON/OFF, Groß-/Kleinschreibung egal
bool parse_water(const std::string &s, Water *out);      // off/normal/boost/auto
bool parse_kw(const std::string &s, uint8_t *out);       // "0".."3", auch "off", "1kW".."3kW" (Select-Optionen)
bool parse_setpoint(const std::string &s, int16_t *x10);  // "5".."30" mit .0/.5; nur Vielfache von 0,5
const char *kw_text(uint8_t kw);                          // "off", "1kW", "2kW", "3kW"

// RS485 (Befehl CM, docs/RS485.md): Wassermodus 0..3 wie Water. Sollwert 0..50 = (T-5)*2. Statuswort (16 Bit):
// Bit 0 Panel an · Bit 1 Gas an · Bit 2 Gasventil offen · Bit 3-4 Strom kW · Bit 5-6 Wassermodus · Bit 7 Pumpe · Bit 8 AC vorhanden ·
// Bit 9 Fehler · Bit 10 Panel beschäftigt · Bit 11 AC-Automatik · Bit 12-15 immer 0.
uint16_t status_word(const Status &s);

// Zustand als JSON (retained auf <base>/master/<id>/state): { "status": {...}, "diagnostics": {...} }. Ungültige Temperaturen sind null.
std::string state_json(const Status &s, bool online, const Caps &c);

}  // namespace alde
}  // namespace lin_bus_adapter
