// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "config_commands.h"

#include <cctype>
#include <cstdio>
#include "lba_text.h"

namespace lin_bus_adapter {

namespace {

std::string lower(std::string s) {
  for (auto &c : s)
    c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string show(const CfgKey &k, const std::string &v) {
  if (k.show != nullptr)
    return k.show(v);
  if (k.secret)  // Geheimnisse (z. B. Zugriffstoken) nie ausgeben: sie landen sonst in Terminal-Mitschnitten
    return v.empty() ? "\"\"" : LBA_T_CC_SECRET_SET_A + std::to_string(v.size()) + LBA_T_CC_SECRET_SET_B;
  return k.type == CfgType::STR ? "\"" + v + "\"" : v;
}

std::string range_text(const CfgKey &k) {
  char b[48];
  snprintf(b, sizeof(b), "%g..%g", k.min, k.max);
  return b;
}

const char *scope_name(uint8_t s) { return s == CFG_SLAVE ? "Slave" : (s == CFG_MASTER ? "Master" : LBA_T_CC_SCOPE_BOTH); }

// Wert aus den Argumenten ab Index 2: mehrere Wörter werden mit einem Leerzeichen verbunden (SSID mit Leerzeichen); "" bzw. ''
// steht für leer.
std::string join_value(const std::vector<std::string> &a) {
  std::string v;
  for (size_t i = 2; i < a.size(); i++)
    v += (i > 2 ? " " : "") + a[i];
  if (v == "\"\"" || v == "''")
    v.clear();
  return v;
}

std::string line(const Config &c, const CfgKey &k) {
  std::string s = std::string(k.name) + " = " + show(k, c.get(k.name));
  if (c.is_default(k.name))
    s += LBA_T_CC_DEFAULT_MARK;
  if (c.dirty(k.name))
    s += " *";
  return s;
}

// Zeile für "cfg list": Geräteschalter (dev.<id>) bekommen den Hinweis, ob es ein Master- oder Slave-Gerät ist (sonst nicht erkennbar).
std::string list_line(const Config &c, const CfgKey &k) {
  std::string s = line(c, k);
  if (std::string(k.name).compare(0, 4, "dev.") == 0) {
    if (k.tag != nullptr)
      s += k.tag;
    else if (k.scope == CFG_MASTER)
      s += LBA_T_CC_DEV_MASTER;
    else if (k.scope == CFG_SLAVE)
      s += LBA_T_CC_DEV_SLAVE;
    else if (k.scope == CFG_BOTH)
      s += LBA_T_CC_DEV_BOTH;
  }
  return s;
}

}  // namespace

void register_config_commands(Console &console, Config &config, ConfigChangedFn on_changed, std::function<bool()> safe_mode) {
  Console *con = &console;
  Config *cfg = &config;
  console.add("cfg", LBA_T_CC_HELP, [con, cfg, on_changed, safe_mode](const std::vector<std::string> &a) {
    const std::string sub = a.empty() ? "list" : lower(a[0]);
    if (sub == "list") {
      std::string out;
      for (const auto &k : cfg->keys())
        out += (out.empty() ? "" : "\n") + list_line(*cfg, k);
      out += LBA_T_CC_LIST_FOOT;
      con->print(out);
    } else if (sub == "get") {
      const CfgKey *k = a.size() == 2 ? cfg->find(a[1]) : nullptr;
      if (!k && a.size() == 2) {  // "cfg get <Gerät>": alle Schlüssel dieses Geräts
        std::string out;
        for (const auto &x : cfg->keys())
          if (std::string(x.name) == "dev." + a[1] || std::string(x.name).compare(0, a[1].size() + 1, a[1] + ".") == 0)
            out += (out.empty() ? "" : "\n") + list_line(*cfg, x);
        if (!out.empty()) {
          con->print(out);
          return;
        }
      }
      if (!k) {
        con->print(a.size() == 2 ? LBA_T_CC_UNKNOWN_KEY_A + a[1] + LBA_T_CC_UNKNOWN_KEY_B : LBA_T_CC_USAGE_GET);
        return;
      }
      std::string s = line(*cfg, *k) + "\n  " + k->help + " [" + scope_name(k->scope) + (k->reboot ? LBA_T_CC_TAKES_EFFECT_REBOOT : (k->note ? std::string(", ") + k->note : std::string(LBA_T_CC_TAKES_EFFECT_NOW))) + "]";
      if (!cfg->is_default(k->name))
        s += LBA_T_CC_DEFAULT_LABEL + show(*k, k->def);
      if (k->type == CfgType::ENUM)
        s += std::string(LBA_T_CC_ALLOWED_LABEL) + k->choices;
      else if (k->type == CfgType::INT || k->type == CfgType::FLOAT)
        s += LBA_T_CC_RANGE_LABEL + range_text(*k);
      con->print(s);
    } else if (sub == "set") {
      if (a.size() < 3) {
        con->print(LBA_T_CC_USAGE_SET);
        return;
      }
      const CfgKey *k = cfg->find(a[1]);
      if (!k) {
        con->print(LBA_T_CC_UNKNOWN_KEY_A + a[1] + LBA_T_CC_UNKNOWN_KEY_B);
        return;
      }
      std::string err, note;
      if (!cfg->set(k->name, join_value(a), &err, nullptr, &note)) {
        con->print(std::string(LBA_T_CC_INVALID_FOR) + k->name + ": " + err);
        return;
      }
      std::string s = line(*cfg, *k);
      if (cfg->dirty(k->name))
        s += LBA_T_CC_NOT_SAVED;
      if (k->reboot)
        s += LBA_T_CC_TAKES_EFFECT_REBOOT2;
      else if (k->note)
        s += std::string("\n") + k->note + ".";
      if (!note.empty())  // Hinweise der Nachher-Hooks (z. B. anderes Slave-Gerät ausgeschaltet)
        s += "\n" + note;
      if (!k->reboot && on_changed) {
        const std::string extra = on_changed(k->name);
        if (!extra.empty())
          s += "\n" + extra;
      }
      con->print(s);
    } else if (sub == "save") {
      if (!cfg->any_dirty()) {
        con->print(LBA_T_CC_NOTHING_TO_SAVE);
        return;
      }
      std::string err;
      con->print(cfg->save(&err) ? LBA_T_CC_SAVED : LBA_T_CC_ERROR + err);
    } else if (sub == "load") {
      if (!safe_mode || !safe_mode()) {
        con->print(LBA_T_CC_LOAD_ONLY_SAFE);
        return;
      }
      std::string out = LBA_T_CC_LOADED;
      for (const auto &m : cfg->load().messages)
        out += "\n" + m;
      con->print(out);
    } else if (sub == "reset") {
      if (a.size() != 2) {
        con->print(LBA_T_CC_USAGE_RESET);
        return;
      }
      std::string err;
      const bool all = lower(a[1]) == "all";
      if (!cfg->reset(all ? "" : a[1], &err)) {
        con->print(LBA_T_CC_UNKNOWN_KEY_A + a[1] + LBA_T_CC_UNKNOWN_KEY_B);
        return;
      }
      std::string s = all ? LBA_T_CC_RESET_ALL : line(*cfg, *cfg->find(a[1])) + LBA_T_CC_NOT_SAVED;
      if (on_changed) {
        for (const auto &k : cfg->keys()) {
          if ((all || a[1] == k.name) && !k.reboot) {
            const std::string extra = on_changed(k.name);
            if (!extra.empty())
              s += "\n" + extra;
          }
        }
      }
      con->print(s);
    } else {
      con->print(LBA_T_CC_USAGE_ALL);
    }
  });
}

}  // namespace lin_bus_adapter
