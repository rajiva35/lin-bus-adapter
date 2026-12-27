// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)
#include "lc_proto.h"

namespace lin_bus_adapter {

void lc_rc4(const uint8_t *key, size_t key_len, uint8_t *data, size_t n) {
  uint8_t s[256];
  for (int i = 0; i < 256; i++)
    s[i] = static_cast<uint8_t>(i);
  uint8_t j = 0;
  for (int i = 0; i < 256; i++) {
    j = static_cast<uint8_t>(j + s[i] + key[i % key_len]);
    const uint8_t t = s[i];
    s[i] = s[j];
    s[j] = t;
  }
  uint8_t a = 0, b = 0;
  for (size_t k = 0; k < n; k++) {
    a = static_cast<uint8_t>(a + 1);
    b = static_cast<uint8_t>(b + s[a]);
    const uint8_t t = s[a];
    s[a] = s[b];
    s[b] = t;
    data[k] ^= s[static_cast<uint8_t>(s[a] + s[b])];
  }
}

bool lc_key(const uint8_t *password, size_t n, uint8_t key[5]) {
  if (n != 5)
    return false;
  static const char kMask[5] = {'T', 'R', 'U', 'M', 'A'};
  for (int i = 0; i < 5; i++)
    key[i] = static_cast<uint8_t>(password[i] ^ static_cast<uint8_t>(kMask[i]));
  return true;
}

bool lc_decode(const uint8_t key[5], const uint8_t *data, size_t n, GasReading *out) {
  if (n < 5 || n > 32)
    return false;
  uint8_t d[32];
  for (size_t i = 0; i < n; i++)
    d[i] = data[i];
  lc_rc4(key, 5, d, n);
  if (d[0] > 100 || d[3] > 100)
    return false;
  GasReading r;
  r.level_pm = static_cast<int16_t>(d[0] * 10);
  const long dg = d[1] | (d[2] << 8);
  r.mass_dg = dg > 1000 ? -1 : static_cast<int16_t>(dg);  // über 100 kg: keine Gasflasche
  r.batt_pct = static_cast<int8_t>(d[3]);
  r.temp_c10 = static_cast<int16_t>(static_cast<int8_t>(d[4]) * 10);
  r.quality = n > 6 ? static_cast<int8_t>((d[6] >> 6) & 3) : -1;
  *out = r;
  return true;
}

bool lc_advert(const std::vector<uint8_t> &adv) {
  size_t len = 0;
  for (uint8_t type : {0x02, 0x03}) {
    const uint8_t *p = bt_ad_find(adv, type, &len);
    for (size_t i = 0; p != nullptr && i + 2 <= len; i += 2)
      if (p[i] == 0x00 && p[i + 1] == 0x0A)
        return true;
  }
  const uint8_t *m = bt_ad_find(adv, 0xFF, &len);
  return m != nullptr && len >= 2 && m[0] == 0x00 && m[1] == 0x50;
}

}  // namespace lin_bus_adapter
