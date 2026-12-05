// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Thetford-Kühlschrank (T2000 Kompressor, N4000 Absorber) am CI-Bus: Protokoll als reine Funktionen (nur Bytes rein, Bytes raus, kein Bus,
// kein MQTT). Byte-Layout und die Quellen samt offenen Annahmen: docs/CIBUS_THETFORD.md. Host-testbar.
#include <cstdint>
#include <string>

namespace lin_bus_adapter {
namespace thetford {

constexpr uint8_t kIdWake = 0x00;     // Header ohne Daten, weckt schlafende Slaves (beide Quellen senden ihn vor dem ersten Lesen)
constexpr uint8_t kIdControl = 0x0B;  // Steuerung, vom Master (immer 8 Bytes)
constexpr uint8_t kIdStatus = 0x0C;   // Status, vom Kühlschrank
constexpr uint8_t kFrameLen = 8;

enum class Variant : uint8_t { T2000, N4000 };

// Was ein Modell kann. Alles andere (Frames, Stufen, Fehlertexte) ist für beide gleich.
struct Caps {
  bool mode_select;   // Energiequelle wählbar (Auto, Gas, 12 V, 230 V). Der T2000 kennt nur Aus und Auto.
  bool door_heater;   // Türheizung (Byte 2 Bit 0)
  bool d_plus;        // D+ Signal (Byte 2 Bit 6)
  bool ac_voltage;    // Netzspannung (Byte 4)
  uint8_t off_code;   // Wert der unteren 3 Bit von Byte 0, den der Master für "aus" schreibt (Annahme je Modell, siehe Doku)
};
constexpr Caps caps(Variant v) {
  return v == Variant::N4000 ? Caps{true, true, true, true, 0x02} : Caps{false, false, false, false, 0x00};
}

// Energiequelle/Betriebsart (Byte 0, Bit 0-2). Die Zahlenwerte sind die RS485-Codierung (nicht die des Geräts).
enum class Mode : uint8_t { OFF = 0, AUTO = 1, GAS = 2, DC12 = 3, AC230 = 4, UNKNOWN = 5 };

// Gerätecode der unteren 3 Bit von Byte 0 für eine Betriebsart (OFF: der Wert hängt vom Modell ab, siehe Caps::off_code).
constexpr uint8_t mode_code(Mode m) {
  switch (m) {
    case Mode::AUTO: return 0x01;
    case Mode::GAS: return 0x03;
    case Mode::DC12: return 0x05;
    case Mode::AC230: return 0x07;
    default: return 0x00;
  }
}

struct Status {
  bool valid = false;        // aus einem gelesenen Frame dekodiert
  uint8_t code = 0;          // Byte 0, Bit 0-2 (roh)
  Mode mode = Mode::OFF;
  bool power_on = false;     // AUTO, GAS, DC12 oder AC230
  bool night = false;        // Byte 0, Bit 3, nur bei eingeschaltetem Gerät
  uint8_t fridge_level = 0;  // Byte 1, Low-Nibble: Stufe 1..5 (Rohwert 0..4), 0 = nicht plausibel
  uint8_t freezer_level = 0; // Byte 1, High-Nibble: Stufe 1..5, 0 = nicht plausibel
  bool door_heater = false;  // Byte 2, Bit 0 (N4000, Community-Tabelle)
  bool d_plus = false;       // Byte 2, Bit 6 (N4000)
  uint8_t error_code = 0;    // Byte 3
  uint8_t ac_volt = 0;       // Byte 4 in V (N4000, 0 = keine Netzspannung gemeldet)
  uint8_t dc_volt_x10 = 0;   // Byte 5 in 0,1 V
  uint8_t raw[8] = {};       // der Frame, wie gelesen
};

bool operator==(const Status &a, const Status &b);
inline bool operator!=(const Status &a, const Status &b) { return !(a == b); }

// Stufe 1..5?
constexpr bool level_valid(uint8_t s) { return s >= 1 && s <= 5; }

// Zerlegt die 8 Statusbytes (Frame 0x0C). Alle Felder werden dekodiert; welche davon ein Modell zeigt, steht in Caps.
Status decode_status(const uint8_t d[8]);

// Gewünschte Änderung: nur die gesetzten Felder werden gegenüber dem gelesenen Status geändert.
struct Want {
  bool has_power = false, power = false;
  bool has_mode = false;
  Mode mode = Mode::AUTO;  // nur AUTO, GAS, DC12, AC230 (Aus ist has_power = false)
  bool has_night = false, night = false;
  bool has_fridge = false;
  uint8_t fridge = 0;
  bool has_freezer = false;
  uint8_t freezer = 0;
  bool has_door = false, door = false;
  bool any() const;
  // Felder von o überschreiben. "Aus" und eine Betriebsart schließen sich aus: der spätere Wunsch gewinnt.
  void merge(const Want &o);
  // false: der Wunsch enthält etwas, das das Modell nicht kann (Betriebsart wählen, Türheizung beim T2000).
  bool restrict_to(const Caps &c) const;
};

// Zielwerte: der gelesene Status, darüber die gewünschte Änderung.
struct Target {
  bool power_on = false;
  uint8_t code = 0;        // untere 3 Bit von Byte 0
  bool night = false;
  uint8_t fridge = 1;
  uint8_t freezer = 1;
  bool door = false;
  bool door_checked = false;  // Türheizung beim Rücklesen vergleichen (nur Modelle mit Türheizung)
};
Target make_target(const Status &cur, const Want &w, const Caps &c);

// Steuerframe 0x0B (8 Bytes): D0 Betriebsart | Nacht << 3, D1 Stufen (Gefrierfach High-Nibble, Kühlteil Low-Nibble, je Stufe - 1),
// D2 Türheizung, D3..D7 = 0xFF ("nicht ändern", Annahme der Community-Tabelle).
void build_control(const Target &t, uint8_t out[8]);

// Stimmt der gelesene Status mit dem Ziel überein?
bool target_reached(const Status &now, const Target &t);

// Texte für MQTT (feste englische Texte, Daten statt Meldungen).
const char *mode_text(Mode m);  // "off", "auto", "gas", "dc12", "ac230", "unknown"
bool parse_mode(const std::string &s, Mode *out);     // Groß-/Kleinschreibung egal; off/auto/gas/dc12/ac230 (unknown nicht)
bool parse_onoff(const std::string &s, bool *out);    // ON/OFF, Groß-/Kleinschreibung egal
bool parse_level(const std::string &s, uint8_t *out); // "1".."5"
// Text für diagnostics.error, solange das Gerät nicht antwortet (offline).
inline constexpr const char *kOfflineText = "No response from fridge";
std::string error_text(uint8_t code);  // "none", "Gas on when not expected", ..., "unknown"

// RS485 (Befehl CM, docs/RS485.md): Betriebsart 0 Aus, 1 Auto, 2 Gas, 3 12 V, 4 230 V (lesen zusätzlich 5 = unbekannt).
uint8_t mode_to_rs485(Mode m);
bool rs485_to_mode(uint8_t v, Mode *out);  // nur 0..4
// Statuswort (RS485-Funktion 0x14, 16 Bit): Bit 0 Ein · Bit 1 Nacht · Bit 2-4 Stufe Kühlteil (0 = nicht plausibel) · Bit 5-7 Stufe Gefrierfach ·
// Bit 8-10 Betriebsart (mode_to_rs485) · Bit 11 Fehler vorhanden · Bit 12 Türheizung · Bit 13 D+ · Bit 14-15 immer 0.
// Türheizung und D+ sind beim T2000 immer 0 (das Modell zeigt sie nicht).
uint16_t status_word(const Status &s, const Caps &c);

// Zustand als JSON (retained auf <base>/master/<id>/state): { "status": {...}, "diagnostics": {...} }.
// Felder, die das Modell nicht hat (Netzspannung, D+, Türheizung beim T2000), fehlen.
std::string state_json(Variant v, const Status &s, bool online);

}  // namespace thetford
}  // namespace lin_bus_adapter
