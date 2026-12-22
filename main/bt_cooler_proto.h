// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Protokoll der Truma-Kühlboxen C44 und C69 über BLE (reine Funktionen). Nach dem Code von havanti/esphome-truma (components/truma_cooler), neu geschrieben.
// An keinem Gerät geprüft. Rahmen: 16 Byte, AA C1 <Art> …, letztes Byte = (Summe Byte 0..14 + 1) & 0xFF. Art F0 = Abfrage, F1 = Befehl, F2 = Status.
#include <array>
#include <cstddef>
#include <cstdint>

namespace lin_bus_adapter {

constexpr size_t kCoolerFrameLen = 16;
constexpr uint16_t kCoolerWriteHandle = 0x0012;   // Schreiben ohne Antwort
constexpr uint16_t kCoolerNotifyHandle = 0x0015;  // Meldungen
constexpr uint16_t kCoolerCccdHandle = 0x0016;    // schaltet die Meldungen ein
constexpr int kCoolerMinC = -22, kCoolerMaxC = 10;

enum class CoolerModel : uint8_t { C44, C69 };
using CoolerFrame = std::array<uint8_t, kCoolerFrameLen>;

struct CoolerStatus {
  bool on = false;
  bool compressor = false;
  bool turbo = false;           // nur C44
  int8_t temp[2] = {0, 0};      // Innentemperatur °C (C44: nur [0])
  int8_t setpoint[2] = {0, 0};  // Sollwert °C
};

uint8_t cooler_checksum(const uint8_t *frame);  // über Byte 0..14
CoolerFrame cooler_poll_frame();
CoolerFrame cooler_power_frame(bool on);
CoolerFrame cooler_turbo_frame(bool on);
CoolerFrame cooler_setpoint_frame(size_t zone, int celsius);  // zone 0 oder 1
bool cooler_decode(CoolerModel model, const uint8_t *data, size_t len, CoolerStatus *out);

}  // namespace lin_bus_adapter
