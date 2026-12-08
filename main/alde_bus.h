// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Alde-Heizung, interner 9600-Baud-Bus (LIN, enhanced): Dekoder als reine Funktionen auf bereits geprüften Frames (kein Bus, kein MQTT, kein Zustand).
// Der Dekoder weiß nicht, woher der Frame kommt (UART, GPIO-Flanken, Shim-Abgriff) und bekommt nur gültige Frames (LinObserver::set_frame_sink).
// Das Modell muss vorgegeben werden und lässt sich nicht aus dem Bus erkennen: dieselbe Frame-ID hat je Modell einen anderen Inhalt.
// Quellen (Sekundärquellen, nicht von Alde): 3030 Plus = daviddootson/alde_3030_plus (PROTOCOL.md, roter Bus, am Bedienteil geprüft);
// 3020 HE = alde-3020he-lin (Mellowgroup, PROTOCOL.md, ESPHome-Quelltext, Mitschnitte; ein Gerät, Werte am Servicemenü und am Bedienteil geprüft).
// Siehe docs/CIBUS_ALDE.md, Abschnitt 7.
#include <cstddef>
#include <cstdint>

#include "alde_proto.h"
#include "lin_frame_parser.h"

namespace lin_bus_adapter {
namespace alde_bus {

// Frame-IDs (ID = PID & 0x3F)
constexpr uint8_t kId3030Temps = 0x15;  // 3030 Plus: Glykol- und Warmwassertemperatur
constexpr uint8_t kId3020HeatCommand = 0x03;      // PID 0x03
constexpr uint8_t kId3020HotWaterTarget = 0x04;   // PID 0xC4
constexpr uint8_t kId3020Gas = 0x05;              // PID 0x85
constexpr uint8_t kId3020ElectricAllowed = 0x06;  // PID 0x06
constexpr uint8_t kId3020RoomTemp = 0x07;         // PID 0x47
constexpr uint8_t kId3020PcbTemp = 0x13;          // PID 0xD3
constexpr uint8_t kId3020ElectricApplied = 0x15;  // PID 0x55
constexpr uint8_t kId3020WaterBattery = 0x16;     // PID 0xD6
constexpr uint8_t kId3020GlycolCurrentFan = 0x1B; // PID 0x5B

enum class Field : uint8_t {
  GLYCOL_TEMP,       // 3030 Plus (0x15) und 3020 HE (0x1B): Glykolkreis
  HOT_WATER_TEMP,    // 3030 Plus: Warmwasserspeicher
  HEAT_COMMAND,      // 3020 HE: Wärmebefehl des Bedienteils; Sollwert nur, solange keine Klimaanlage aktiv ist (sonst Zielwert oder Raum - 3,0 °C)
  HOT_WATER_TARGET,  // 3020 HE: Warmwasser-Zieltemperatur (0 °C = aus, 50 °C, 65 °C)
  ROOM_TEMP,         // 3020 HE: Raumtemperatur
  HOT_WATER_BOOST,   // 3020 HE: Warmwasser-Boost (Flag)
  GAS_ON,            // 3020 HE: Gas ein (Flag)
  ELECTRIC_ALLOWED,  // 3020 HE: erlaubte Elektro-Leistung (Zustand, fällt bei Lastabwurf von selbst)
  ELECTRIC_APPLIED,  // 3020 HE: angewendete Elektro-Leistung
  PCB_TEMP,          // 3020 HE: Platinentemperatur
  WATER_TEMP,        // 3020 HE: Wassertemperatur
  BATTERY_VOLTAGE,   // 3020 HE: Batteriespannung
  MAINS_CURRENT,     // 3020 HE: Netzstrom des ganzen Wohnwagens
  BURNER_FAN,        // 3020 HE: Brennerlüfter
};
constexpr size_t kFieldCount = 14;

enum class Unit : uint8_t { CELSIUS_X10, WATT, FLAG, AMPERE_X100, VOLT_X100, RPM };

// VERIFIED: gegen das Servicemenü oder eine dokumentierte Bedienung am Bedienteil geprüft. MEASURED: nur aus Busdaten ermittelt, ohne Gegenprobe außerhalb des Busses.
enum class Trust : uint8_t { VERIFIED, MEASURED };

// Ein dekodierter Wert. value: CELSIUS_X10 = Zehntel Grad Celsius (ganzzahlig, kann negativ sein), WATT, FLAG = 0/1,
// AMPERE_X100 = Hundertstel Ampere, VOLT_X100 = Hundertstel Volt, RPM = Umdrehungen pro Minute.
struct Reading {
  Field field = Field::GLYCOL_TEMP;
  int32_t value = 0;
  Trust trust = Trust::MEASURED;
};
constexpr size_t kMaxReadings = 3;

// Dekodiert einen Frame. Rückgabe = Anzahl der Werte in out (0..kMaxReadings). 0 heißt: Frame gehört nicht zum Modell, ist kein VALID-Frame,
// hat eine andere Länge als 8 Datenbytes oder der Wert ist ungültig oder unplausibel (dann bleibt er nur Rohzeile im Observer-Log).
// Mehrere Werte eines Frames werden einzeln geprüft: ein unplausibler Wert verwirft nur sich selbst. Ein unbekannter Zustand wird nie zu "aus" (Gas, Boost).
size_t decode(alde::Variant v, const lin::ObservedFrame &f, Reading out[kMaxReadings]);

// Liefert das Modell dieses Feld überhaupt? 3030 Plus: Glykol und Warmwasserspeicher; 3020 HE: alle außer dem Warmwasserspeicher. Grundlage für RS485 (CS):
// ein Feld, das das Modell nicht liefert, gibt es dort nicht (Funktion unbekannt), ein Feld ohne bisherigen Wert ist nur noch nicht da.
bool field_supported(alde::Variant v, Field f);

// RS485 (Befehl CS): Funktion = kRs485FnFirst + Feldnummer (Reihenfolge von Field, Teil des Protokolls, nie ändern); kRs485FnValidMask liefert eine Maske
// (Bit n = Feld n hat einen Wert).
constexpr uint8_t kRs485FnFirst = 0x10;
constexpr uint8_t kRs485FnValidMask = 0x1F;
static_assert(kRs485FnFirst + kFieldCount <= kRs485FnValidMask, "Feldfunktionen und Gueltigkeitsmaske ueberschneiden sich");
static_assert(kFieldCount <= 16, "die Gueltigkeitsmaske hat 16 Bit");

Unit unit_of(Field f);
const char *field_key(Field f);  // stabiler Schlüssel (snake_case), Grundlage für Entitäten und Tests

}  // namespace alde_bus
}  // namespace lin_bus_adapter
