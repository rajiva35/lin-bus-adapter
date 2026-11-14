#include "config_commands.h"

#include <cctype>
#include <cstdio>

namespace lin_bus_adapter {

namespace {

std::string lower(std::string s) {
  for (auto &c : s)
    c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string show(const CfgKey &k, const std::string &v) {
  if (k.secret)  // Geheimnisse (z. B. Zugriffstoken) nie ausgeben: sie landen sonst in Terminal-Mitschnitten
    return v.empty() ? "\"\"" : "<gesetzt, " + std::to_string(v.size()) + " Zeichen>";
  return k.type == CfgType::STR ? "\"" + v + "\"" : v;
}

std::string range_text(const CfgKey &k) {
  char b[48];
  snprintf(b, sizeof(b), "%g..%g", k.min, k.max);
  return b;
}

const char *scope_name(uint8_t s) { return s == CFG_SLAVE ? "Slave" : (s == CFG_MASTER ? "Master" : "beide"); }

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
    s += " (Standard)";
  if (c.dirty(k.name))
    s += " *";
  return s;
}

}  // namespace

void register_config_commands(Console &console, Config &config, ConfigChangedFn on_changed) {
  Console *con = &console;
  Config *cfg = &config;
  console.add("cfg", "cfg list|get <key>|set <key> <wert>|save|reset <key>|all", [con, cfg, on_changed](const std::vector<std::string> &a) {
    const std::string sub = a.empty() ? "list" : lower(a[0]);
    if (sub == "list") {
      std::string out;
      for (const auto &k : cfg->keys())
        out += (out.empty() ? "" : "\n") + line(*cfg, k);
      out += "\n(* = nicht gespeichert, cfg save; Details: cfg get <key>)";
      con->print(out);
    } else if (sub == "get") {
      const CfgKey *k = a.size() == 2 ? cfg->find(a[1]) : nullptr;
      if (!k) {
        con->print(a.size() == 2 ? "Unbekannter Schlüssel '" + a[1] + "' (cfg list)" : "Aufruf: cfg get <key>");
        return;
      }
      std::string s = line(*cfg, *k) + "\n  " + k->help + " [" + scope_name(k->scope) + (k->reboot ? ", wirkt nach Neustart" : (k->note ? std::string(", ") + k->note : std::string(", wirkt sofort"))) + "]";
      if (!cfg->is_default(k->name))
        s += "\n  Standard: " + show(*k, k->def);
      if (k->type == CfgType::ENUM)
        s += std::string("\n  Erlaubt: ") + k->choices;
      else if (k->type == CfgType::INT || k->type == CfgType::FLOAT)
        s += "\n  Bereich: " + range_text(*k);
      con->print(s);
    } else if (sub == "set") {
      if (a.size() < 3) {
        con->print("Aufruf: cfg set <key> <wert>  (leerer Wert: \"\")");
        return;
      }
      const CfgKey *k = cfg->find(a[1]);
      if (!k) {
        con->print("Unbekannter Schlüssel '" + a[1] + "' (cfg list)");
        return;
      }
      std::string err;
      if (!cfg->set(k->name, join_value(a), &err)) {
        con->print(std::string("Ungültig für ") + k->name + ": " + err);
        return;
      }
      std::string s = line(*cfg, *k);
      if (cfg->dirty(k->name))
        s += "\nNicht gespeichert (cfg save).";
      if (k->reboot)
        s += " Wirkt nach Neustart (reboot).";
      else if (k->note)
        s += std::string("\n") + k->note + ".";
      if (!k->reboot && on_changed) {
        const std::string extra = on_changed(k->name);
        if (!extra.empty())
          s += "\n" + extra;
      }
      con->print(s);
    } else if (sub == "save") {
      if (!cfg->any_dirty()) {
        con->print("Nichts zu speichern");
        return;
      }
      std::string err;
      con->print(cfg->save(&err) ? "Konfiguration gespeichert (überlebt Neustart und OTA-Update)" : "Fehler: " + err);
    } else if (sub == "reset") {
      if (a.size() != 2) {
        con->print("Aufruf: cfg reset <key>|all  (nur im RAM, dauerhaft mit cfg save)");
        return;
      }
      std::string err;
      const bool all = lower(a[1]) == "all";
      if (!cfg->reset(all ? "" : a[1], &err)) {
        con->print("Unbekannter Schlüssel '" + a[1] + "' (cfg list)");
        return;
      }
      std::string s = all ? "Alle Werte auf Standard (nicht gespeichert, cfg save)" : line(*cfg, *cfg->find(a[1])) + "\nNicht gespeichert (cfg save).";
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
      con->print("Aufruf: cfg list | cfg get <key> | cfg set <key> <wert> | cfg save | cfg reset <key>|all");
    }
  });
}

}  // namespace lin_bus_adapter
