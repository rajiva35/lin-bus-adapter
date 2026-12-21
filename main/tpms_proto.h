// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Werbepakete von BLE-Reifendrucksensoren dekodieren (reine Logik, host-testbar).
// Drei Formate:
//   TIRECHECK      Service-Daten (AD 0x16), UUID 0xFAF0 oder 0xEEFD, danach 11 Byte: Kennung(6), Druck int16 LE kPa (Überdruck), mV uint16 LE, Grad C + 50
//   TIRECHECK_MFG  Herstellerdaten (AD 0xFF), Firmenkennung 0x0100, danach 16 Byte: Kennung(6), Druck int32 LE Pa, Temperatur int32 LE 0,01 °C, Batterie, Alarm
//   GENERIC        Herstellerdaten ohne feste Kennung: oberes Byte der Firmenkennung = Batterie in 0,1 V, dann Temperatur int8 °C, Druck uint16 BE (psi * 10, absolut)
// GENERIC hat keine Signatur. Deshalb gelten Grenzen (siehe tpms_proto.cpp), und dekodiert wird nur, was von einer konfigurierten MAC kommt.
#include <cstdint>
#include <vector>

namespace lin_bus_adapter {

enum class TpmsFormat : uint8_t { TIRECHECK = 1, TIRECHECK_MFG = 2, GENERIC = 3 };
const char *tpms_format_name(TpmsFormat f);  // "tirecheck", "tirecheck_mfg", "generic"

struct TpmsRecord {
  TpmsFormat format = TpmsFormat::GENERIC;
  uint16_t press_kpa = 0;  // Überdruck in kPa (= 0,01 bar)
  bool has_temp = false;
  int32_t temp_c100 = 0;  // 0,01 °C
  bool has_batt = false;
  uint16_t batt_mv = 0;  // TIRECHECK_MFG: aus dem Ladestand-Byte angenähert
};

// data = rohe AD-Strukturen eines Werbepakets. false: kein bekanntes, plausibles Format (out bleibt unverändert).
bool tpms_decode_adv(const std::vector<uint8_t> &data, TpmsRecord *out);

}  // namespace lin_bus_adapter
