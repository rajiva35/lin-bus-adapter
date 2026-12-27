// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "master_registry.h"

#include <cstdio>
#include <cstring>
#include <deque>
#include <set>

#include "lba_text.h"

namespace lin_bus_adapter {

namespace {

std::string join(const std::vector<std::string> &v, const char *sep) {
  std::string o;
  for (size_t i = 0; i < v.size(); i++)
    o += (i ? sep : "") + v[i];
  return o;
}

}  // namespace

bool master_table_valid(const MasterTable &t, std::string *err) {
  std::set<std::string> seen;
  std::set<uint8_t> seen_rs485;
  for (const MasterDeviceDesc *d : t) {
    auto fail = [&](const std::string &m) {
      if (err)
        *err = std::string(d && d->id ? d->id : "?") + ": " + m;
      return false;
    };
    if (d == nullptr || !master_id_valid(d->id))
      return fail("invalid id (1..11 characters a-z 0-9 _, starts with a letter)");
    if (!seen.insert(d->id).second)
      return fail("duplicate id");
    if (d->name == nullptr || *d->name == '\0' || d->version == nullptr || *d->version == '\0')
      return fail("name/version missing");
    if (d->create == nullptr)
      return fail("create missing");
    if (d->rs485_id > kRs485MasterMax)
      return fail("rs485_id out of range (1..14, 0 = none)");
    if (d->rs485_id == kRs485AddrReserved)
      return fail("rs485_id 13 is reserved (0x0D = success byte)");
    if ((d->rs485_id != 0) != (d->rs485_of != nullptr))
      return fail("rs485_id and rs485_of belong together");
    if (d->rs485_id != 0 && !seen_rs485.insert(d->rs485_id).second)
      return fail("duplicate rs485_id");
    const lin::LinProfile &p = d->profile;
    if (p.baud < 1200 || p.baud > 20000 || p.stop_bits < 1 || p.stop_bits > 2 || p.checksum == lin::Checksum::AUTO ||
        p.break_bits_x10 < 100 || p.break_bits_x10 > 300 || p.delimiter_extra_us > 2000)
      return fail("LIN profile out of range");
  }
  return true;
}

void add_device_cfg_key(std::vector<CfgKey> *keys, const std::string &key, uint8_t scope) {
  static std::deque<std::string> names;  // deque: die Adressen bleiben beim Anhängen gültig (CfgKey::name zeigt hinein)
  for (CfgKey &k : *keys) {
    if (key == k.name) {  // gleiche Kennung in beiden Tabellen: ein Schlüssel für beide Rollen
      k.scope = (uint8_t) (k.scope | scope);
      if (k.scope == CFG_BOTH)
        k.help = LBA_T_CFG_H_BOTH_DEV_ENABLE;
      return;
    }
  }
  names.push_back(key);
  const char *help = scope == CFG_SLAVE ? LBA_T_CFG_H_SLAVE_DEV_ENABLE : scope == CFG_MASTER ? LBA_T_CFG_H_MASTER_DEV_ENABLE : LBA_T_CFG_H_BOTH_DEV_ENABLE;
  keys->push_back(CfgKey{names.back().c_str(), CfgType::BOOL, scope, "0", 0, 1, nullptr, true, help, nullptr});
}

void append_master_cfg_keys(std::vector<CfgKey> *keys, const MasterTable &t) {
  for (const MasterDeviceDesc *d : t)
    add_device_cfg_key(keys, master_enable_key(d->id), CFG_MASTER);
}

PairConflict master_pair_conflict(const MasterDeviceDesc &a, const MasterDeviceDesc &b) {
  if (!lin::same_line(a.profile, b.profile))
    return PairConflict::LINE;
  if (lin::id_overlap(a.frame_ids, b.frame_ids) != 0)
    return PairConflict::FRAME_IDS;
  return PairConflict::NONE;
}

std::string master_line_text(const lin::LinProfile &p) {
  char b[96];
  snprintf(b, sizeof(b), LBA_T_MASTER_LINE_FMT, (unsigned) p.baud, (unsigned) p.stop_bits, lin::checksum_name(p.checksum),
           p.break_bits_x10 / 10.0);
  std::string s = b;
  if (p.delimiter_extra_us > 0) {
    snprintf(b, sizeof(b), LBA_T_MASTER_LINE_DELIM, (unsigned) p.delimiter_extra_us);
    s += b;
  }
  return s;
}

std::string master_ids_text(uint64_t mask) {
  std::string s;
  for (unsigned i = 0; i < 60; i++) {
    if (mask & (1ull << i)) {
      char b[8];
      snprintf(b, sizeof(b), "0x%02X", i);
      s += (s.empty() ? "" : " ") + std::string(b);
    }
  }
  return s.empty() ? "-" : s;
}

bool check_master_enable(const MasterTable &t, const std::string &key, const std::string &normalized, const EnabledFn &enabled,
                         std::string *err) {
  if (normalized != "1")
    return true;  // Ausschalten ist immer erlaubt
  const MasterDeviceDesc *self = nullptr;
  for (const MasterDeviceDesc *d : t)
    if (master_enable_key(d->id) == key)
      self = d;
  if (self == nullptr)
    return true;  // kein Schlüssel der Registry
  std::vector<std::string> conflicts;
  for (const MasterDeviceDesc *o : t) {
    if (o == self || !enabled(o->id))
      continue;
    char b[160];
    switch (master_pair_conflict(*self, *o)) {
      case PairConflict::LINE:
        snprintf(b, sizeof(b), LBA_T_MASTER_CONFLICT_LINE, o->id, master_line_text(o->profile).c_str());
        conflicts.push_back(b);
        break;
      case PairConflict::FRAME_IDS:
        snprintf(b, sizeof(b), LBA_T_MASTER_CONFLICT_IDS, o->id,
                 master_ids_text(lin::id_overlap(self->frame_ids, o->frame_ids)).c_str());
        conflicts.push_back(b);
        break;
      case PairConflict::NONE:
        break;
    }
  }
  if (conflicts.empty())
    return true;
  if (err) {
    char b[400];
    snprintf(b, sizeof(b), LBA_T_MASTER_REFUSE_ENABLE, self->id, master_line_text(self->profile).c_str(), join(conflicts, ", ").c_str());
    *err = b;
  }
  return false;
}

const MasterPick *MasterSelection::find(const std::string &id) const {
  for (const auto &p : picks)
    if (p.desc != nullptr && id == p.desc->id)
      return &p;
  return nullptr;
}

bool MasterSelection::active(const std::string &id) const {
  const MasterPick *p = find(id);
  return p != nullptr && p->active;
}

std::vector<const MasterDeviceDesc *> MasterSelection::active_devices() const {
  std::vector<const MasterDeviceDesc *> v;
  for (const auto &p : picks)
    if (p.active)
      v.push_back(p.desc);
  return v;
}

bool MasterSelection::any_active() const {
  for (const auto &p : picks)
    if (p.active)
      return true;
  return false;
}

MasterSelection resolve_master_devices(const MasterTable &t, const EnabledFn &enabled, bool master_role) {
  MasterSelection sel;
  std::vector<const MasterDeviceDesc *> active;
  for (const MasterDeviceDesc *d : t) {
    MasterPick p;
    p.desc = d;
    p.enabled = enabled(d->id);
    if (!p.enabled) {
      p.reason = MasterReason::NOT_ENABLED;
    } else if (!master_role) {
      p.reason = MasterReason::NOT_MASTER;
    } else {
      std::vector<std::string> with;
      for (const MasterDeviceDesc *a : active)
        if (master_pair_conflict(*d, *a) != PairConflict::NONE)
          with.push_back(a->id);
      if (with.empty()) {
        p.active = true;
        active.push_back(d);
      } else {
        p.reason = MasterReason::CONFLICT;
        p.conflict_with = join(with, ", ");
      }
    }
    sel.picks.push_back(p);
  }
  return sel;
}

std::string master_active_ids(const MasterSelection &s) {
  std::vector<std::string> ids;
  for (const auto &p : s.picks)
    if (p.active)
      ids.push_back(p.desc->id);
  return join(ids, ", ");
}

MasterStateInfo master_state(const MasterDeviceDesc &d, bool enabled, bool boot_master, bool requested_master, const MasterSelection &boot,
                             const MasterSelection &now) {
  MasterStateInfo r;
  const bool started = boot_master && boot.active(d.id);
  const bool will = now.active(d.id);
  if (started) {
    r.state = will ? MasterState::ACTIVE : MasterState::ACTIVE_OFF_AFTER_REBOOT;
    return r;
  }
  if (!enabled) {
    r.state = MasterState::OFF;
    return r;
  }
  if (!requested_master || !boot_master) {  // Rolle Slave gewählt oder der Master wurde beim Start abgelehnt (Bus-Prüfung)
    r.state = MasterState::NOT_STARTED_ROLE;
    return r;
  }
  if (will) {
    r.state = MasterState::ON_AFTER_REBOOT;
    return r;
  }
  r.state = MasterState::NOT_STARTED_CONFLICT;
  const MasterPick *p = now.find(d.id);
  if (p != nullptr)
    r.conflict_with = p->conflict_with;
  return r;
}

std::string master_state_text(const MasterStateInfo &s) {
  switch (s.state) {
    case MasterState::OFF: return LBA_T_MASTER_STATE_OFF;
    case MasterState::ACTIVE: return LBA_T_MASTER_STATE_ACTIVE;
    case MasterState::ACTIVE_OFF_AFTER_REBOOT: return LBA_T_MASTER_STATE_ACTIVE_OFF;
    case MasterState::ON_AFTER_REBOOT: return LBA_T_MASTER_STATE_ON_REBOOT;
    case MasterState::NOT_STARTED_ROLE: return LBA_T_MASTER_STATE_NO_MASTER;
    case MasterState::NOT_STARTED_CONFLICT: {
      char b[160];
      snprintf(b, sizeof(b), LBA_T_MASTER_STATE_CONFLICT, s.conflict_with.c_str());
      return b;
    }
  }
  return "?";
}

void for_each_master_discovery_group(const MasterTable &t, const MasterSelection &sel, const std::function<void(bool, DiscoveryGen)> &sink) {
  for (const MasterDeviceDesc *d : t) {
    if (d->discovery == nullptr)
      continue;
    auto fn = d->discovery;
    for (size_t first = 0; first < kMasterDiscoveryMax; first += kMasterDiscoveryPart)  // in Teilen: weniger RAM beim Senden
      sink(sel.active(d->id), [fn, first](const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out) {
        if (!cfg.enabled)
          return;
        AdapterDiscoveryConfig part = cfg;
        part.part_first = first;
        part.part_count = kMasterDiscoveryPart;
        fn(part, out);
      });
  }
}

void for_each_master_discovery(const MasterTable &t, const MasterSelection &sel, const AdapterDiscoveryConfig &cfg,
                               const std::function<void(DiscoveryMessage &&)> &sink) {
  if (!cfg.enabled)
    return;
  for (const MasterDeviceDesc *d : t) {
    if (d->discovery == nullptr)
      continue;
    std::vector<DiscoveryMessage> msgs;
    d->discovery(cfg, &msgs);
    const bool active = sel.active(d->id);
    for (auto &m : msgs) {
      if (!active)
        std::string().swap(m.payload);  // inaktiv: Entität in Home Assistant entfernen (leere retained Nachricht); auch die Kapazität freigeben
      sink(std::move(m));
      std::string().swap(m.topic);  // schon weitergegeben: den Rest der Gerätegruppe nicht festhalten, bis alle Nachrichten durch sind
      std::string().swap(m.payload);
    }
  }
}

std::vector<DiscoveryMessage> build_master_discovery(const MasterTable &t, const MasterSelection &sel, const AdapterDiscoveryConfig &cfg) {
  std::vector<DiscoveryMessage> out;
  for_each_master_discovery(t, sel, cfg, [&out](DiscoveryMessage &&m) { out.push_back(std::move(m)); });
  return out;
}

}  // namespace lin_bus_adapter
