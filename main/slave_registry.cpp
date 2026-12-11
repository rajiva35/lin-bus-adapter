// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "slave_registry.h"

#include <cstdio>
#include <cstring>
#include <set>

#include "lba_text.h"

namespace lin_bus_adapter {

const char *slave_checksum_name(SlaveChecksum c) {
  switch (c) {
    case SlaveChecksum::CLASSIC: return "classic";
    case SlaveChecksum::ENHANCED: return "enhanced";
    case SlaveChecksum::ENHANCED_NP: return "enhanced-np";
  }
  return "?";
}

bool slave_table_valid(const SlaveTable &t, const MasterTable *masters, std::string *err) {
  std::set<std::string> seen;
  std::set<uint8_t> seen_rs485;
  for (const SlaveDeviceDesc *d : t) {
    auto fail = [&](const std::string &m) {
      if (err)
        *err = std::string(d && d->id ? d->id : "?") + ": " + m;
      return false;
    };
    if (d == nullptr || !slave_id_valid(d->id))
      return fail("invalid id (1..11 characters a-z 0-9 _, starts with a letter)");
    if (!seen.insert(d->id).second)
      return fail("duplicate id");
    if (d->name == nullptr || *d->name == '\0' || d->version == nullptr || *d->version == '\0')
      return fail("name/version missing");
    if (masters != nullptr)
      for (const MasterDeviceDesc *m : *masters)
        if (m != nullptr && m->id != nullptr && std::strcmp(m->id, d->id) == 0 && (m->name == nullptr || std::strcmp(m->name, d->name) != 0))
          return fail("id also used by a master device with a different name");
    if (d->rs485_id > kRs485SlaveMax)
      return fail("rs485_id out of range (1..14, 0 = none)");
    if (d->rs485_id == kRs485AddrReserved)
      return fail("rs485_id 13 is reserved (0x0D = success byte)");
    if (d->rs485_id != 0 && !seen_rs485.insert(d->rs485_id).second)
      return fail("duplicate rs485_id");
    const SlaveProfile &p = d->profile;
    if (p.baud < 1200 || p.baud > 20000 || p.stop_bits < 1 || p.stop_bits > 2 || p.data_bits < 5 || p.data_bits > 8)
      return fail("LIN profile out of range");
  }
  return true;
}

void append_slave_cfg_keys(std::vector<CfgKey> *keys, const SlaveTable &t) {
  for (const SlaveDeviceDesc *d : t)
    add_device_cfg_key(keys, slave_enable_key(d->id), CFG_SLAVE);
}

bool device_id_shared(const std::string &id, const MasterTable &masters, const SlaveTable &slaves) {
  bool in_m = false, in_s = false;
  for (const MasterDeviceDesc *m : masters)
    if (m != nullptr && id == m->id)
      in_m = true;
  for (const SlaveDeviceDesc *s : slaves)
    if (s != nullptr && id == s->id)
      in_s = true;
  return in_m && in_s;
}

std::string slave_line_text(const SlaveProfile &p) {
  char b[64];
  snprintf(b, sizeof(b), LBA_T_SLAVE_LINE_FMT, (unsigned) p.baud, (unsigned) p.stop_bits, slave_checksum_name(p.checksum));
  return b;
}

std::string slave_enable_after_set(const SlaveTable &t, Config &cfg, const std::string &name, const std::string &normalized, bool slave_role) {
  if (normalized != "1" || !slave_role)
    return std::string();  // Ausschalten ändert nichts an den anderen; ohne Slave-Rolle gibt es keine Ausschließlichkeit
  const SlaveDeviceDesc *self = nullptr;
  for (const SlaveDeviceDesc *d : t)
    if (slave_enable_key(d->id) == name)
      self = d;
  if (self == nullptr)
    return std::string();  // kein Schlüssel der Slave-Registry
  std::string note;
  for (const SlaveDeviceDesc *o : t) {
    if (o == self)
      continue;
    const std::string key = slave_enable_key(o->id);
    if (!cfg.get_bool(key))
      continue;
    std::string e;
    if (!cfg.set(key, "0", &e))  // gilt für den Ausschalt-Wächter nicht (Ausschalten ist immer erlaubt); sicherheitshalber melden
      continue;
    char b[160];
    snprintf(b, sizeof(b), LBA_T_SLAVE_SWITCHED_OFF, o->id);
    note += (note.empty() ? "" : "\n") + std::string(b);
  }
  return note;
}

std::string slave_line_note(const SlaveTable &t, const EnabledFn &enabled, const std::string &key) {
  if (key != "slave.baud" && key != "slave.stop" && key != "slave.checksum")
    return std::string();
  for (const SlaveDeviceDesc *d : t) {
    if (enabled(d->id)) {  // wie resolve_slave_devices: das erste eingeschaltete Gerät
      if (slave_line_from_cfg(*d))
        return std::string();  // der Debug-Slave benutzt diese Werte selbst
      char b[255];
      snprintf(b, sizeof(b), LBA_T_SLAVE_LINE_FIXED, d->id);
      return b;
    }
  }
  return std::string();
}

const SlavePick *SlaveSelection::find(const std::string &id) const {
  for (const auto &p : picks)
    if (p.desc != nullptr && id == p.desc->id)
      return &p;
  return nullptr;
}

bool SlaveSelection::active(const std::string &id) const {
  const SlavePick *p = find(id);
  return p != nullptr && p->active;
}

const SlaveDeviceDesc *SlaveSelection::active_device() const {
  for (const auto &p : picks)
    if (p.active)
      return p.desc;
  return nullptr;
}

SlaveSelection resolve_slave_devices(const SlaveTable &t, const EnabledFn &enabled, bool slave_role) {
  SlaveSelection sel;
  const SlaveDeviceDesc *winner = nullptr;
  for (const SlaveDeviceDesc *d : t) {
    SlavePick p;
    p.desc = d;
    p.enabled = enabled(d->id);
    if (!p.enabled) {
      p.reason = SlaveReason::NOT_ENABLED;
    } else if (!slave_role) {
      p.reason = SlaveReason::NOT_SLAVE;
    } else if (winner == nullptr) {
      p.active = true;
      winner = d;
    } else {
      p.reason = SlaveReason::SUPERSEDED;
      p.superseded_by = winner->id;
    }
    sel.picks.push_back(p);
  }
  return sel;
}

std::string slave_superseded_ids(const SlaveSelection &s) {
  std::string o;
  for (const auto &p : s.picks)
    if (p.reason == SlaveReason::SUPERSEDED)
      o += (o.empty() ? "" : ", ") + std::string(p.desc->id);
  return o;
}

SlaveStateInfo slave_state(const SlaveDeviceDesc &d, bool enabled, bool boot_slave, bool requested_slave, const SlaveSelection &boot,
                           const SlaveSelection &now, int tap_pin) {
  SlaveStateInfo r;
  if (tap_pin >= 0) {
    r.state = SlaveState::TAP_ACTIVE;
    r.tap_pin = tap_pin;
    return r;
  }
  const bool started = boot_slave && boot.active(d.id);
  const bool will = now.active(d.id);
  if (started) {
    r.state = will ? SlaveState::ACTIVE : SlaveState::ACTIVE_OFF_AFTER_REBOOT;
    return r;
  }
  if (!enabled) {
    r.state = SlaveState::OFF;
    return r;
  }
  if (!requested_slave || !boot_slave) {  // Rolle Master gewählt oder der Adapter läuft als Master
    r.state = SlaveState::NOT_STARTED_ROLE;
    return r;
  }
  if (will) {
    r.state = SlaveState::ON_AFTER_REBOOT;
    return r;
  }
  r.state = SlaveState::NOT_STARTED_SUPERSEDED;
  const SlavePick *p = now.find(d.id);
  if (p != nullptr)
    r.superseded_by = p->superseded_by;
  return r;
}

std::string slave_state_text(const SlaveStateInfo &s) {
  switch (s.state) {
    case SlaveState::OFF: return LBA_T_SLAVE_STATE_OFF;
    case SlaveState::ACTIVE: return LBA_T_SLAVE_STATE_ACTIVE;
    case SlaveState::ACTIVE_OFF_AFTER_REBOOT: return LBA_T_SLAVE_STATE_ACTIVE_OFF;
    case SlaveState::ON_AFTER_REBOOT: return LBA_T_SLAVE_STATE_ON_REBOOT;
    case SlaveState::NOT_STARTED_ROLE: return LBA_T_SLAVE_STATE_NO_SLAVE;
    case SlaveState::TAP_ACTIVE: {
      char b[96];
      snprintf(b, sizeof(b), LBA_T_SLAVE_STATE_TAP, s.tap_pin);
      return b;
    }
    case SlaveState::NOT_STARTED_SUPERSEDED: {
      char b[160];
      snprintf(b, sizeof(b), LBA_T_SLAVE_STATE_SUPERSEDED, s.superseded_by.c_str());
      return b;
    }
  }
  return "?";
}

}  // namespace lin_bus_adapter
