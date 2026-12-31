// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Laufzeit-Konfiguration (persistent in NVS), reine Logik ohne ESP-IDF (host-testbar).
//
// Prinzipien:
//  * Eine Tabelle (config_keys()) beschreibt alle Schlüssel: Typ, Standardwert, Bereich, Rolle, "braucht Neustart".
//  * "cfg set" ändert nur den Wert im RAM, erst "cfg save" schreibt ihn in den Speicher (ConfigStore).
//    Nach einem Neustart gilt wieder der gespeicherte Stand. Werte gleich dem Standard werden nicht gespeichert (gelöscht), so
//    wirken geänderte Firmware-Standardwerte nach einem Update weiter.
//  * Schema nur additiv: neue Schlüssel bekommen Standardwerte, bestehende werden nie umbenannt oder umtypisiert. Dann darf nach einem
//    OTA-Rollback auch die ältere Firmware dieselben gespeicherten Werte lesen (unbekannte Schlüssel werden ignoriert). Ein
//    inkompatibler Wunsch bekommt einen NEUEN Schlüsselnamen.
//  * Beim Laden wird jeder Wert geprüft; ein ungültiger Wert wird durch den Standardwert ersetzt (Warnung), der Start bricht nie ab.
//  * Schlüsselnamen höchstens 15 Zeichen (NVS-Grenze).
//  * Thread-sicher: Konsole (USB) und RS485 greifen aus verschiedenen Tasks zu (rekursiver Mutex, get() liefert Kopien).
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace lin_bus_adapter {

enum class CfgType : uint8_t {
  STR,    // Text; leer erlaubt, sonst Länge min..max (min/max als Zeichenzahl)
  INT,    // ganze Zahl min..max
  FLOAT,  // Kommazahl min..max
  BOOL,   // on/off (intern "1"/"0")
  ENUM,   // eines aus choices ("a|b|c"), Groß-/Kleinschreibung egal
};

enum CfgScope : uint8_t { CFG_SLAVE = 1, CFG_MASTER = 2, CFG_BOTH = 3 };

struct CfgKey {
  const char *name;
  CfgType type;
  uint8_t scope;       // CfgScope: wo der Wert wirkt (setzen ist immer erlaubt)
  const char *def;     // Standardwert als Text
  double min;          // STR: Mindestlänge (wenn nicht leer); INT/FLOAT: Minimum
  double max;          // STR: Höchstlänge; INT/FLOAT: Maximum
  const char *choices; // nur ENUM
  bool reboot;         // Änderung wirkt erst nach Neustart
  const char *help;
  bool (*check)(const std::string &value, std::string *err);  // optionale Zusatzprüfung (nach der Typprüfung), kann nullptr sein
  const char *note = nullptr;  // nur reboot == false: statt "wirkt sofort" dieser Hinweis (z. B. "gilt beim nächsten Einschalten von WLAN")
  bool secret = false;         // Wert wird in cfg list/get/set nie angezeigt (nur "gesetzt, N Zeichen"), z. B. Zugriffstoken
  const char *tag = nullptr;   // nur Geräteschalter dev.<id>: Hinweis hinter der Zeile in "cfg list" (z. B. "BT-Gerät, passiv"); nullptr = Rolle aus scope
  // optional: die Eingabe mit dem aktuellen Wert zusammenführen (z. B. einen Eintrag einer Liste anlegen oder entfernen) und eigene Anzeige
  bool (*merge)(const std::string &current, const std::string &input, std::string *out, std::string *err) = nullptr;
  std::string (*show)(const std::string &value) = nullptr;
};

// Speicher hinter der Konfiguration (NVS auf dem ESP32, Fake im Test).
class ConfigStore {
 public:
  virtual ~ConfigStore() = default;
  virtual bool read(const std::string &key, std::string *value) = 0;  // false = nicht vorhanden
  virtual bool write(const std::string &key, const std::string &value) = 0;
  virtual bool remove(const std::string &key) = 0;                    // nicht vorhanden gilt als Erfolg
};

// Alle Schlüssel der Firmware (Standardwerte aus der Kconfig, soweit vorhanden).
const std::vector<CfgKey> &config_keys();

class Config {
 public:
  static constexpr uint32_t kSchemaVersion = 1;
  static constexpr const char *kVersionKey = "_ver";

  struct LoadReport {
    int invalid = 0;               // ungültige Werte (durch Standard ersetzt)
    bool newer_schema = false;     // gespeichert von einer neueren Firmware
    std::vector<std::string> messages;
  };

  Config(const std::vector<CfgKey> &keys, ConfigStore *store);

  LoadReport load();  // setzt alle Werte aus dem Speicher (sonst Standard); verwirft nicht gespeicherte Änderungen

  const CfgKey *find(const std::string &name) const;
  const std::vector<CfgKey> &keys() const { return keys_; }

  std::string get(const std::string &name) const;  // "" bei unbekanntem Schlüssel
  std::string get_str(const std::string &name) const { return get(name); }
  long get_int(const std::string &name) const;
  double get_float(const std::string &name) const;
  bool get_bool(const std::string &name) const;

  // Prüft und setzt im RAM. err = Grund bei Misserfolg. *normalized = Wert, wie er gespeichert wird (optional).
  // *note = Hinweise der Nachher-Hooks (add_after_set), eine Zeile je Hinweis, z. B. "Slave-Gerät x ausgeschaltet" (optional, nur bei Erfolg).
  bool set(const std::string &name, const std::string &value, std::string *err, std::string *normalized = nullptr, std::string *note = nullptr);
  bool reset(const std::string &name, std::string *err);  // name leer = alle; nur RAM
  bool save(std::string *err);                            // schreibt geänderte Werte
  // Schreibt nur diesen einen Schlüssel (andere ungespeicherte Änderungen bleiben ungespeichert). Für Einstellungen, die ein anderer Weg
  // (RS485) sofort dauerhaft setzt. Ist der Wert nicht geändert, passiert nichts (true).
  bool save_key(const std::string &name, std::string *err);

  // Zusätzliche Prüfung beim Setzen (nach der Typprüfung), z. B. "WLAN einschalten nur mit SSID". false + err = abgelehnt, Wert bleibt.
  // Gilt für set(), nicht für reset()/load(). Wird mit gehaltener Sperre aufgerufen: darf get() benutzen, nicht set()/save().
  using SetGuard = std::function<bool(const std::string &name, const std::string &normalized, std::string *err)>;
  void set_guard(SetGuard g);  // ersetzt ALLE bisherigen Wächter durch diesen (nullptr: keiner)
  void add_guard(SetGuard g);  // hängt einen weiteren an; alle werden der Reihe nach gefragt, der erste, der ablehnt, entscheidet

  // Nachher-Hook: wird nach jedem erfolgreichen set() aufgerufen (Wert ist bereits gesetzt, nicht bei reset()/load()). Er darf weitere
  // Schlüssel setzen (z. B. Exklusivität: ein Gerät an, das andere aus) und gibt einen Hinweis für die Konsole zurück (leer = keiner).
  // Wird mit gehaltener Sperre aufgerufen (rekursiv): get() und set() sind erlaubt, save() nicht. Beim set() aus dem Hook laufen Wächter und
  // Hooks erneut, deshalb muss ein Hook bei Werten, die ihn nichts angehen, sofort zurückkehren.
  using AfterSetHook = std::function<std::string(const std::string &name, const std::string &normalized)>;
  void add_after_set(AfterSetHook h);
  // Nach jedem erfolgreichen reset(); name leer = alle. Wird mit gehaltener Sperre aufgerufen: darf get() benutzen, nicht set()/save().
  void add_after_reset(std::function<void(const std::string &name)> h);

  bool is_default(const std::string &name) const;
  bool dirty(const std::string &name) const;  // RAM-Wert weicht vom gespeicherten Stand ab
  bool any_dirty() const;

  // Prüfung ohne Setzen (für Tests und Konsole).
  static bool validate(const CfgKey &k, const std::string &in, std::string *normalized, std::string *err);

  // Abgeleitet: WLAN ist gewollt, wenn wifi.enable an ist UND eine SSID gesetzt ist; MQTT nur mit gewolltem WLAN und gesetzter URI.
  bool wifi_enabled() const { return get_bool("wifi.enable") && !get("wifi.ssid").empty(); }
  bool mqtt_enabled() const { return wifi_enabled() && !get("mqtt.uri").empty(); }

 private:
  std::vector<CfgKey> keys_;
  ConfigStore *store_;
  std::map<std::string, std::string> value_;  // aktueller RAM-Wert
  std::map<std::string, std::string> saved_;  // Stand im Speicher (bzw. Standard, wenn nichts gespeichert)
  std::vector<SetGuard> guards_;
  std::vector<AfterSetHook> after_set_;
  std::vector<std::function<void(const std::string &)>> after_reset_;
  mutable std::recursive_mutex mu_;
  bool dirty_nolock_(const std::string &name) const;
};

}  // namespace lin_bus_adapter
