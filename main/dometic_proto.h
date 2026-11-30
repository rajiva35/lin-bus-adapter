// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Dometic-Kühlschrank der 10er-Serie (CI-Bus): Protokoll als reine Funktionen (nur Bytes rein, Bytes raus, kein Bus, kein MQTT).
// Byte-Layout: docs/CIBUS_DOMETIC.md. Host-testbar.
#include <cstdint>
#include <string>

namespace lin_bus_adapter {
namespace dometic {

constexpr uint8_t kIdControl = 0x0B;  // Steuerung, vom Master
constexpr uint8_t kIdStatus = 0x0C;   // Status, vom Kühlschrank
constexpr uint8_t kFrameLen = 8;

// Betriebsart (Status D0 Bit 3-4). Der Wert 1 kommt in der Beschreibung nicht vor.
enum class Mode : uint8_t { PERFORMANCE = 0, UNKNOWN = 1, SILENT = 2, TURBO = 3 };
// Versorgung (Status D0 Bit 0-1). Der Wert 3 kommt in der Beschreibung nicht vor.
enum class Source : uint8_t { AC = 0, DC24 = 1, DC12 = 2, UNKNOWN = 3 };

struct Status {
  bool power_on = false;   // D7 Bit 7
  Source source = Source::UNKNOWN;
  Mode mode = Mode::UNKNOWN;
  uint8_t step = 0;        // D1, Kühlstufe 1..5 (0 = nicht plausibel gelesen)
  bool compressor_on = false;   // D0 Bit 6
  bool condenser_fan_on = false;  // D2 Bit 1
  bool door_open = false;  // D2 Bit 5
  bool fan1_present = false;  // D3 Bit 2
  bool fan2_present = false;  // D3 Bit 3
  uint8_t error_code = 0;  // D6 Bit 0-6
  uint8_t page = 0;        // D7 Bit 0-1
  bool lock = false;       // D7 Bit 2 (nur lesen)
  bool sync = false;       // D7 Bit 3
  bool c_mode = false;     // D7 Bit 4 (nur lesen)
};

bool operator==(const Status &a, const Status &b);
inline bool operator!=(const Status &a, const Status &b) { return !(a == b); }

// Stufe 1..5?
constexpr bool step_valid(uint8_t s) { return s >= 1 && s <= 5; }

// Zerlegt die 8 Statusbytes (Frame 0x0C).
Status decode_status(const uint8_t d[8]);

// Gewünschte Änderung: nur die gesetzten Felder werden gegenüber dem gelesenen Status geändert.
struct Want {
  bool has_power = false, power = false;
  bool has_mode = false;
  Mode mode = Mode::PERFORMANCE;
  bool has_step = false;
  uint8_t step = 0;
  bool any() const { return has_power || has_mode || has_step; }
  void merge(const Want &o);  // Felder von o überschreiben
};

// Zielwerte: der gelesene Status, darüber die gewünschte Änderung.
struct Target {
  bool power_on = false;
  Mode mode = Mode::PERFORMANCE;
  uint8_t step = 1;
};
Target make_target(const Status &cur, const Want &w);

// Steuerframe 0x0B (8 Bytes). Die Versorgungsbits kommen aus dem gelesenen Status (nie aus dem Wunsch). sync = SYNC-Bit (D7 Bit 3).
void build_control(const Status &cur, const Target &t, bool sync, uint8_t out[8]);

// Stimmt der gelesene Status mit dem Ziel überein (Ein/Aus, Betriebsart, Stufe)?
bool target_reached(const Status &now, const Target &t);

// Texte für MQTT (feste englische Texte, Daten statt Meldungen).
const char *mode_text(Mode m);      // "performance", "silent", "turbo", "unknown"
const char *source_text(Source s);  // "AC", "DC12", "DC24", "unknown"
bool parse_mode(const std::string &s, Mode *out);   // Groß-/Kleinschreibung egal; nur performance/silent/turbo
bool parse_onoff(const std::string &s, bool *out);  // ON/OFF, Groß-/Kleinschreibung egal
bool parse_step(const std::string &s, uint8_t *out);  // "1".."5"
// Text für diagnostics.error, solange das Gerät nicht antwortet (offline). Fester englischer Text wie die übrigen Fehlertexte.
inline constexpr const char *kOfflineText = "No response from fridge";
std::string error_text(uint8_t code);  // "none", "W01 Defrost NTC1 defective", ..., "unknown"

// RS485 (Befehl CM, docs/RS485.md): Betriebsart 0 Performance, 1 Silent, 2 Turbo (lesen zusätzlich 3 = unbekannt), nicht die Gerätecodierung.
uint8_t mode_to_rs485(Mode m);
bool rs485_to_mode(uint8_t v, Mode *out);  // nur 0..2
// Statuswort (RS485-Funktion 0x14, 16 Bit): Bit 0 Ein/Aus · Bit 1-2 Betriebsart (mode_to_rs485) · Bit 3-5 Kühlstufe (0 = nicht plausibel) ·
// Bit 6-7 Versorgung (0 AC, 1 DC24, 2 DC12, 3 unbekannt) · Bit 8 Kompressor · Bit 9 Verflüssigerlüfter · Bit 10 Tür offen · Bit 11 Fehler vorhanden · Bit 12-15 immer 0.
uint16_t status_word(const Status &s);

// Zustand als JSON (retained auf <base>/master/dom_rc10/state): { "status": {...}, "diagnostics": {...} }.
std::string state_json(const Status &s, bool online);

}  // namespace dometic
}  // namespace lin_bus_adapter
