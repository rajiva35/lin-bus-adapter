// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "slave_commands.h"

#include <cctype>
#include <cstdio>

#include "lba_text.h"

namespace lin_bus_adapter {

namespace {

std::string device_text(const SlaveCommandContext &c, const SlaveDeviceDesc &d, bool detail) {
  char b[256];
  std::string out;
  snprintf(b, sizeof(b), LBA_T_SLAVE_LIST_DEV, d.id, d.name, d.version);
  out += b;
  snprintf(b, sizeof(b), LBA_T_SLAVE_LIST_LINE, slave_line_text(d.profile).c_str());
  out += std::string("\n") + b;
  const SlaveSelection now = resolve_slave_devices(*c.table, c.enabled, c.requested_slave);
  const SlaveStateInfo st = slave_state(d, c.enabled(d.id), c.boot_slave, c.requested_slave, c.boot, now, c.tap_pin_of ? c.tap_pin_of(d.id) : -1);
  snprintf(b, sizeof(b), LBA_T_SLAVE_LIST_STATE, slave_state_text(st).c_str());
  out += std::string("\n") + b;
  if (detail) {
    snprintf(b, sizeof(b), LBA_T_SLAVE_LIST_KEY, slave_enable_key(d.id).c_str());
    out += std::string("\n") + b;
  }
  return out;
}

}  // namespace

void register_slave_commands(Console &console, SlaveCommandContext &ctx) {
  Console *con = &console;
  SlaveCommandContext *c = &ctx;
  console.add("slave", LBA_T_SLAVE_HELP, [con, c](const std::vector<std::string> &a) {
    if (c->table == nullptr)
      return;
    std::string sub = a.empty() ? "list" : a[0];
    for (auto &ch : sub)
      ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
    if (sub != "list" || a.size() > 2) {
      con->print(LBA_T_SLAVE_USAGE);
      return;
    }
    char b[160];
    if (a.size() == 2) {
      for (const SlaveDeviceDesc *d : *c->table) {
        if (a[1] == d->id) {
          con->print(device_text(*c, *d, true));
          return;
        }
      }
      snprintf(b, sizeof(b), LBA_T_SLAVE_UNKNOWN_ID, a[1].c_str());
      con->print(b);
      return;
    }
    snprintf(b, sizeof(b), LBA_T_SLAVE_LIST_TITLE, (unsigned) c->table->size(), c->requested_slave ? "slave" : "master");
    std::string out = b;
    for (const SlaveDeviceDesc *d : *c->table)
      out += "\n" + device_text(*c, *d, false);
    con->print(out);
  });
}

}  // namespace lin_bus_adapter
