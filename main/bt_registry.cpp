// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "bt_registry.h"

#include <cstdarg>
#include <algorithm>
#include <memory>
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
    if ((d->settings != nullptr) != (d->n_settings != 0))
      return fail("settings and n_settings belong together");
    std::set<std::string> suffixes;
    for (size_t i = 0; i < d->n_settings; i++) {
      const BtSetting &s = d->settings[i];
      if (s.suffix == nullptr || *s.suffix == '\0' || s.apply == nullptr || s.help == nullptr)
        return fail("setting incomplete (suffix, apply, help)");
      if (!(s.min <= s.def && s.def <= s.max))
        return fail("setting: def must lie within min..max");
      if (std::string(d->id).size() + 1 + std::string(s.suffix).size() > 15)
        return fail("setting key longer than 15 characters (NVS limit)");
      if (std::string(s.suffix) == "mac" || !suffixes.insert(s.suffix).second)
        return fail("setting suffix duplicate or reserved (mac)");
    }
  }
  return true;
}

void append_bt_cfg_keys(std::vector<CfgKey> *keys, const BtTable &t) {
  static std::deque<std::string> names;  // deque: die Adressen bleiben beim Anhängen gültig (CfgKey::name und def zeigen hinein)
  for (const BtDeviceDesc *d : t) {
    // Hinweis hinter dem Schalter in "cfg list": ein BT-Gerät ist weder Master- noch Slave-Gerät, sondern passiv (liest Werbepakete) oder aktiv (verbindet sich)
    const char *tag = d->kind == BtKind::CONNECT ? LBA_T_CC_DEV_BT_ACTIVE : d->kind == BtKind::POLL ? LBA_T_CC_DEV_BT_POLL : LBA_T_CC_DEV_BT_PASSIVE;
    names.push_back(bt_enable_key(d->id));
    keys->push_back(CfgKey{names.back().c_str(), CfgType::BOOL, CFG_BOTH, "0", 0, 1, nullptr, true, LBA_T_CFG_H_BT_DEV_ENABLE, nullptr, nullptr, false, tag});
    names.push_back(bt_mac_key(d->id));
    keys->push_back(CfgKey{names.back().c_str(), CfgType::STR, CFG_BOTH, "", 17, kBtMaxMacs * 18.0 - 1, nullptr, true, LBA_T_CFG_H_BT_MAC, bt_mac_list_check});
    if (d->custom != nullptr) {  // eigene Form: eigene Prüfung, Zusammenführen und Anzeige
      CfgKey &k = keys->back();
      k.min = 0;
      k.max = kBtMaxMacs * 51.0;
      k.check = d->custom->cfg_check;
      k.help = d->custom->mac_help;
      k.merge = d->custom->cfg_merge;
      k.show = d->custom->cfg_show;
    }
    for (size_t i = 0; i < d->n_settings; i++) {
      const BtSetting &s = d->settings[i];
      names.push_back(bt_setting_key(d->id, s.suffix));
      const char *name = names.back().c_str();
      names.push_back(std::to_string(s.def));
      keys->push_back(CfgKey{name, CfgType::INT, CFG_BOTH, names.back().c_str(), (double) s.min, (double) s.max, nullptr, true, s.help, nullptr});
    }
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

namespace {
// Setzt *err und liefert false. Echte Variadik mit format-Attribut: der Compiler prüft Text gegen Argumente.
__attribute__((format(printf, 2, 3))) bool cfg_fail(std::string *err, const char *fmt, ...) {
  if (err != nullptr) {
    char b[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    *err = b;
  }
  return false;
}
}  // namespace

size_t bt_slots_used(const BtTable &t, const BtCfgView &v, const std::string &skip_id) {
  size_t n = 0;
  bool poll = false;
  for (const BtDeviceDesc *d : t) {
    if (d->kind == BtKind::ADVERTISE || skip_id == d->id || !is_enabled(*d, v))
      continue;
    if (d->kind == BtKind::POLL)
      poll = poll || !macs_of(*d, v).empty();
    else
      n += macs_of(*d, v).size();
  }
  return n + (poll ? 1 : 0);
}

bool check_bt_config(const BtTable &t, const std::string &key, const std::string &normalized, const BtCfgView &v, size_t max_conn, std::string *err) {
  for (const BtDeviceDesc *d : t) {
    if (key == bt_enable_key(d->id)) {
      if (normalized != "1")
        return true;  // ausschalten ist immer erlaubt
      const std::vector<BtAddr> macs = macs_of(*d, v);
      if (macs.empty())
        return cfg_fail(err, LBA_T_CFG_BT_ERR_NO_MAC, bt_mac_key(d->id).c_str());
      if (d->kind != BtKind::ADVERTISE) {
        const size_t used = bt_slots_used(t, v, d->id);
        if (used + (d->kind == BtKind::POLL ? 1 : macs.size()) > max_conn)
          return cfg_fail(err, LBA_T_CFG_BT_ERR_SLOTS, (unsigned) used, (unsigned) max_conn);
      }
      return true;
    }
    if (key == bt_mac_key(d->id)) {
      std::vector<BtAddr> macs;
      const BtListErr e = bt_addr_list_parse(d->custom != nullptr ? d->custom->mac_list(normalized) : normalized, d->max_macs, &macs);
      if (e == BtListErr::TOO_MANY)
        return cfg_fail(err, LBA_T_CFG_BT_ERR_MAC_COUNT, (unsigned) d->max_macs);
      if (e == BtListErr::DUPLICATE)
        return cfg_fail(err, "%s", LBA_T_CFG_BT_ERR_MAC_LIST_DUP);
      if (e != BtListErr::OK)
        return cfg_fail(err, "%s", LBA_T_CFG_BT_ERR_MAC_FORMAT);
      for (const BtDeviceDesc *o : t) {  // eine MAC gehört genau einem Gerät
        if (o == d)
          continue;
        for (const BtAddr &m : macs_of(*o, v))
          for (const BtAddr &x : macs)
            if (m == x)
              return cfg_fail(err, LBA_T_CFG_BT_ERR_MAC_DUP, bt_addr_str(x).c_str(), o->id);
      }
      if (is_enabled(*d, v)) {
        if (macs.empty())
          return cfg_fail(err, LBA_T_CFG_BT_ERR_MAC_EMPTY_ON, d->id, d->id);
        if (d->kind != BtKind::ADVERTISE) {
          const size_t used = bt_slots_used(t, v, d->id);
          if (used + (d->kind == BtKind::POLL ? 1 : macs.size()) > max_conn)
            return cfg_fail(err, LBA_T_CFG_BT_ERR_SLOTS, (unsigned) used, (unsigned) max_conn);
        }
      }
      return true;
    }
  }
  return true;
}

BtSelection resolve_bt_devices(const BtTable &t, const BtCfgView &v, size_t max_conn) {
  BtSelection sel;
  bool poll_slot = false;  // der gemeinsame Platz der POLL-Geräte ist schon belegt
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
      } else if ((d->kind == BtKind::CONNECT && sel.slots_used + macs.size() > max_conn) || (d->kind == BtKind::POLL && !poll_slot && sel.slots_used + 1 > max_conn)) {
        p.reason = BtReason::NO_SLOT;
      } else {
        p.active = true;
        if (d->kind == BtKind::CONNECT)
          sel.slots_used += macs.size();
        if (d->kind == BtKind::POLL && !poll_slot) {
          poll_slot = true;
          sel.slots_used++;
        }
        p.macs = std::move(macs);
        if (d->custom != nullptr && v.raw)
          p.raw = v.raw(d->id);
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

void for_each_bt_discovery_group(const BtTable &t, const BtSelection &sel, const std::function<void(bool, DiscoveryGen)> &sink) {
  for (const BtDeviceDesc *d : t) {
    const BtPick *pick = sel.find(d->id);
    const bool active = pick != nullptr && pick->active;
    if (d->custom != nullptr) {
      auto part = d->custom->discovery_part;
      const auto raw = std::make_shared<const std::string>(active ? pick->raw : std::string());  // eine Kopie für alle Teile
      for (size_t i = 0; i < d->custom->discovery_parts; i++)
        sink(active, [part, raw, i](const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out) {
          out->clear();
          if (cfg.enabled)
            part(cfg, *raw, i, out);
        });
    }
    if (d->discovery == nullptr)
      continue;
    auto fn = d->discovery;
    const auto macs = std::make_shared<const std::vector<BtAddr>>(active ? pick->macs : std::vector<BtAddr>());  // eine Kopie für alle Teile
    const size_t per_mac = d->discovery_per_mac;
    const size_t total = per_mac * d->max_macs, used = per_mac * macs->size();
    size_t first = 0;
    do {  // ohne discovery_per_mac ein Teil mit allem
      size_t count = static_cast<size_t>(-1);
      if (per_mac != 0)
        count = first < used ? std::min(kBtDiscoveryPartUsed, used - first) : std::min(kBtDiscoveryPartFree, total - first);
      sink(active, [fn, macs, first, count](const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out) {
        if (!cfg.enabled)
          return;
        AdapterDiscoveryConfig part = cfg;
        part.part_first = first;
        part.part_count = count;
        fn(part, *macs, out);
      });
      first += per_mac != 0 ? count : total;
    } while (first < total);
  }
}

void for_each_bt_discovery(const BtTable &t, const BtSelection &sel, const AdapterDiscoveryConfig &cfg, const std::function<void(DiscoveryMessage &&)> &sink) {
  if (!cfg.enabled)
    return;
  for (const BtDeviceDesc *d : t) {
    if (d->custom != nullptr) {
      const BtPick *p = sel.find(d->id);
      const bool on = p != nullptr && p->active;
      for (size_t i = 0; i < d->custom->discovery_parts; i++) {
        std::vector<DiscoveryMessage> part;
        d->custom->discovery_part(cfg, on ? p->raw : std::string(), i, &part);
        for (auto &m : part) {
          if (!on)
            m.payload.clear();
          sink(std::move(m));
        }
      }
    }
    if (d->discovery == nullptr)
      continue;
    std::vector<DiscoveryMessage> msgs;
    const BtPick *pick = sel.find(d->id);
    const bool active = pick != nullptr && pick->active;
    static const std::vector<BtAddr> kNone;
    d->discovery(cfg, active ? pick->macs : kNone, &msgs);
    for (auto &m : msgs) {
      if (!active)
        std::string().swap(m.payload);  // inaktiv: Entität in Home Assistant entfernen (leere retained Nachricht); auch die Kapazität freigeben
      sink(std::move(m));
      std::string().swap(m.topic);  // schon weitergegeben: den Rest der Gerätegruppe nicht festhalten, bis alle Nachrichten durch sind
      std::string().swap(m.payload);
    }
  }
}

std::vector<DiscoveryMessage> build_bt_discovery(const BtTable &t, const BtSelection &sel, const AdapterDiscoveryConfig &cfg) {
  std::vector<DiscoveryMessage> out;
  for_each_bt_discovery(t, sel, cfg, [&out](DiscoveryMessage &&m) { out.push_back(std::move(m)); });
  return out;
}

}  // namespace lin_bus_adapter
