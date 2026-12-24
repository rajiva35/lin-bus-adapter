// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "victron_proto.h"

#include <cmath>
#include <cstring>

#include "bt_types.h"

namespace lin_bus_adapter {
namespace {

#define NA kVicNoNa
#define K VicKind
// Häufige Felder
#define F_STATE {"state", K::STATE, 8, 0xFF, 1, 0, "State", nullptr, nullptr, nullptr, 0}
#define F_ERROR {"error", K::U, 8, 0xFF, 1, 0, "Error code", nullptr, nullptr, nullptr, 0}
#define F_U(key, bits, na, sc, off, name, unit, cls, dec) {key, K::U, bits, na, sc, off, name, unit, cls, "measurement", dec}
#define F_S(key, bits, na, sc, name, unit, cls, dec) {key, K::S, bits, na, sc, 0, name, unit, cls, "measurement", dec}
#define F_N(key, bits, na, name) {key, K::U, bits, na, 1, 0, name, nullptr, nullptr, nullptr, 0}
#define F_SKIP(bits) {nullptr, K::SKIP, bits, NA, 1, 0, nullptr, nullptr, nullptr, nullptr, 0}
#define F_YIELD(key) {key, K::U, 16, 0xFFFF, 10, 0, "Yield today", "Wh", "energy", "total_increasing", 0}
#define F_VOLT(key, name) F_S(key, 16, 0x7FFF, 0.01, name, "V", "voltage", 2)
#define F_REMAIN F_U("remaining_time", 16, 0xFFFF, 1, 0, "Remaining time", "min", "duration", 0)
#define F_SOC10 F_U("soc", 10, 0x3FF, 0.1, 0, "State of charge", "%", "battery", 1)
#define F_CONSUMED F_U("consumed_ah", 20, 0xFFFFF, -0.1, 0, "Consumed charge", "Ah", nullptr, 1)
#define F_AUX {"aux", K::AUX, 16, NA, 1, 0, nullptr, nullptr, nullptr, nullptr, 0}
#define F_CURRENT22 F_S("current", 22, 0x3FFFFF, 0.001, "Current", "A", "current", 3)
#define F_TEMP7(key, name) F_U(key, 7, 0x7F, 1, -40, name, "°C", "temperature", 0)
#define F_CELL(n) F_U("cell_" #n, 7, 0x7F, 0.01, 2.6, "Cell " #n " voltage", "V", "voltage", 2)

const VicField kSolar[] = {F_STATE, F_ERROR, F_VOLT("voltage", "Battery voltage"), F_S("current", 16, 0x7FFF, 0.1, "Charging current", "A", "current", 1),
                           F_YIELD("yield_today"), F_U("pv_power", 16, 0xFFFF, 1, 0, "PV power", "W", "power", 0),
                           F_U("load_current", 9, 0x1FF, 0.1, 0, "Load current", "A", "current", 1)};
const VicField kMonitor[] = {F_REMAIN, F_VOLT("voltage", "Voltage"), F_N("alarm", 16, NA, "Alarm reason"), F_AUX, F_CURRENT22, F_CONSUMED, F_SOC10};
const VicField kInverter[] = {F_STATE, F_N("alarm", 16, NA, "Alarm reason"), F_VOLT("voltage", "Battery voltage"),
                              F_U("ac_apparent_power", 16, 0xFFFF, 1, 0, "AC apparent power", "VA", "apparent_power", 0),
                              F_U("ac_voltage", 15, 0x7FFF, 0.01, 0, "AC voltage", "V", "voltage", 2), F_U("ac_current", 11, 0x7FF, 0.1, 0, "AC current", "A", "current", 1)};
const VicField kDcdc[] = {F_STATE, F_ERROR, F_U("input_voltage", 16, 0xFFFF, 0.01, 0, "Input voltage", "V", "voltage", 2),
                          F_VOLT("output_voltage", "Output voltage"), F_N("off_reason", 32, NA, "Off reason")};
const VicField kLithium[] = {F_N("bms_flags", 32, NA, "BMS flags"), F_N("error_flags", 16, NA, "Error flags"),
                             F_CELL(1), F_CELL(2), F_CELL(3), F_CELL(4), F_CELL(5), F_CELL(6), F_CELL(7), F_CELL(8),
                             F_U("voltage", 12, 0xFFF, 0.01, 0, "Battery voltage", "V", "voltage", 2),
                             F_N("balancer_status", 4, 0xF, "Balancer status"), F_TEMP7("temperature", "Battery temperature")};
const VicField kInverterRs[] = {F_STATE, F_ERROR, F_VOLT("voltage", "Battery voltage"), F_S("current", 16, 0x7FFF, 0.1, "Battery current", "A", "current", 1),
                                F_U("pv_power", 16, 0xFFFF, 1, 0, "PV power", "W", "power", 0), F_YIELD("yield_today"),
                                F_S("ac_out_power", 16, 0x7FFF, 1, "AC output power", "W", "power", 0)};
#define F_OUTPUT(n) F_U("output_voltage_" #n, 13, 0x1FFF, 0.01, 0, "Output " #n " voltage", "V", "voltage", 2), \
                    F_U("output_current_" #n, 11, 0x7FF, 0.1, 0, "Output " #n " current", "A", "current", 1)
const VicField kAcCharger[] = {F_STATE, F_ERROR, F_OUTPUT(1), F_OUTPUT(2), F_OUTPUT(3), F_TEMP7("temperature", "Temperature"),
                               F_U("ac_current", 9, 0x1FF, 0.1, 0, "AC current", "A", "current", 1)};
const VicField kProtect[] = {F_STATE, F_N("output_state", 8, 0xFF, "Output state"), F_ERROR, F_N("alarm", 16, NA, "Alarm reason"), F_N("warning", 16, NA, "Warning reason"),
                             F_VOLT("input_voltage", "Input voltage"), F_U("output_voltage", 16, 0xFFFF, 0.01, 0, "Output voltage", "V", "voltage", 2),
                             F_N("off_reason", 32, NA, "Off reason")};
const VicField kLynx[] = {F_N("error_flags", 8, NA, "Error flags"), F_REMAIN, F_VOLT("voltage", "Voltage"), F_S("current", 16, 0x7FFF, 0.1, "Current", "A", "current", 1),
                          F_N("io_status", 16, NA, "IO status"), F_N("alarm", 18, NA, "Alarm reason"), F_SOC10, F_CONSUMED, F_TEMP7("temperature", "Battery temperature")};
const VicField kMultiRs[] = {F_STATE, F_ERROR, F_S("current", 16, 0x7FFF, 0.1, "Battery current", "A", "current", 1),
                             F_U("voltage", 14, 0x3FFF, 0.01, 0, "Battery voltage", "V", "voltage", 2), F_N("active_ac_in", 2, 3, "Active AC input"),
                             F_S("ac_in_power", 16, 0x7FFF, 1, "AC input power", "W", "power", 0), F_S("ac_out_power", 16, 0x7FFF, 1, "AC output power", "W", "power", 0),
                             F_U("pv_power", 16, 0xFFFF, 1, 0, "PV power", "W", "power", 0), F_YIELD("yield_today")};
const VicField kVeBus[] = {F_STATE, F_ERROR, F_S("current", 16, 0x7FFF, 0.1, "Battery current", "A", "current", 1),
                           F_U("voltage", 14, 0x3FFF, 0.01, 0, "Battery voltage", "V", "voltage", 2), F_N("active_ac_in", 2, 3, "Active AC input"),
                           F_S("ac_in_power", 19, 0x3FFFF, 1, "AC input power", "W", "power", 0), F_S("ac_out_power", 19, 0x3FFFF, 1, "AC output power", "W", "power", 0),
                           F_N("alarm", 2, 3, "Alarm"), F_TEMP7("temperature", "Battery temperature"), F_U("soc", 7, 0x7F, 1, 0, "State of charge", "%", "battery", 0)};
const VicField kDcMeter[] = {{"meter_type", K::S, 16, NA, 1, 0, "Meter type", nullptr, nullptr, nullptr, 0}, F_VOLT("voltage", "Voltage"),
                             F_N("alarm", 16, NA, "Alarm reason"), F_AUX, F_CURRENT22};
const VicField kOrionXs[] = {F_STATE, F_ERROR, F_U("output_voltage", 16, 0xFFFF, 0.01, 0, "Output voltage", "V", "voltage", 2),
                             F_U("output_current", 16, 0xFFFF, 0.1, 0, "Output current", "A", "current", 1),
                             F_U("input_voltage", 16, 0xFFFF, 0.01, 0, "Input voltage", "V", "voltage", 2),
                             F_U("input_current", 16, 0xFFFF, 0.1, 0, "Input current", "A", "current", 1), F_N("off_reason", 32, NA, "Off reason")};

// Ersatzfelder des Zusatzeingangs, Index = Modus (0 Starterbatterie, 1 Mittelpunkt, 2 Temperatur)
const VicField kAux[] = {F_VOLT("starter_voltage", "Starter battery voltage"), F_U("midpoint_voltage", 16, NA, 0.01, 0, "Midpoint voltage", "V", "voltage", 2),
                         F_U("temperature", 16, 0xFFFF, 0.01, -273.15, "Temperature", "°C", "temperature", 1)};

#define T(rec, name, arr) {rec, name, arr, sizeof(arr) / sizeof(arr[0])}
const VicType kTypes[] = {
    T(0x01, "Solar charger", kSolar),         T(0x02, "Battery monitor", kMonitor),      T(0x03, "Inverter", kInverter),
    T(0x04, "DC-DC converter", kDcdc),        T(0x05, "SmartLithium", kLithium),         T(0x06, "Inverter RS", kInverterRs),
    T(0x08, "AC charger", kAcCharger),        T(0x09, "Smart BatteryProtect", kProtect), T(0x0A, "Lynx Smart BMS", kLynx),
    T(0x0B, "Multi RS", kMultiRs),            T(0x0C, "VE.Bus", kVeBus),                 T(0x0D, "DC energy meter", kDcMeter),
    T(0x0F, "Orion XS", kOrionXs),
};
#undef NA
#undef K

const char *state_text(uint32_t s) {
  switch (s) {
    case 0: return "off";
    case 1: return "low power";
    case 2: return "fault";
    case 3: return "bulk";
    case 4: return "absorption";
    case 5: return "float";
    case 6: return "storage";
    case 7: return "equalize";
    case 8: return "passthru";
    case 9: return "inverting";
    case 10: return "assisting";
    case 11: return "power supply";
    case 245: return "starting up";
    case 246: return "repeated absorption";
    case 247: return "recondition";
    case 248: return "battery safe";
    case 249: return "active";
    case 252: return "external control";
    default: return "unknown";
  }
}

// ---- AES-128, nur Verschlüsseln (CTR braucht nicht mehr)
uint8_t xtime(uint8_t x) { return static_cast<uint8_t>((x << 1) ^ ((x & 0x80) ? 0x1B : 0)); }
const uint8_t kSbox[256] = {
#include "victron_sbox.inc"
};

}  // namespace

void victron_aes128_encrypt(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]) {
  uint8_t rk[16], s[16], rcon = 1;
  memcpy(rk, key, 16);
  for (int i = 0; i < 16; i++)
    s[i] = in[i] ^ rk[i];
  for (int round = 1; round <= 10; round++) {
    uint8_t t[16];
    for (int i = 0; i < 16; i++)  // SubBytes und ShiftRows
      t[i] = kSbox[s[(i + 4 * (i % 4)) % 16]];
    if (round < 10) {
      for (int c = 0; c < 16; c += 4) {  // MixColumns
        const uint8_t a = t[c], b = t[c + 1], d = t[c + 2], e = t[c + 3];
        const uint8_t all = a ^ b ^ d ^ e;
        t[c] = a ^ all ^ xtime(a ^ b);
        t[c + 1] = b ^ all ^ xtime(b ^ d);
        t[c + 2] = d ^ all ^ xtime(d ^ e);
        t[c + 3] = e ^ all ^ xtime(e ^ a);
      }
    }
    rk[0] ^= kSbox[rk[13]] ^ rcon;
    rk[1] ^= kSbox[rk[14]];
    rk[2] ^= kSbox[rk[15]];
    rk[3] ^= kSbox[rk[12]];
    for (int i = 4; i < 16; i++)
      rk[i] ^= rk[i - 4];
    rcon = xtime(rcon);
    for (int i = 0; i < 16; i++)
      s[i] = t[i] ^ rk[i];
  }
  memcpy(out, s, 16);
}

const VicType *victron_types(size_t *n) {
  *n = sizeof(kTypes) / sizeof(kTypes[0]);
  return kTypes;
}

const VicType *victron_type(uint8_t record) {
  for (const VicType &t : kTypes)
    if (t.record == record)
      return &t;
  return nullptr;
}

bool victron_find(const std::vector<uint8_t> &adv, const uint8_t **data, size_t *len, VicHeader *h) {
  size_t n = 0;
  const uint8_t *p = bt_ad_find(adv, 0xFF, &n);
  if (p == nullptr || n < 2 + 9 || (p[0] | (p[1] << 8)) != kVictronCompany || p[2] != 0x10)
    return false;
  p += 2;
  h->model = static_cast<uint16_t>(p[2] | (p[3] << 8));
  h->record = p[4];
  h->counter = static_cast<uint16_t>(p[5] | (p[6] << 8));
  h->key_check = p[7];
  *data = p;
  *len = n - 2;
  return true;
}

bool victron_decrypt(const uint8_t *data, size_t len, const uint8_t key[16], uint8_t *out, size_t *out_len) {
  if (len < 9 || data[0] != 0x10 || data[7] != key[0])
    return false;
  size_t n = len - 8;
  if (n > kVictronMaxData)
    n = kVictronMaxData;
  uint8_t ctr[16] = {data[5], data[6]};
  uint8_t ks[16];
  for (size_t i = 0; i < n; i++) {
    if (i % 16 == 0) {
      victron_aes128_encrypt(key, ctr, ks);
      for (int k = 0; k < 16 && ++ctr[k] == 0; k++) {
      }
    }
    out[i] = data[8 + i] ^ ks[i % 16];
  }
  *out_len = n;
  return true;
}

void victron_decode(const VicType &t, const uint8_t *plain, size_t len, std::vector<VicValue> *out) {
  out->clear();
  size_t pos = 0;
  auto read = [&](unsigned bits) {
    uint32_t v = 0;
    for (unsigned i = 0; i < bits; i++, pos++)
      v |= static_cast<uint32_t>((plain[pos >> 3] >> (pos & 7)) & 1) << i;
    return v;
  };
  for (size_t i = 0; i < t.n; i++) {
    const VicField *f = &t.fields[i];
    const unsigned need = f->bits + (f->kind == VicKind::AUX ? 2 : 0);
    if (pos + need > len * 8)
      break;  // Paket zu kurz: die restlichen Felder fehlen
    uint32_t raw = read(f->bits);
    if (f->kind == VicKind::SKIP)
      continue;
    if (f->kind == VicKind::AUX) {
      const uint32_t mode = read(2);
      if (mode > 2)
        continue;  // kein Zusatzeingang
      f = &kAux[mode];
    }
    VicValue v{f, f->na == kVicNoNa || raw != f->na, 0, nullptr};
    double num = raw;
    if (f->kind == VicKind::S && f->bits < 32 && (raw & (1u << (f->bits - 1))))
      num = static_cast<double>(raw) - static_cast<double>(1u << f->bits);
    v.number = num * f->scale + f->offset;
    if (f->kind == VicKind::STATE)
      v.text = state_text(raw);
    out->push_back(v);
  }
}

bool victron_key_parse(const std::string &hex, uint8_t key[16]) {
  if (hex.size() != 32)
    return false;
  for (size_t i = 0; i < 32; i++) {
    const char c = hex[i];
    int d;
    if (c >= '0' && c <= '9')
      d = c - '0';
    else if (c >= 'a' && c <= 'f')
      d = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F')
      d = c - 'A' + 10;
    else
      return false;
    key[i / 2] = static_cast<uint8_t>(i % 2 ? (key[i / 2] | d) : (d << 4));
  }
  return true;
}

void victron_put_be(std::vector<uint8_t> *o, int64_t value, size_t len) {
  for (size_t i = len; i > 0; i--)
    o->push_back(static_cast<uint8_t>(static_cast<uint64_t>(value) >> (8 * (i - 1))));
}

std::vector<VicBlockField> victron_block_layout(const VicType &t) {
  std::vector<VicBlockField> out;
  uint8_t off = 0;
  for (size_t i = 0; i < t.n; i++) {
    const VicField &f = t.fields[i];
    if (f.kind == VicKind::SKIP)
      continue;
    VicBlockField b{f.key, off, 0, false, f.decimals};
    if (f.kind == VicKind::AUX) {
      b = {"aux", off, 5, true, 2};
    } else {
      // Wertebereich in Ausgabeeinheiten bestimmt Breite und Vorzeichen
      const double span = static_cast<double>(1ull << f.bits);
      double lo = f.kind == VicKind::S ? -span / 2 + 1 : 0, hi = f.kind == VicKind::S ? span / 2 - 1 : span - 1;
      if (f.na != kVicNoNa && f.na == static_cast<uint32_t>(hi))
        hi -= 1;
      const double p = std::pow(10.0, f.decimals);
      const double a = (lo * f.scale + f.offset) * p, z = (hi * f.scale + f.offset) * p;
      const double mn = a < z ? a : z, mx = a < z ? z : a;
      b.is_signed = mn < -0.5;
      const bool flags = !b.is_signed && f.na == kVicNoNa && f.scale == 1 && f.offset == 0;
      for (b.len = 1; b.len < 4; b.len *= 2) {
        const double full = static_cast<double>(1ull << (8 * b.len));
        if (b.is_signed ? (mn > -full / 2 + 0.5 && mx < full / 2 - 0.5) : (flags ? mx < full - 0.5 : mx < full - 1.5))
          break;
      }
    }
    off = static_cast<uint8_t>(off + b.len);
    out.push_back(b);
  }
  return out;
}

std::vector<uint8_t> victron_block(const VicType &t, const std::vector<VicValue> &values) {
  std::vector<uint8_t> o;
  for (const VicBlockField &b : victron_block_layout(t)) {
    const bool aux = strcmp(b.key, "aux") == 0;
    const VicValue *v = nullptr;
    int mode = 3;
    for (const VicValue &x : values) {
      if (!aux && strcmp(x.field->key, b.key) == 0)
        v = &x;
      for (int m = 0; aux && m < 3; m++)
        if (x.field == &kAux[m]) {
          v = &x;
          mode = m;
        }
    }
    const size_t len = aux ? 4 : b.len;
    if (aux)
      o.push_back(static_cast<uint8_t>(mode));
    const uint64_t na = b.is_signed ? (1ull << (8 * len - 1)) : (1ull << (8 * len)) - 1;
    const bool ok = v != nullptr && v->valid;
    const double p = std::pow(10.0, aux ? v != nullptr ? v->field->decimals : 0 : b.decimals);
    victron_put_be(&o, ok ? std::llround(v->number * p) : static_cast<int64_t>(na), len);
  }
  return o;
}

std::vector<const VicField *> victron_all_fields() {
  std::vector<const VicField *> out;
  auto add = [&](const VicField &f) {
    if (f.kind == VicKind::SKIP || f.kind == VicKind::AUX)
      return;
    for (const VicField *o : out)
      if (strcmp(o->key, f.key) == 0)
        return;
    out.push_back(&f);
  };
  for (const VicType &t : kTypes)
    for (size_t i = 0; i < t.n; i++)
      add(t.fields[i]);
  for (const VicField &f : kAux)
    add(f);
  return out;
}

}  // namespace lin_bus_adapter
