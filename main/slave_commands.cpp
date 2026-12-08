// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "slave_commands.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>

#include "lba_text.h"

namespace lin_bus_adapter {

namespace {

std::string device_text(const SlaveCommandContext &c, const SlaveDeviceDesc &d, bool detail) {
  char b[256];
  std::string out;
  snprintf(b, sizeof(b), LBA_T_SLAVE_LIST_DEV, d.id, d.name, d.version);
  out += b;
  if (slave_line_from_cfg(d))
    snprintf(b, sizeof(b), LBA_T_SLAVE_LIST_LINE_CFG, c.cfg_line ? c.cfg_line().c_str() : "?");
  else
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

std::string hex_bytes(const uint8_t *d, size_t n) {
  std::string s;
  char b[4];
  for (size_t i = 0; i < n; i++) {
    snprintf(b, sizeof(b), "%s%02X", i ? " " : "", d[i]);
    s += b;
  }
  return s;
}

// Frame-ID: dezimal oder 0x..; 0..63
bool parse_frame_id(const std::string &s, uint8_t *out) {
  if (s.empty())
    return false;
  char *end = nullptr;
  const bool hex = s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
  const unsigned long v = strtoul(s.c_str(), &end, hex ? 16 : 10);
  if (*end != '\0' || v > 0x3F)
    return false;
  *out = static_cast<uint8_t>(v);
  return true;
}

// Datenbyte: immer hexadezimal (mit oder ohne 0x), wie bei "lin tx"
bool parse_hex_byte(const std::string &s, uint8_t *out) {
  if (s.empty())
    return false;
  char *end = nullptr;
  const unsigned long v = strtoul(s.c_str(), &end, 16);
  if (*end != '\0' || v > 0xFF)
    return false;
  *out = static_cast<uint8_t>(v);
  return true;
}

// a = Argumente ab "resp" (a[0] == "resp")
void resp_command(Console *con, SlaveCommandContext *c, const std::vector<std::string> &a) {
  char b[200];
  if (c->responder == nullptr) {
    con->print(LBA_T_SLAVE_RESP_INACTIVE);
    return;
  }
  std::string sub = a.size() > 1 ? a[1] : "list";
  for (auto &ch : sub)
    ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
  if (sub == "set") {
    if (a.size() < 4 || a.size() > 3 + lin::LinResponder::kMaxData) {
      con->print(a.size() > 3 + lin::LinResponder::kMaxData ? LBA_T_SLAVE_RESP_BAD_DATA_COUNT : LBA_T_SLAVE_RESP_USAGE);
      return;
    }
    uint8_t id;
    if (!parse_frame_id(a[2], &id)) {
      snprintf(b, sizeof(b), LBA_T_SLAVE_RESP_BAD_ID, a[2].c_str());
      con->print(b);
      return;
    }
    uint8_t d[lin::LinResponder::kMaxData];
    const size_t n = a.size() - 3;
    for (size_t i = 0; i < n; i++)
      if (!parse_hex_byte(a[3 + i], &d[i])) {
        snprintf(b, sizeof(b), LBA_T_SLAVE_RESP_BAD_DATA, a[3 + i].c_str());
        con->print(b);
        return;
      }
    c->responder->set(id, d, n);
    snprintf(b, sizeof(b), LBA_T_SLAVE_RESP_SET, id, (unsigned) n, hex_bytes(d, n).c_str());
    con->print(b);
  } else if (sub == "del") {
    uint8_t id;
    if (a.size() != 3) {
      con->print(LBA_T_SLAVE_RESP_USAGE);
      return;
    }
    if (!parse_frame_id(a[2], &id)) {
      snprintf(b, sizeof(b), LBA_T_SLAVE_RESP_BAD_ID, a[2].c_str());
      con->print(b);
      return;
    }
    snprintf(b, sizeof(b), c->responder->remove(id) ? LBA_T_SLAVE_RESP_DEL : LBA_T_SLAVE_RESP_NONE_FOR, id);
    con->print(b);
  } else if (sub == "clear") {
    if (a.size() != 2) {
      con->print(LBA_T_SLAVE_RESP_USAGE);
      return;
    }
    const size_t n = c->responder->size();
    c->responder->clear();
    snprintf(b, sizeof(b), LBA_T_SLAVE_RESP_CLEARED, (unsigned) n);
    con->print(b);
  } else if (sub == "list") {
    if (a.size() > 2) {
      con->print(LBA_T_SLAVE_RESP_USAGE);
      return;
    }
    const auto l = c->responder->list();
    std::string out;
    if (l.empty()) {
      out = LBA_T_SLAVE_RESP_LIST_NONE;
    } else {
      snprintf(b, sizeof(b), LBA_T_SLAVE_RESP_LIST_TITLE, (unsigned) l.size());
      out = b;
      for (const auto &e : l) {
        snprintf(b, sizeof(b), LBA_T_SLAVE_RESP_LIST_LINE, e.id, hex_bytes(e.data, e.len).c_str());
        out += std::string("\n") + b;
      }
    }
    const auto s = c->responder->stats();
    snprintf(b, sizeof(b), LBA_T_SLAVE_RESP_STATS, (unsigned long) s.responses, (unsigned long) s.echo_ok, (unsigned long) s.echo_missing, (unsigned long) s.echo_mismatch, (unsigned long) s.no_entry,
             (unsigned long) s.bad_pid,
             (unsigned long) s.max_latency_us);
    con->print(out + "\n" + b);
  } else {
    con->print(LBA_T_SLAVE_RESP_USAGE);
  }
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
    if (sub == "resp") {
      resp_command(con, c, a);
      return;
    }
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
