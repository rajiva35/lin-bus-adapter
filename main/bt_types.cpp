// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "bt_types.h"

#include <cstdio>

namespace lin_bus_adapter {

namespace {
int hex_val(char c) {
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'a' && c <= 'f')
    return c - 'a' + 10;
  if (c >= 'A' && c <= 'F')
    return c - 'A' + 10;
  return -1;
}
std::string trim(const std::string &s) {
  size_t a = 0, e = s.size();
  while (a < e && (s[a] == ' ' || s[a] == '\t'))
    a++;
  while (e > a && (s[e - 1] == ' ' || s[e - 1] == '\t'))
    e--;
  return s.substr(a, e - a);
}
}  // namespace

bool bt_addr_parse(const std::string &s, BtAddr *out) {
  if (s.size() != 17)
    return false;
  BtAddr a;
  for (int i = 0; i < 6; i++) {
    const size_t p = (size_t) i * 3;
    const int hi = hex_val(s[p]), lo = hex_val(s[p + 1]);
    if (hi < 0 || lo < 0)
      return false;
    if (i < 5 && s[p + 2] != ':')
      return false;
    a.b[i] = (uint8_t) (hi * 16 + lo);
  }
  if (out != nullptr)
    *out = a;
  return true;
}

std::string bt_addr_str(const BtAddr &a) {
  char b[24];
  snprintf(b, sizeof(b), "%02X:%02X:%02X:%02X:%02X:%02X", a.b[0], a.b[1], a.b[2], a.b[3], a.b[4], a.b[5]);
  return b;
}

BtListErr bt_addr_list_parse(const std::string &s, size_t max, std::vector<BtAddr> *out) {
  std::vector<BtAddr> v;
  if (!trim(s).empty()) {
    size_t pos = 0;
    while (true) {
      const size_t comma = s.find(',', pos);
      const std::string item = trim(s.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos));
      BtAddr a;
      if (!bt_addr_parse(item, &a))
        return BtListErr::FORMAT;
      for (const BtAddr &x : v)
        if (x == a)
          return BtListErr::DUPLICATE;
      v.push_back(a);
      if (v.size() > max)
        return BtListErr::TOO_MANY;
      if (comma == std::string::npos)
        break;
      pos = comma + 1;
    }
  }
  if (out != nullptr)
    *out = v;
  return BtListErr::OK;
}

const uint8_t *bt_ad_find(const std::vector<uint8_t> &data, uint8_t type, size_t *len) {
  size_t i = 0;
  while (i < data.size()) {
    const size_t l = data[i];  // Länge ohne dieses Byte
    if (l == 0)
      return nullptr;  // Füllbytes am Ende
    if (i + 1 + l > data.size())
      return nullptr;  // abgeschnitten
    if (data[i + 1] == type) {
      if (len != nullptr)
        *len = l - 1;
      return data.data() + i + 2;
    }
    i += 1 + l;
  }
  return nullptr;
}

std::string bt_ad_name(const std::vector<uint8_t> &data) {
  size_t n = 0;
  const uint8_t *p = bt_ad_find(data, 0x09, &n);
  if (p == nullptr)
    p = bt_ad_find(data, 0x08, &n);
  if (p == nullptr)
    return std::string();
  return std::string(reinterpret_cast<const char *>(p), n);
}

}  // namespace lin_bus_adapter
