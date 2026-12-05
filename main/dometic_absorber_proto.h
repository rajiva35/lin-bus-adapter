// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Dometic-Absorberkühlschrank (RM 10 / RML 10, CI-Bus): Protokoll als reine Funktionen (nur Bytes rein, Bytes raus, kein Bus, kein MQTT).
// Byte-Layout und die Quellen samt offenen Annahmen: docs/CIBUS_DOMETIC.md (Teil Absorber). Das Layout ist ein anderes als beim Kompressor-Kühlschrank
// RC 10 (dometic_proto.h), die Frame-IDs sind dieselben. Version 1 kann nur lesen (Steuerframe 0x0B ist nicht geklärt). Host-testbar.
#include <cstdint>
#include <string>

namespace lin_bus_adapter {
namespace dometic_absorber {

constexpr uint8_t kIdControl = 0x0B;  // Steuerung, vom Master (Version 1 sendet sie nicht, die ID gehört trotzdem zum Gerät)
constexpr uint8_t kIdStatus = 0x0C;   // Status, vom Kühlschrank
constexpr uint8_t kFrameLen = 8;

// Gewählte Energiequelle (Status D0 Bit 0-2). Die Zahlenwerte sind die RS485-Codierung (nicht die des Geräts).
enum class Mode : uint8_t { OFF = 0, AUTO = 1, GAS = 2, DC12 = 3, AC230 = 4, UNKNOWN = 5 };
// Gerade genutzte Energiequelle (Status D0 Bit 3-4, Annahme). Die Zahlenwerte sind zugleich die Gerätecodierung.
enum class Source : uint8_t { NONE = 0, GAS = 1, DC12 = 2, AC230 = 3 };

struct Status {
  bool valid = false;           // aus einem gelesenen Frame dekodiert
  uint8_t code = 0;             // D0 Bit 0-2 (roh)
  Mode mode = Mode::OFF;
  bool power_on = false;        // AUTO, GAS, DC12 oder AC230
  Source source = Source::NONE; // D0 Bit 3-4
  uint8_t level = 0;            // D1: Stufe 1..5, 0 = nicht plausibel
  bool door_open = false;       // D4 Bit 4
  uint8_t error_code = 0;       // D3
  uint8_t raw[8] = {};          // der Frame, wie gelesen
};

bool operator==(const Status &a, const Status &b);
inline bool operator!=(const Status &a, const Status &b) { return !(a == b); }

// Stufe 1..5?
constexpr bool level_valid(uint8_t s) { return s >= 1 && s <= 5; }

// Zerlegt die 8 Statusbytes (Frame 0x0C). D2, D4 (außer Bit 4), D5, D6 und D7 werden nicht gedeutet (nur im Rohframe).
Status decode_status(const uint8_t d[8]);

// Texte für MQTT (feste englische Texte, Daten statt Meldungen).
const char *mode_text(Mode m);      // "off", "auto", "gas", "dc12", "ac230", "unknown"
const char *source_text(Source s);  // "none", "gas", "dc12", "ac230"
// Text für diagnostics.error, solange das Gerät nicht antwortet (offline). Fester englischer Text wie bei den übrigen Kühlschränken.
inline constexpr const char *kOfflineText = "No response from fridge";
std::string error_text(uint8_t code);  // "none", "12 V cables disconnected", "No gas", sonst "unknown"

// RS485 (Befehl CM, docs/RS485.md): Betriebsart 0 aus, 1 Auto, 2 Gas, 3 12 V, 4 230 V, 5 unbekannt (nur lesen).
uint8_t mode_to_rs485(Mode m);
// Statuswort (RS485-Funktion 0x14, 16 Bit): Bit 0 Ein · Bit 1-3 Betriebsart (mode_to_rs485) · Bit 4-6 Stufe (0 = nicht plausibel) ·
// Bit 7-8 genutzte Energiequelle (0 keine, 1 Gas, 2 12 V, 3 230 V) · Bit 9 Tür offen · Bit 10 Fehler vorhanden · Bit 11-15 immer 0.
uint16_t status_word(const Status &s);

// Zustand als JSON (retained auf <base>/master/dom_rm10/state): { "status": {...}, "diagnostics": {...} }.
std::string state_json(const Status &s, bool online);

}  // namespace dometic_absorber
}  // namespace lin_bus_adapter
