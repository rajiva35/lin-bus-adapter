// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "adapter_identity.h"

#include <cctype>

#include "lba_text.h"

namespace lin_bus_adapter {

namespace {
bool alnum(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 && static_cast<unsigned char>(c) < 0x80; }
}  // namespace

bool check_id_suffix(const std::string &s, std::string *err) {
  bool ok = true;
  for (char c : s)
    if (!alnum(c) && c != '-' && c != '_')
      ok = false;
  if (!s.empty() && (!alnum(s.front()) || !alnum(s.back())))
    ok = false;
  if (!ok && err)
    *err = LBA_T_CFG_SUFFIX_CHARS;
  return ok;
}

AdapterIdentity make_adapter_identity(const AdapterIdentity &d, const std::string &suffix) {
  if (suffix.empty())
    return d;
  AdapterIdentity r = d;
  r.base_topic = d.base_topic + "_" + suffix;
  r.node_id = d.node_id + "_" + suffix;
  r.device_name = d.device_name + " " + suffix;
  r.client_id = d.client_id + "-" + suffix;
  std::string host = suffix;  // Hostnamen kennen keinen Unterstrich
  for (auto &c : host)
    if (c == '_')
      c = '-';
  r.hostname = d.hostname + "-" + host;
  return r;
}

}  // namespace lin_bus_adapter
