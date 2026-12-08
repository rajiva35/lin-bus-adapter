// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "alde_bus.h"

namespace lin_bus_adapter {
namespace alde_bus {
namespace {

// 3020 HE: Temperaturen als 16 Bit little-endian in Dezi-Kelvin, °C = (Wert - 2730) / 10. 0xFFFF und 0x7FFF bedeuten "nicht verfügbar" und liegen außerhalb
// jeder Plausibilitätsgrenze unten. Strom und Spannung: 16 Bit little-endian mit gesetztem Bit 15 als Typkennung, Wert = (Wert & 0x7FFF) / 100.
// Plausibilitätsgrenzen je Feld wie im Quelltext der Quelle (alde-3020he-lin); ein Wert außerhalb wird verworfen, nicht begrenzt.
constexpr int32_t kKelvinOffsetX10 = 2730;

// 3030 Plus: Temperaturen als 16 Bit little-endian in 0,1 °C. Bereiche aus dem Produktivskript des Referenzprojekts.
constexpr int32_t kGlycol3030MaxX10 = 1200;     // 0,0 .. 120,0 °C
constexpr int32_t kHotWater3030MaxX10 = 900;    // 0,0 .. 90,0 °C

constexpr int32_t kPowerMaxW = 5000;

uint16_t le16(const uint8_t *p) { return (uint16_t) (p[0] | (p[1] << 8)); }
int32_t dk_x10(const uint8_t *p) { return (int32_t) le16(p) - kKelvinOffsetX10; }  // Zehntel °C

bool push(Reading out[kMaxReadings], size_t *n, Field f, int32_t value, Trust t) {
  if (*n >= kMaxReadings)
    return false;
  out[*n].field = f;
  out[*n].value = value;
  out[*n].trust = t;
  (*n)++;
  return true;
}

// Temperatur mit offenen Grenzen (lo_x10 < Wert < hi_x10); mit lo_inclusive gilt auch der Wert lo_x10 (Warmwasser-Ziel: 0 °C = aus).
void temp(Reading out[kMaxReadings], size_t *n, Field fld, const uint8_t *p, int32_t lo_x10, int32_t hi_x10, bool lo_inclusive, Trust t) {
  const int32_t v = dk_x10(p);
  if ((v > lo_x10 || (lo_inclusive && v == lo_x10)) && v < hi_x10)
    push(out, n, fld, v, t);
}

// Strom/Spannung: Typkennung (Bit 15) muss gesetzt sein, Wert in Hundertstel; lo_x100 <= Wert < hi_x100 (lo_inclusive false: Wert > lo_x100).
void b15(Reading out[kMaxReadings], size_t *n, Field fld, const uint8_t *p, int32_t lo_x100, bool lo_inclusive, int32_t hi_x100, Trust t) {
  const uint16_t raw = le16(p);
  if ((raw & 0x8000) == 0)
    return;
  const int32_t v = raw & 0x7FFF;
  if ((v > lo_x100 || (lo_inclusive && v == lo_x100)) && v < hi_x100)
    push(out, n, fld, v, t);
}

size_t decode_3030p(const lin::ObservedFrame &f, Reading out[kMaxReadings]) {
  size_t n = 0;
  if (f.id != kId3030Temps)
    return 0;
  const uint16_t glycol = le16(&f.data[0]);
  const uint16_t hot = le16(&f.data[2]);
  if (glycol <= kGlycol3030MaxX10)
    push(out, &n, Field::GLYCOL_TEMP, glycol, Trust::VERIFIED);
  if (hot <= kHotWater3030MaxX10)
    push(out, &n, Field::HOT_WATER_TEMP, hot, Trust::VERIFIED);
  return n;
}

size_t decode_3020(const lin::ObservedFrame &f, Reading out[kMaxReadings]) {
  size_t n = 0;
  const uint8_t *d = f.data;
  switch (f.id) {
    case kId3020HeatCommand:  // Sollwert nur ohne aktive Klimaanlage; Verhalten in drei Zuständen gemessen
      temp(out, &n, Field::HEAT_COMMAND, &d[0], 40, 400, false, Trust::MEASURED);
      break;
    case kId3020HotWaterTarget:
      temp(out, &n, Field::HOT_WATER_TARGET, &d[0], 0, 1000, true, Trust::VERIFIED);
      break;
    case kId3020Gas:  // nur die beiden belegten Werte; 0x00 und 0x01 kommen vor, ihre Bedeutung ist unbekannt (kein "else aus")
      if (d[0] == 0x04 || d[0] == 0x02)
        push(out, &n, Field::GAS_ON, d[0] == 0x04 ? 1 : 0, Trust::VERIFIED);
      break;
    case kId3020ElectricAllowed: {
      const uint16_t w = le16(&d[0]);
      if (w <= kPowerMaxW)
        push(out, &n, Field::ELECTRIC_ALLOWED, w, Trust::VERIFIED);
      break;
    }
    case kId3020RoomTemp:
      temp(out, &n, Field::ROOM_TEMP, &d[0], -200, 600, false, Trust::VERIFIED);
      if (d[5] == 0x04 || d[5] == 0x00)  // Boost-Flag, nur aus Busdaten
        push(out, &n, Field::HOT_WATER_BOOST, d[5] == 0x04 ? 1 : 0, Trust::MEASURED);
      break;
    case kId3020PcbTemp:
      temp(out, &n, Field::PCB_TEMP, &d[0], -300, 1500, false, Trust::VERIFIED);
      break;
    case kId3020ElectricApplied: {
      const uint16_t w = le16(&d[0]);
      if (w <= kPowerMaxW)
        push(out, &n, Field::ELECTRIC_APPLIED, w, Trust::VERIFIED);
      break;
    }
    case kId3020WaterBattery:
      temp(out, &n, Field::WATER_TEMP, &d[4], -300, 1300, false, Trust::VERIFIED);
      b15(out, &n, Field::BATTERY_VOLTAGE, &d[6], 0, false, 4000, Trust::VERIFIED);
      break;
    case kId3020GlycolCurrentFan:
      temp(out, &n, Field::GLYCOL_TEMP, &d[0], -300, 1300, false, Trust::VERIFIED);
      b15(out, &n, Field::MAINS_CURRENT, &d[2], 0, true, 10000, Trust::VERIFIED);
      push(out, &n, Field::BURNER_FAN, (int32_t) d[6] * 32, Trust::VERIFIED);  // 0 = Brenner aus, ein gültiger Wert
      break;
    default:
      break;  // 0x08 (Spiegel von 0x17), 0x17 (Klimaanlage), 0x3C/0x3D (Diagnose): hier nicht dekodiert
  }
  return n;
}

}  // namespace

size_t decode(alde::Variant v, const lin::ObservedFrame &f, Reading out[kMaxReadings]) {
  if (f.status != lin::FrameStatus::VALID || f.len != 8)
    return 0;
  return v == alde::Variant::A3030P ? decode_3030p(f, out) : decode_3020(f, out);
}

bool field_supported(alde::Variant v, Field f) {
  if (v == alde::Variant::A3030P)
    return f == Field::GLYCOL_TEMP || f == Field::HOT_WATER_TEMP;
  return f != Field::HOT_WATER_TEMP;
}

Unit unit_of(Field f) {
  switch (f) {
    case Field::HOT_WATER_BOOST:
    case Field::GAS_ON:
      return Unit::FLAG;
    case Field::ELECTRIC_ALLOWED:
    case Field::ELECTRIC_APPLIED:
      return Unit::WATT;
    case Field::MAINS_CURRENT:
      return Unit::AMPERE_X100;
    case Field::BATTERY_VOLTAGE:
      return Unit::VOLT_X100;
    case Field::BURNER_FAN:
      return Unit::RPM;
    default:
      return Unit::CELSIUS_X10;
  }
}

const char *field_key(Field f) {
  switch (f) {
    case Field::GLYCOL_TEMP: return "glycol_temp";
    case Field::HOT_WATER_TEMP: return "hot_water_temp";
    case Field::HEAT_COMMAND: return "heat_command";
    case Field::HOT_WATER_TARGET: return "hot_water_target";
    case Field::ROOM_TEMP: return "room_temp";
    case Field::HOT_WATER_BOOST: return "hot_water_boost";
    case Field::GAS_ON: return "gas_on";
    case Field::ELECTRIC_ALLOWED: return "electric_allowed";
    case Field::ELECTRIC_APPLIED: return "electric_applied";
    case Field::PCB_TEMP: return "pcb_temp";
    case Field::WATER_TEMP: return "water_temp";
    case Field::BATTERY_VOLTAGE: return "battery_voltage";
    case Field::MAINS_CURRENT: return "mains_current";
    case Field::BURNER_FAN: return "burner_fan";
  }
  return "";
}

}  // namespace alde_bus
}  // namespace lin_bus_adapter
