// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Reine Dekoder der BLE-Gasfüllstandssensoren (ohne ESP-IDF, mit Host- und Mutationstests).
// Herkunft der Protokolle: docs/BT_GAS.md.
#include <cstdint>
#include <vector>

#include "bt_types.h"

namespace lin_bus_adapter {

// Werte stehen auch in MQTT (status) und in RS485 (Ca, Feld Status); Zahlen nie ändern.
enum class GasStatus : uint8_t {
  OK = 0,
  LOW_QUALITY,  // Mopeka: kein brauchbares Echo
  NOT_READY,    // Senso4s: Waage nullen bzw. Flasche aufsetzen
  SETUP_ERROR,
  BATTERY_EMPTY,
  MOTION,
  INCLINE,
  TEMPERATURE,
  DISTURBED,
};
const char *gas_status_name(GasStatus s);

constexpr int16_t kGasNoTemp = INT16_MIN;

struct GasReading {
  int16_t level_pm = -1;       // Füllstand in 0,1 %; -1 = das Paket liefert keinen (Mopeka rechnet ihn aus height_mm)
  int16_t height_mm = -1;      // Mopeka: Höhe des Flüssiggases; -1 = keine
  int16_t temp_c10 = kGasNoTemp;
  int16_t mass_dg = -1;        // Restinhalt in 0,1 kg, vom Sensor gemeldet (LevelControl); -1 = keiner
  int8_t batt_pct = -1;
  int8_t quality = -1;         // Mopeka: 0..3
  int8_t raw_level = -1;       // DIMES: Rohwert 0..100 des Sensors (level_pm rechnet das Device daraus)
  GasStatus status = GasStatus::OK;
};

// adv = Werbepaket, mac = Absender, propane_pct = Propananteil (nur Mopeka Standard).
// false = kein Paket dieses Sensortyps (kein Lebenszeichen).
bool gas_decode_mopeka_pro(const std::vector<uint8_t> &adv, const BtAddr &mac, long propane_pct, GasReading *out);
bool gas_decode_mopeka_std(const std::vector<uint8_t> &adv, const BtAddr &mac, long propane_pct, GasReading *out);
bool gas_decode_senso4s(const std::vector<uint8_t> &adv, const BtAddr &mac, long propane_pct, GasReading *out);

bool gas_decode_dimes(const std::vector<uint8_t> &adv, const BtAddr &mac, long propane_pct, GasReading *out);

// Tanktypen der ROTAREX-DIMES-App; die Anzeige hängt vom Typ und von der Region ab.
enum class DimesTank : uint8_t { CAMPING_CYLINDER = 0, CAMPING_SMART, CAMPING_TANK, CYLINDER, TANK };
const char *dimes_tank_name(DimesTank t);
// Füllstand in %, wie ihn die App zeigt
int dimes_level(int raw, bool europe, DimesTank tank);

// Füllstand in 0,1 % aus der Höhe zwischen leer und voll, auf 0..1000 begrenzt.
int16_t gas_level_from_height(int height_mm, int empty_mm, int full_mm);

}  // namespace lin_bus_adapter
