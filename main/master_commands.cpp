// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "master_commands.h"

#include <cstdio>

#include "lba_text.h"

namespace lin_bus_adapter {

namespace {

std::string device_text(const MasterCommandContext &c, const MasterDeviceDesc &d, bool detail) {
  char b[256];
  std::string out;
  snprintf(b, sizeof(b), LBA_T_MASTER_LIST_DEV, d.id, d.name, d.version);
  out += b;
  snprintf(b, sizeof(b), LBA_T_MASTER_LIST_LINE, master_line_text(d.profile).c_str(), master_ids_text(d.frame_ids).c_str());
  out += std::string("\n") + b;
  const MasterSelection now = resolve_master_devices(*c.table, c.enabled, c.requested_master);
  const MasterStateInfo st = master_state(d, c.enabled(d.id), c.boot_master, c.requested_master, c.boot, now);
  snprintf(b, sizeof(b), LBA_T_MASTER_LIST_STATE, master_state_text(st).c_str());
  out += std::string("\n") + b;
  if (detail) {
    snprintf(b, sizeof(b), LBA_T_MASTER_LIST_KEY, master_enable_key(d.id).c_str());
    out += std::string("\n") + b;
    lin::DeviceStats s;
    if (st.state == MasterState::ACTIVE || st.state == MasterState::ACTIVE_OFF_AFTER_REBOOT) {
      if (c.stats && c.stats(d.id, &s)) {
        snprintf(b, sizeof(b), LBA_T_MASTER_LIST_STATS, (unsigned long) ((s.interval_ms + 500) / 1000), (unsigned long) s.executed, (unsigned long) s.failed, (unsigned long) s.last_late_ms,
                 (unsigned long) s.max_late_ms, (unsigned long) s.max_bus_ms);
        out += std::string("\n") + b;
      }
    }
  }
  return out;
}

}  // namespace

void register_master_commands(Console &console, MasterCommandContext &ctx) {
  Console *con = &console;
  MasterCommandContext *c = &ctx;
  console.add("master", LBA_T_MASTER_HELP, [con, c](const std::vector<std::string> &a) {
    if (c->table == nullptr)
      return;
    std::string sub = a.empty() ? "list" : a[0];
    for (auto &ch : sub)
      ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
    if (sub != "list" || a.size() > 2) {
      con->print(LBA_T_MASTER_USAGE);
      return;
    }
    char b[160];
    if (a.size() == 2) {
      for (const MasterDeviceDesc *d : *c->table) {
        if (a[1] == d->id) {
          con->print(device_text(*c, *d, true));
          return;
        }
      }
      snprintf(b, sizeof(b), LBA_T_MASTER_UNKNOWN_ID, a[1].c_str());
      con->print(b);
      return;
    }
    snprintf(b, sizeof(b), LBA_T_MASTER_LIST_TITLE, (unsigned) c->table->size(), c->requested_master ? "master" : "slave");
    std::string out = b;
    for (const MasterDeviceDesc *d : *c->table)
      out += "\n" + device_text(*c, *d, false);
    con->print(out);
  });
}

}  // namespace lin_bus_adapter
