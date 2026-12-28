// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "bt_commands.h"

#include <cstdio>
#include <cstdlib>

#include "lba_text.h"

namespace lin_bus_adapter {

namespace {

std::string lower(std::string s) {
  for (auto &ch : s)
    ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
  return s;
}

std::string peer_state_text(const BtHost::PeerInfo &p) {
  char b[96];
  switch (p.state) {
    case BtHost::PeerState::LISTEN: return LBA_T_BT_PEER_LISTEN;
    case BtHost::PeerState::IDLE:
      if (p.has_poll) {
        const unsigned long due = (p.poll.due_in_ms + 999) / 1000;
        if (due != 0 && p.poll.failed) {
          snprintf(b, sizeof(b), LBA_T_BT_PEER_BACKOFF, due);
          return b;
        }
        if (due != 0 && p.poll.measured) {
          snprintf(b, sizeof(b), LBA_T_BT_PEER_MEASURED, (unsigned long) ((p.poll.age_ms + 500) / 1000), due);
          return b;
        }
        if (p.seen && p.seen_ago_ms <= BtHost::kSeenMaxAgeMs)
          return LBA_T_BT_PEER_DUE;
      }
      return LBA_T_BT_PEER_IDLE;
    case BtHost::PeerState::CONNECTING: return LBA_T_BT_PEER_CONNECTING;
    case BtHost::PeerState::CONNECTED: return LBA_T_BT_PEER_CONNECTED;
    case BtHost::PeerState::BACKOFF: snprintf(b, sizeof(b), LBA_T_BT_PEER_BACKOFF, (unsigned long) ((p.retry_in_ms + 999) / 1000)); return b;
  }
  return std::string();
}

std::string device_text(const BtCommandContext &c, const BtDeviceDesc &d, bool detail) {
  char b[256];
  std::string out;
  snprintf(b, sizeof(b), LBA_T_BT_LIST_DEV, d.id, d.name, d.version);
  out += b;
  out += std::string("\n") + (d.kind == BtKind::CONNECT ? LBA_T_BT_LIST_KIND_CONNECT : d.kind == BtKind::POLL ? LBA_T_BT_LIST_KIND_POLL : LBA_T_BT_LIST_KIND_ADV);
  if (d.active_scan)
    out += std::string("\n") + LBA_T_BT_LIST_ACTIVE_SCAN;
  if (d.rs485_id != 0) {
    snprintf(b, sizeof(b), LBA_T_BT_LIST_RS485, d.writable ? "CA" : "Ca", (unsigned) d.rs485_id);
    out += std::string("\n") + b;
  } else {
    out += std::string("\n") + LBA_T_BT_LIST_RS485_NONE;
  }
  const std::string macs = c.cfg.macs ? c.cfg.macs(d.id) : std::string();
  if (d.custom != nullptr && c.cfg.raw && !macs.empty()) {  // eigene Form mit festen Plätzen
    out += std::string("\n  ") + bt_mac_key(d.id) + ":" + d.custom->list_show(c.cfg.raw(d.id), c.host != nullptr ? c.host->device(d.id) : nullptr);
  } else {
    snprintf(b, sizeof(b), LBA_T_BT_LIST_MACS, bt_mac_key(d.id).c_str(), macs.empty() ? LBA_T_BT_LIST_MAC_UNSET : macs.c_str());
    out += std::string("\n") + b;
  }
  const BtSelection now = resolve_bt_devices(*c.table, c.cfg, c.max_conn);
  const BtState st = bt_state(d, *c.boot, now);
  snprintf(b, sizeof(b), LBA_T_BT_LIST_STATE, bt_state_text(st, d, c.max_conn).c_str());
  out += std::string("\n") + b;
  if (detail) {
    snprintf(b, sizeof(b), LBA_T_BT_LIST_KEY, bt_enable_key(d.id).c_str());
    out += std::string("\n") + b;
    for (size_t i = 0; i < d.n_settings; i++) {  // Einstellungen des Geräts mit aktuellem (RAM-)Wert
      const std::string key = bt_setting_key(d.id, d.settings[i].suffix);
      snprintf(b, sizeof(b), LBA_T_BT_LIST_SETTING, key.c_str(), c.cfg.number ? c.cfg.number(key) : d.settings[i].def);
      out += std::string("\n") + b;
    }
    if (c.host != nullptr && (st == BtState::ACTIVE || st == BtState::ACTIVE_OFF_AFTER_REBOOT)) {
      for (const BtHost::PeerInfo &p : c.host->peers()) {
        if (p.dev_id != d.id)
          continue;
        if (p.seen)
          snprintf(b, sizeof(b), LBA_T_BT_PEER_LINE, bt_addr_str(p.addr).c_str(), peer_state_text(p).c_str(), (int) p.rssi, (unsigned long) ((p.seen_ago_ms + 500) / 1000));
        else
          snprintf(b, sizeof(b), LBA_T_BT_PEER_UNSEEN, bt_addr_str(p.addr).c_str(), peer_state_text(p).c_str());
        out += std::string("\n") + b;
      }
    }
  }
  return out;
}

const char *stack_text(const BtCommandContext &c) {
  return c.host == nullptr ? LBA_T_BT_STACK_NOT_BUILT : c.host->failed() ? LBA_T_BT_STACK_FAILED : c.host->stopped() ? LBA_T_BT_STACK_STOPPED : c.host->started() ? LBA_T_BT_STACK_RUNNING : LBA_T_BT_STACK_IDLE;
}

// Hinweis hinter einer Scan-Zeile, wenn die Adresse schon einem Gerät zugeordnet ist (<id>.mac): macht neue Geräte leichter erkennbar.
std::string configured_marker(const BtCommandContext &c, const BtAddr &addr) {
  if (c.table == nullptr || !c.cfg.macs)
    return std::string();
  const std::string want = bt_addr_str(addr);
  char b[96];
  for (const BtDeviceDesc *d : *c.table) {
    std::vector<BtAddr> list;
    if (bt_addr_list_parse(c.cfg.macs(d->id), kBtMaxMacs, &list) != BtListErr::OK)
      continue;
    for (size_t i = 0; i < list.size(); i++) {
      if (bt_addr_str(list[i]) != want)
        continue;
      const int slot = d->custom != nullptr && c.cfg.raw ? d->custom->slot_of(c.cfg.raw(d->id), addr) : (int) i + 1;
      snprintf(b, sizeof(b), LBA_T_BT_SCAN_CONFIGURED, d->id, (unsigned) slot);
      std::string s = b;
      if (c.cfg.enabled && !c.cfg.enabled(d->id)) {
        snprintf(b, sizeof(b), LBA_T_BT_SCAN_CONFIGURED_OFF, bt_enable_key(d->id).c_str());
        s += b;
      }
      return s;
    }
  }
  return std::string();
}

}  // namespace

std::string bt_status_text(const BtCommandContext &c) {
  if (c.host == nullptr || c.table == nullptr)
    return std::string();
  std::string devs;
  if (c.boot != nullptr) {
    char b[96];
    for (const BtPick &p : c.boot->picks) {
      if (!p.active || p.desc == nullptr)
        continue;
      snprintf(b, sizeof(b), LBA_T_ST_BT_DEV, p.desc->id, (unsigned) p.macs.size());
      devs += (devs.empty() ? "" : ", ") + std::string(b);
    }
  }
  if (devs.empty())
    devs = LBA_T_ST_BT_NO_DEVICES;
  char b[300];
  snprintf(b, sizeof(b), LBA_T_ST_BT, stack_text(c), devs.c_str(), (unsigned) (c.boot != nullptr ? c.boot->slots_used : 0), (unsigned) c.max_conn);
  return b;
}

void register_bt_commands(Console &console, BtCommandContext &ctx) {
  Console *con = &console;
  BtCommandContext *c = &ctx;
  console.add("bt", LBA_T_BT_HELP, [con, c](const std::vector<std::string> &a) {
    if (c->table == nullptr)
      return;
    const std::string sub = a.empty() ? "list" : lower(a[0]);
    char b[200];
    if (sub == "list" && a.size() <= 2) {
      if (a.size() == 2) {
        for (const BtDeviceDesc *d : *c->table) {
          if (a[1] == d->id) {
            con->print(device_text(*c, *d, true));
            return;
          }
        }
        snprintf(b, sizeof(b), LBA_T_BT_UNKNOWN_ID, a[1].c_str());
        con->print(b);
        return;
      }
      const char *stack = stack_text(*c);
      snprintf(b, sizeof(b), LBA_T_BT_LIST_HEAD, (unsigned) (c->boot != nullptr ? c->boot->slots_used : 0), (unsigned) c->max_conn, stack);
      con->print(b);
      for (const BtDeviceDesc *d : *c->table)
        con->print(device_text(*c, *d, false));
      return;
    }
    if (sub == "scan" && a.size() <= 2) {
      if (c->host == nullptr) {
        con->print(LBA_T_BT_NOT_BUILT);
        return;
      }
      unsigned long secs = 8;
      if (a.size() == 2) {
        char *end = nullptr;
        secs = strtoul(a[1].c_str(), &end, 10);
        if (a[1].empty() || end == nullptr || *end != '\0' || secs < 1 || secs > 30) {
          con->print(LBA_T_BT_USAGE);
          return;
        }
      }
      if (!c->host->scan_begin((uint32_t) secs * 1000u)) {
        con->print(c->host->stopped() ? LBA_T_BT_STOPPED_RESTART : LBA_T_BT_SCAN_FAIL);
        return;
      }
      snprintf(b, sizeof(b), LBA_T_BT_SCAN_START, (unsigned) secs);
      con->print(b);
      while (c->host->scan_running() && c->sleep_ms)
        c->sleep_ms(100);
      const std::vector<BtHost::ScanEntry> r = c->host->scan_results();
      if (r.empty()) {
        con->print(LBA_T_BT_SCAN_NONE);
      } else {
        for (const BtHost::ScanEntry &e : r) {
          const std::string label = e.hint.empty() ? e.name : e.name.empty() ? e.hint : e.name + " [" + e.hint + "]";
          snprintf(b, sizeof(b), LBA_T_BT_SCAN_LINE, bt_addr_str(e.addr).c_str(), (int) e.rssi, label.empty() ? "-" : label.c_str(), e.connectable ? LBA_T_BT_SCAN_CONNECTABLE : "");
          con->print(std::string(b) + configured_marker(*c, e.addr));
        }
        snprintf(b, sizeof(b), LBA_T_BT_SCAN_DONE, (unsigned) r.size());
        con->print(b);
      }
      return;
    }
    con->print(LBA_T_BT_USAGE);
  });
}

}  // namespace lin_bus_adapter
