// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "tpms_proto.h"

#include <cstddef>

namespace lin_bus_adapter {

namespace {
constexpr int32_t kMaxKpa = 2500;                            // 25 bar, darüber ist es kein Reifen
constexpr int32_t kMinTempC100 = -4000, kMaxTempC100 = 12500;
constexpr double kAtmPsi = 14.696, kKpaPerPsi = 6.894757;

uint16_t le16(const uint8_t *p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
int32_t le32(const uint8_t *p) { return static_cast<int32_t>(static_cast<uint32_t>(le16(p)) | (static_cast<uint32_t>(le16(p + 2)) << 16)); }
bool temp_ok(int32_t c100) { return c100 >= kMinTempC100 && c100 <= kMaxTempC100; }

// p = Service-Daten ab der UUID
bool decode_tirecheck(const uint8_t *p, size_t n, TpmsRecord *r) {
  if (n != 13)
    return false;
  const uint16_t uuid = le16(p);
  if (uuid != 0xFAF0 && uuid != 0xEEFD)
    return false;
  const uint8_t *d = p + 2;
  const int16_t kpa = static_cast<int16_t>(le16(d + 6));
  if (kpa < 0 || kpa > kMaxKpa)  // negativ = ungültig
    return false;
  r->format = TpmsFormat::TIRECHECK;
  r->press_kpa = static_cast<uint16_t>(kpa);
  const uint16_t mv = le16(d + 8);
  r->has_batt = mv != 0;
  r->batt_mv = mv;
  const int32_t c100 = (static_cast<int32_t>(d[10]) - 50) * 100;
  r->has_temp = d[10] != 0xFF && temp_ok(c100);
  r->temp_c100 = r->has_temp ? c100 : 0;
  return true;
}

// p = Herstellerdaten ab der Firmenkennung
bool decode_tirecheck_mfg(const uint8_t *p, size_t n, TpmsRecord *r) {
  if (n != 18 || le16(p) != 0x0100)
    return false;
  const uint8_t *d = p + 2;
  const int32_t pa = le32(d + 6);
  if (pa < 0 || pa > kMaxKpa * 1000)
    return false;
  const int32_t c100 = le32(d + 10);
  r->format = TpmsFormat::TIRECHECK_MFG;
  r->press_kpa = static_cast<uint16_t>((pa + 500) / 1000);
  r->has_temp = temp_ok(c100);
  r->temp_c100 = r->has_temp ? c100 : 0;
  // Ladestand-Byte -> ungefähre Zellenspannung: x = (b - 28) * 121 / 72 (unter 28: 0), V = (x + 1584) / 2 / 1023 * 3,6
  const int b = d[14];
  const int x = b < 28 ? 0 : (b - 28) * 121 / 72;
  r->has_batt = true;
  r->batt_mv = static_cast<uint16_t>((x + 1584) * 1800 / 1023);
  return true;
}

bool decode_generic(const uint8_t *p, size_t n, TpmsRecord *r) {
  if (n < 5 || n > 10)  // Firmenkennung (2) + Temperatur + Druck (2), höchstens ein paar Prüfbytes dahinter
    return false;
  const uint8_t batt_dv = p[1];
  if (batt_dv < 15 || batt_dv > 40)  // 1,5..4,0 V
    return false;
  const int32_t c100 = static_cast<int8_t>(p[2]) * 100;  // Vorzeichen: Annahme, an keinem Sensor geprüft
  if (!temp_ok(c100))
    return false;
  const double psi = ((p[3] << 8) | p[4]) / 10.0 - kAtmPsi;
  const double kpa = psi > 0 ? psi * kKpaPerPsi : 0.0;  // in der Höhe liegt der Luftdruck unter 1 atm: nie negativ
  if (kpa > kMaxKpa)
    return false;
  r->format = TpmsFormat::GENERIC;
  r->press_kpa = static_cast<uint16_t>(kpa + 0.5);
  r->has_temp = true;
  r->temp_c100 = c100;
  r->has_batt = true;
  r->batt_mv = static_cast<uint16_t>(batt_dv * 100);
  return true;
}
}  // namespace

const char *tpms_format_name(TpmsFormat f) {
  switch (f) {
    case TpmsFormat::TIRECHECK: return "tirecheck";
    case TpmsFormat::TIRECHECK_MFG: return "tirecheck_mfg";
    default: return "generic";
  }
}

bool tpms_decode_adv(const std::vector<uint8_t> &data, TpmsRecord *out) {
  // Erst die Formate mit Signatur, über alle AD-Strukturen; erst dann GENERIC.
  for (int pass = 0; pass < 2; pass++) {
    size_t i = 0;
    while (i < data.size()) {
      const size_t len = data[i];  // Typbyte + Nutzdaten
      if (len == 0 || i + 1 + len > data.size())
        break;
      const uint8_t type = data[i + 1];
      const uint8_t *p = data.data() + i + 2;
      const size_t n = len - 1;
      TpmsRecord r;
      bool ok = false;
      if (pass == 0)
        ok = (type == 0x16 && decode_tirecheck(p, n, &r)) || (type == 0xFF && decode_tirecheck_mfg(p, n, &r));
      else
        ok = type == 0xFF && decode_generic(p, n, &r);
      if (ok) {
        *out = r;
        return true;
      }
      i += 1 + len;
    }
  }
  return false;
}

}  // namespace lin_bus_adapter
