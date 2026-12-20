// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "ruuvi_proto.h"

#include "bt_types.h"

namespace lin_bus_adapter {

namespace {
uint16_t u16(const uint8_t *p) { return static_cast<uint16_t>((p[0] << 8) | p[1]); }
int16_t s16(const uint8_t *p) { return static_cast<int16_t>(u16(p)); }

bool decode3(const uint8_t *p, size_t n, RuuviRecord *r) {  // RAWv1: 14 Byte
  if (n < 14)
    return false;
  r->format = 3;
  r->hum_u = static_cast<uint32_t>(p[1]) * 5000u;  // 0,5 % je Schritt
  r->has_hum = true;
  const int whole = p[2] & 0x7F, frac = p[3];       // Temperatur: Vorzeichen + ganze Grad, dann Hundertstel
  if (frac <= 99) {
    r->temp_mc = ((p[2] & 0x80) ? -1 : 1) * (whole * 1000 + frac * 10);
    r->has_temp = true;
  }
  r->press_pa = static_cast<uint32_t>(u16(p + 4)) + 50000u;
  r->has_press = true;
  for (int i = 0; i < 3; i++)
    r->acc_mg[i] = s16(p + 6 + 2 * i);
  r->has_acc = true;
  r->batt_mv = u16(p + 12);
  r->has_batt = true;
  return true;
}

bool decode5(const uint8_t *p, size_t n, RuuviRecord *r) {  // RAWv2: 24 Byte, davon die letzten 6 die MAC
  if (n < 18)
    return false;
  r->format = 5;
  const int16_t t = s16(p + 1);
  if (t != INT16_MIN) {
    r->temp_mc = static_cast<int32_t>(t) * 5;  // 0,005 °C je Schritt
    r->has_temp = true;
  }
  const uint16_t h = u16(p + 3);
  if (h != 0xFFFF) {
    r->hum_u = static_cast<uint32_t>(h) * 25u;  // 0,0025 % je Schritt
    r->has_hum = true;
  }
  const uint16_t pr = u16(p + 5);
  if (pr != 0xFFFF) {
    r->press_pa = static_cast<uint32_t>(pr) + 50000u;
    r->has_press = true;
  }
  const int16_t a[3] = {s16(p + 7), s16(p + 9), s16(p + 11)};
  if (a[0] != INT16_MIN && a[1] != INT16_MIN && a[2] != INT16_MIN) {
    for (int i = 0; i < 3; i++)
      r->acc_mg[i] = a[i];
    r->has_acc = true;
  }
  const uint16_t power = u16(p + 13);  // 11 Bit Akku über 1,6 V in mV, 5 Bit Sendeleistung über -40 dBm in 2-dBm-Schritten
  const uint16_t batt = power >> 5, tx = power & 0x1F;
  if (batt != 0x7FF) {
    r->batt_mv = static_cast<uint16_t>(1600 + batt);
    r->has_batt = true;
  }
  if (tx != 0x1F) {
    r->tx_dbm = static_cast<int8_t>(-40 + 2 * tx);
    r->has_tx = true;
  }
  if (p[15] != 0xFF) {
    r->move = p[15];
    r->has_move = true;
  }
  const uint16_t seq = u16(p + 16);
  if (seq != 0xFFFF) {
    r->seq = seq;
    r->has_seq = true;
  }
  return true;
}
}  // namespace

bool ruuvi_decode_payload(const uint8_t *p, size_t n, RuuviRecord *out) {
  if (p == nullptr || n < 1)
    return false;
  RuuviRecord r;
  bool ok = false;
  switch (p[0]) {
    case 3: ok = decode3(p, n, &r); break;
    case 5: ok = decode5(p, n, &r); break;
    default: break;
  }
  if (ok && out != nullptr)
    *out = r;
  return ok;
}

bool ruuvi_decode_adv(const std::vector<uint8_t> &ad, RuuviRecord *out) {
  size_t n = 0;
  const uint8_t *p = bt_ad_find(ad, 0xFF, &n);  // Herstellerdaten: Firmenkennung (little endian), dann die Nutzdaten
  if (p == nullptr || n < 3)
    return false;
  if ((p[0] | (p[1] << 8)) != kRuuviCompanyId)
    return false;
  return ruuvi_decode_payload(p + 2, n - 2, out);
}

int16_t ruuvi_temp_c001(const RuuviRecord &r) {
  const int32_t m = r.temp_mc;
  return static_cast<int16_t>(m >= 0 ? (m + 5) / 10 : -((-m + 5) / 10));
}
uint16_t ruuvi_hum_c001(const RuuviRecord &r) { return static_cast<uint16_t>((r.hum_u + 50) / 100); }
uint16_t ruuvi_press_dhpa(const RuuviRecord &r) { return static_cast<uint16_t>((r.press_pa + 5) / 10); }

}  // namespace lin_bus_adapter
