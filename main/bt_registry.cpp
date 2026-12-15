// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "bt_registry.h"

#include <cstdio>
#include <deque>
#include <set>

#include "lba_text.h"

namespace lin_bus_adapter {

bool bt_table_valid(const BtTable &t, const MasterTable *masters, const SlaveTable *slaves, std::string *err) {
  std::set<std::string> seen;
  std::set<uint8_t> seen_rw, seen_ro;
  if (masters != nullptr)
    for (const MasterDeviceDesc *m : *masters)
      if (m != nullptr && m->id != nullptr)
        seen.insert(m->id);
  if (slaves != nullptr)
    for (const SlaveDeviceDesc *s : *slaves)
      if (s != nullptr && s->id != nullptr)
        seen.insert(s->id);
  for (const BtDeviceDesc *d : t) {
    auto fail = [&](const std::string &m) {
      if (err)
        *err = std::string(d && d->id ? d->id : "?") + ": " + m;
      return false;
    };
    if (d == nullptr || !master_id_valid(d->id))
      return fail("invalid id (1..11 characters a-z 0-9 _, starts with a letter)");
    if (!seen.insert(d->id).second)
      return fail("duplicate id (ids are unique across master, slave and BT devices)");
    if (d->name == nullptr || *d->name == '\0' || d->version == nullptr || *d->version == '\0')
      return fail("name/version missing");
    if (d->create == nullptr)
      return fail("create missing");
    if (d->max_macs < 1 || d->max_macs > kBtMaxMacs)
      return fail("max_macs out of range (1..8)");
    if (d->rs485_id > kRs485BtMax)
      return fail("rs485_id out of range (1..14, 0 = none)");
    if (d->rs485_id == kRs485AddrReserved)
      return fail("rs485_id 13 is reserved (0x0D = success byte)");
    if ((d->rs485_id != 0) != (d->rs485_of != nullptr))
      return fail("rs485_id and rs485_of belong together");
    if (d->rs485_id != 0 && !(d->writable ? seen_rw : seen_ro).insert(d->rs485_id).second)
      return fail("duplicate rs485_id (CA and Ca each have their own address space)");
  }
  return true;
}

void append_bt_cfg_keys(std::vector<CfgKey> *keys, const BtTable &t) {
  static std::deque<std::string> names;  // deque: die Adressen bleiben beim Anhängen gültig (CfgKey::name zeigt hinein)
  for (const BtDeviceDesc *d : t) {
    names.push_back(bt_enable_key(d->id));
    keys->push_back(CfgKey{names.back().c_str(), CfgType::BOOL, CFG_BOTH, "0", 0, 1, nullptr, true, LBA_T_CFG_H_BT_DEV_ENABLE, nullptr});
    names.push_back(bt_mac_key(d->id));
    keys->push_back(CfgKey{names.back().c_str(), CfgType::STR, CFG_BOTH, "", 17, kBtMaxMacs * 18.0 - 1, nullptr, true, LBA_T_CFG_H_BT_MAC, bt_mac_list_check});
  }
}

bool bt_mac_list_check(const std::string &value, std::string *err) {
  const BtListErr e = bt_addr_list_parse(value, kBtMaxMacs, nullptr);
  if (e == BtListErr::OK)
    return true;
  if (err != nullptr) {
    char b[160];
    if (e == BtListErr::TOO_MANY)
      snprintf(b, sizeof(b), LBA_T_CFG_BT_ERR_MAC_COUNT, (unsigned) kBtMaxMacs);
    else
      snprintf(b, sizeof(b), "%s", e == BtListErr::DUPLICATE ? LBA_T_CFG_BT_ERR_MAC_LIST_DUP : LBA_T_CFG_BT_ERR_MAC_FORMAT);
    *err = b;
  }
  return false;
}

namespace {
// MACs eines Geräts aus der Konfiguration; leer bei ungültigem oder leerem Text.
std::vector<BtAddr> macs_of(const BtDeviceDesc &d, const BtCfgView &v) {
  std::vector<BtAddr> out;
  if (!v.macs)
    return out;
  if (bt_addr_list_parse(v.macs(d.id), d.max_macs, &out) != BtListErr::OK)
    out.clear();
  return out;
}
bool is_enabled(const BtDeviceDesc &d, const BtCfgView &v) { return v.enabled && v.enabled(d.id); }
}  // namespace

size_t bt_slots_used(const BtTable &t, const BtCfgView &v, const std::string &skip_id) {
  size_t n = 0;
  for (const BtDeviceDesc *d : t) {
    if (d->kind != BtKind::CONNECT || skip_id == d->id || !is_enabled(*d, v))
      continue;
    n += macs_of(*d, v).size();
  }
  return n;
}

bool check_bt_config(const BtTable &t, const std::string &key, const std::string &normalized, const BtCfgView &v, size_t max_conn, std::string *err) {
  auto fail = [&](const char *fmt, auto... args) {
    if (err != nullptr) {
      char b[200];
      snprintf(b, sizeof(b), fmt, args...);
      *err = b;
    }
    return false;
  };
  for (const BtDeviceDesc *d : t) {
    if (key == bt_enable_key(d->id)) {
      if (normalized != "1")
        return true;  // ausschalten ist immer erlaubt
      const std::vector<BtAddr> macs = macs_of(*d, v);
      if (macs.empty())
        return fail(LBA_T_CFG_BT_ERR_NO_MAC, bt_mac_key(d->id).c_str());
      if (d->kind == BtKind::CONNECT) {
        const size_t used = bt_slots_used(t, v, d->id);
        if (used + macs.size() > max_conn)
          return fail(LBA_T_CFG_BT_ERR_SLOTS, (unsigned) used, (unsigned) max_conn);
      }
      return true;
    }
    if (key == bt_mac_key(d->id)) {
      std::vector<BtAddr> macs;
      const BtListErr e = bt_addr_list_parse(normalized, d->max_macs, &macs);
      if (e == BtListErr::TOO_MANY)
        return fail(LBA_T_CFG_BT_ERR_MAC_COUNT, (unsigned) d->max_macs);
      if (e == BtListErr::DUPLICATE)
        return fail("%s", LBA_T_CFG_BT_ERR_MAC_LIST_DUP);
      if (e != BtListErr::OK)
        return fail("%s", LBA_T_CFG_BT_ERR_MAC_FORMAT);
      for (const BtDeviceDesc *o : t) {  // eine MAC gehört genau einem Gerät
        if (o == d)
          continue;
        for (const BtAddr &m : macs_of(*o, v))
          for (const BtAddr &x : macs)
            if (m == x)
              return fail(LBA_T_CFG_BT_ERR_MAC_DUP, bt_addr_str(x).c_str(), o->id);
      }
      if (is_enabled(*d, v)) {
        if (macs.empty())
          return fail(LBA_T_CFG_BT_ERR_MAC_EMPTY_ON, d->id);
        if (d->kind == BtKind::CONNECT) {
          const size_t used = bt_slots_used(t, v, d->id);
          if (used + macs.size() > max_conn)
            return fail(LBA_T_CFG_BT_ERR_SLOTS, (unsigned) used, (unsigned) max_conn);
        }
      }
      return true;
    }
  }
  return true;
}

BtSelection resolve_bt_devices(const BtTable &t, const BtCfgView &v, size_t max_conn) {
  BtSelection sel;
  for (const BtDeviceDesc *d : t) {
    BtPick p;
    p.desc = d;
    p.enabled = is_enabled(*d, v);
    if (!p.enabled) {
      p.reason = BtReason::NOT_ENABLED;
    } else {
      std::vector<BtAddr> macs = macs_of(*d, v);
      if (macs.empty()) {
        p.reason = BtReason::NO_MAC;
      } else if (d->kind == BtKind::CONNECT && sel.slots_used + macs.size() > max_conn) {
        p.reason = BtReason::NO_SLOT;
      } else {
        p.active = true;
        if (d->kind == BtKind::CONNECT)
          sel.slots_used += macs.size();
        p.macs = std::move(macs);
      }
    }
    sel.picks.push_back(std::move(p));
  }
  return sel;
}

BtState bt_state(const BtDeviceDesc &d, const BtSelection &boot, const BtSelection &now) {
  const bool boot_active = boot.active(d.id);
  const BtPick *p = now.find(d.id);
  const bool now_active = p != nullptr && p->active;
  if (boot_active)
    return now_active ? BtState::ACTIVE : BtState::ACTIVE_OFF_AFTER_REBOOT;
  if (p == nullptr || !p->enabled)
    return BtState::OFF;
  if (now_active)
    return BtState::ON_AFTER_REBOOT;
  return p->reason == BtReason::NO_MAC ? BtState::NOT_STARTED_NO_MAC : BtState::NOT_STARTED_NO_SLOT;
}

std::string bt_state_text(BtState s, const BtDeviceDesc &d, size_t max_conn) {
  char b[160];
  switch (s) {
    case BtState::OFF: return LBA_T_BT_STATE_OFF;
    case BtState::ACTIVE: return LBA_T_BT_STATE_ACTIVE;
    case BtState::ACTIVE_OFF_AFTER_REBOOT: return LBA_T_BT_STATE_ACTIVE_OFF;
    case BtState::ON_AFTER_REBOOT: return LBA_T_BT_STATE_ON_REBOOT;
    case BtState::NOT_STARTED_NO_MAC: snprintf(b, sizeof(b), LBA_T_BT_STATE_NO_MAC, bt_mac_key(d.id).c_str()); return b;
    case BtState::NOT_STARTED_NO_SLOT: snprintf(b, sizeof(b), LBA_T_BT_STATE_NO_SLOT, (unsigned) max_conn); return b;
  }
  return std::string();
}

std::vector<DiscoveryMessage> build_bt_discovery(const BtTable &t, const BtSelection &sel, const AdapterDiscoveryConfig &cfg) {
  std::vector<DiscoveryMessage> out;
  if (!cfg.enabled)
    return out;
  for (const BtDeviceDesc *d : t) {
    if (d->discovery == nullptr)
      continue;
    std::vector<DiscoveryMessage> msgs;
    d->discovery(cfg, &msgs);
    const bool active = sel.active(d->id);
    for (auto &m : msgs) {
      if (!active)
        m.payload.clear();  // inaktiv: Entität in Home Assistant entfernen (leere retained Nachricht)
      out.push_back(std::move(m));
    }
  }
  return out;
}

}  // namespace lin_bus_adapter
