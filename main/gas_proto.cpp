// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "gas_proto.h"

#include <cmath>
#include <cstddef>
#include <cstring>

namespace lin_bus_adapter {

namespace {

// Nutzdaten hinter der Herstellerkennung; nullptr, wenn das Paket keine oder eine andere Kennung trägt.
const uint8_t *mfg(const std::vector<uint8_t> &adv, uint16_t company, size_t *n) {
  size_t len = 0;
  const uint8_t *p = bt_ad_find(adv, 0xFF, &len);
  if (p == nullptr || len < 2 || static_cast<uint16_t>(p[0] | (p[1] << 8)) != company)
    return nullptr;
  *n = len - 2;
  return p + 2;
}

// CR2032: 2,2 V = leer, 2,85 V = voll
int8_t cell_percent(float volt) {
  const float p = (volt - 2.2f) / 0.65f * 100.0f;
  return static_cast<int8_t>(p < 0 ? 0 : p > 100 ? 100 : lroundf(p));
}

bool pro_model(uint8_t m) {
  // 03 Pro Check, 04 Pro-200, 05 Pro Check H2O, 06 BottleCheck, 08/09 Pro Plus, 0A/0B TD40/TD200, 0C Universal, 12 Pro-200B
  return (m >= 0x03 && m <= 0x06) || (m >= 0x08 && m <= 0x0C) || m == 0x12;
}

}  // namespace

const char *gas_status_name(GasStatus s) {
  switch (s) {
    case GasStatus::OK: return "ok";
    case GasStatus::LOW_QUALITY: return "low quality";
    case GasStatus::NOT_READY: return "not ready";
    case GasStatus::SETUP_ERROR: return "setup error";
    case GasStatus::BATTERY_EMPTY: return "battery empty";
    case GasStatus::MOTION: return "motion";
    case GasStatus::INCLINE: return "incline";
    case GasStatus::TEMPERATURE: return "temperature";
    case GasStatus::DISTURBED: return "disturbed";
  }
  return "?";
}

// Kennung 0x0059, 10 Byte: Modell, Batterie (/32 V), Temperatur + 40, Rohfüllstand (14 Bit) und Qualität (2 Bit), MAC-Ende, Lage
bool gas_decode_mopeka_pro(const std::vector<uint8_t> &adv, const BtAddr &, long, GasReading *out) {
  size_t n = 0;
  const uint8_t *d = mfg(adv, 0x0059, &n);
  if (d == nullptr || n != 10 || !pro_model(d[0]))
    return false;
  GasReading r;
  r.batt_pct = cell_percent((d[1] & 0x7F) / 32.0f);
  const int t = d[2] & 0x7F;  // Temperatur + 40; die Koeffizienten rechnen mit diesem Rohwert
  r.temp_c10 = static_cast<int16_t>((t - 40) * 10);
  const unsigned raw = (static_cast<unsigned>(d[4]) << 8 | d[3]) & 0x3FFF;
  r.quality = static_cast<int8_t>(d[4] >> 6);
  if (r.quality >= 2)
    r.height_mm = static_cast<int16_t>(lroundf(raw * (0.573045f - 0.002822f * t - 0.00000535f * t * t)));  // Propan / LPG
  else
    r.status = GasStatus::LOW_QUALITY;
  *out = r;
  return true;
}

// Kennung 0x000D, 23 Byte: [1] Hardware, [2] Batterie, [3] Temperatur, [4..18] drei Blöcke mit je vier (Zeit, Stärke) zu 5 Bit
bool gas_decode_mopeka_std(const std::vector<uint8_t> &adv, const BtAddr &, long propane_pct, GasReading *out) {
  size_t n = 0;
  const uint8_t *d = mfg(adv, 0x000D, &n);
  if (d == nullptr || n != 23)
    return false;
  const uint8_t hw = d[1] & 0xCF;
  if (hw != 0x02 && hw != 0x03 && hw != 0x44 && hw != 0x46)
    return false;
  GasReading r;
  r.batt_pct = cell_percent(d[2] / 256.0f * 2.0f + 1.5f);
  const int raw_t = d[3] & 0x3F;
  const int temp = raw_t == 0 ? -40 : static_cast<int>((raw_t - 25) * 1.776964f);
  r.temp_c10 = static_cast<int16_t>(temp * 10);
  int elapsed = 0, best_time = 0, best_amp = 0;
  for (int block = 0; block < 3; block++) {
    uint64_t bits = 0;
    for (int i = 0; i < 5; i++)
      bits |= static_cast<uint64_t>(d[4 + block * 5 + i]) << (8 * i);
    for (int k = 0; k < 4; k++) {
      elapsed += static_cast<int>((bits >> (10 * k)) & 0x1F) + 1;  // die Zeit läuft, bis ein Echo gemeldet wird
      const int amp = static_cast<int>((bits >> (10 * k + 5)) & 0x1F);
      if (amp == 0)
        continue;
      if (amp > best_amp) {
        best_amp = amp;
        best_time = elapsed;
      }
      elapsed = 0;
    }
  }
  if (best_amp < 2 || best_time < 2) {
    r.quality = 0;
    r.status = GasStatus::LOW_QUALITY;
  } else {
    r.quality = 3;
    const float t = static_cast<float>(temp);
    const float butane = (100 - (propane_pct < 0 ? 0 : propane_pct > 100 ? 100 : propane_pct)) / 100.0f;
    const float speed = 1040.71f - 4.87f * t - 137.5f * butane - 0.0107f * t * t - 1.63f * t * butane;  // m/s im Flüssiggas
    r.height_mm = static_cast<int16_t>(lroundf(speed * best_time / 100.0f));                            // Zeit in 10-µs-Schritten
  }
  *out = r;
  return true;
}

// Kennung 0x09CC (Senso4s) oder 0x0059 (ältere Firmware), mind. 11 Byte: [0] Modell/Nutzung, [1] Füllstand oder Code, [4] Batterie, [6..11] MAC
bool gas_decode_senso4s(const std::vector<uint8_t> &adv, const BtAddr &mac, long, GasReading *out) {
  size_t n = 0;
  const uint8_t *d = mfg(adv, 0x09CC, &n);
  bool nordic = false;
  if (d == nullptr) {
    d = mfg(adv, 0x0059, &n);
    nordic = true;
  }
  if (d == nullptr || n < 11)
    return false;
  const uint8_t lvl = d[1];
  if (!(lvl <= 100 || (lvl >= 0xF1 && lvl <= 0xF7) || lvl == 0xFC || lvl == 0xFE || lvl == 0xFF) || d[4] > 100)
    return false;
  if (nordic) {  // die Kennung teilen sich viele Geräte (auch Mopeka): Aufbau und eigene MAC prüfen
    if (n != 12 || (d[0] & 0x0F) < 1 || (d[0] & 0x0F) > 5)
      return false;
    bool fwd = true, rev = true;
    for (int i = 0; i < 6; i++) {
      fwd = fwd && d[6 + i] == mac.b[i];
      rev = rev && d[6 + i] == mac.b[5 - i];
    }
    if (!fwd && !rev)
      return false;
  }
  GasReading r;
  r.batt_pct = static_cast<int8_t>(d[4]);
  unsigned warn = (d[0] >> 4) < 8 ? (d[0] >> 4) & 0x07 : 0;  // nur Plus: 1 Temperatur, 2 Schräglage, 4 Bewegung
  if (lvl <= 100)
    r.level_pm = static_cast<int16_t>(lvl * 10);
  if (lvl >= 0xF1 && lvl <= 0xF7)
    warn |= lvl - 0xF0;
  if (lvl == 0xFF)
    r.status = GasStatus::NOT_READY;
  else if (lvl == 0xFC)
    r.status = GasStatus::SETUP_ERROR;
  else if (lvl == 0xFE)
    r.status = GasStatus::BATTERY_EMPTY;
  else if (warn & 4)
    r.status = GasStatus::MOTION;
  else if (warn & 2)
    r.status = GasStatus::INCLINE;
  else if (warn & 1)
    r.status = GasStatus::TEMPERATURE;
  else if (lvl > 100)
    r.status = GasStatus::DISTURBED;
  *out = r;
  return true;
}

// Kennung 0xFFFF mit genau 4 Byte ([1] Batterie in %, [2] Rohfüllstand) und die 128-Bit-Dienst-UUID von Rotarex im selben Werbepaket.
// 0xFFFF ist die freie Testkennung des Bluetooth SIG: ohne die UUID wäre ein Paket nicht zuzuordnen.
bool gas_decode_dimes(const std::vector<uint8_t> &adv, const BtAddr &, long, GasReading *out) {
  static const uint8_t kUuid[16] = {0xE8, 0xBD, 0xE1, 0x05, 0x1B, 0x38, 0xBF, 0xA1, 0xDA, 0x45, 0x3D, 0x18, 0x6A, 0x83, 0x67, 0x2B};
  size_t n = 0;
  const uint8_t *d = mfg(adv, 0xFFFF, &n);
  if (d == nullptr || n != 4)
    return false;
  bool uuid = false;
  for (uint8_t type : {0x06, 0x07}) {
    size_t len = 0;
    const uint8_t *u = bt_ad_find(adv, type, &len);
    for (size_t i = 0; u != nullptr && i + 16 <= len; i += 16)
      uuid = uuid || memcmp(u + i, kUuid, 16) == 0;
  }
  // Bis zur ersten Messung nach Batteriewechsel/Einschalten: Batterie 0 % oder Werte außerhalb des Bereichs
  if (!uuid || d[1] == 0 || d[1] > 100 || d[2] > 100)
    return false;
  GasReading r;
  r.batt_pct = static_cast<int8_t>(d[1]);
  r.raw_level = static_cast<int8_t>(d[2]);
  *out = r;
  return true;
}

const char *dimes_tank_name(DimesTank t) {
  switch (t) {
    case DimesTank::CAMPING_CYLINDER: return "camping_cylinder";
    case DimesTank::CAMPING_SMART: return "camping_smart";
    case DimesTank::CAMPING_TANK: return "camping_tank";
    case DimesTank::CYLINDER: return "cylinder";
    case DimesTank::TANK: return "tank";
  }
  return "?";
}

int dimes_level(int raw, bool europe, DimesTank tank) {
  if (tank == DimesTank::CAMPING_TANK)
    return raw >= 100 ? 100 : raw + 1;
  if (europe && tank != DimesTank::CAMPING_SMART)
    return (70 * raw + 1407 + 50) / 100;  // raw * 0,7 + 14,07, gerundet
  return raw;
}

int16_t gas_level_from_height(int height_mm, int empty_mm, int full_mm) {
  if (height_mm < 0 || full_mm <= empty_mm)
    return -1;
  const long p = lroundf((height_mm - empty_mm) * 1000.0f / (full_mm - empty_mm));
  return static_cast<int16_t>(p < 0 ? 0 : p > 1000 ? 1000 : p);
}

}  // namespace lin_bus_adapter
