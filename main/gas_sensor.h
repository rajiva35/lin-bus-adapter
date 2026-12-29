// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// BT-Devices der Gasfüllstandssensoren „mopeka“, „mopeka_std“ und „senso4s“: je bis zu 8 Sensoren, passiv (keine Verbindung).
// Konfiguration je Platz: <cfg set <id>.mac <MAC> [Flasche]>, <MAC> off entfernt; jeder Sensor behält seinen Platz 1..8.
//   MQTT  <base>/bt/<id>/<Platz>/…     RS485  Ca, je Gerätetyp eine Adresse (docs/BT_GAS.md)
#include <array>
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#include "bt_registry.h"
#include "gas_proto.h"

namespace lin_bus_adapter {

constexpr size_t kGasSlots = kBtMaxMacs;

// Unveränderliche Beschreibung eines Gerätetyps
struct GasType {
  const char *id, *name, *ha_name, *manufacturer;
  uint8_t rs485_id;
  bool (*decode)(const std::vector<uint8_t> &, const BtAddr &, long, GasReading *);
  bool height;                // Höhenmessung (Mopeka): Flaschenangabe bestimmt leer/voll; Temperatur und Qualität vorhanden
  const char *default_bottle;  // bei "<MAC>" ohne Angabe; "" = keine
  const char *cfg_error;       // Meldung bei falscher Form
  bool tank = false;           // DIMES: Angabe je Platz ist der Tanktyp
  bool linked = false;         // LevelControl: Werte über eine Verbindung; Temperatur, Qualität und Restinhalt vom Sensor
};
extern const GasType kGasMopeka, kGasMopekaStd, kGasSenso4s, kGasDimes, kGasTrumaLc;
BtDeviceDesc gas_truma_lc_base_desc(const BtSetting *settings, size_t n, const char *mac_help);

// Flaschenangabe: "6kg"/"11kg"/"14kg" oder (Mopeka) "<leer>-<voll>" in mm; ohne Höhenmessung "<1..50>kg" oder leer.
struct GasBottle {
  int mass_kg = 0;             // 0 = unbekannt
  int empty_mm = 0, full_mm = 0;
  DimesTank tank = DimesTank::CAMPING_CYLINDER;
};
bool gas_bottle_parse(const GasType &t, const std::string &s, GasBottle *out);

struct GasEntry {
  bool used = false;
  BtAddr mac;
  std::string bottle;
};
using GasEntries = std::array<GasEntry, kGasSlots>;

// Gespeicherte Form: je Platz "MAC=Flasche" oder leer, mit Komma getrennt, ohne leere Plätze am Ende.
bool gas_entries_parse(const GasType &t, const std::string &raw, GasEntries *out, std::string *err);
// input: "<MAC>" (anlegen), "<MAC> <Flasche>" (anlegen/ändern), "<MAC> off" (entfernen), "" (alles löschen)
bool gas_cfg_merge(const GasType &t, const std::string &current, const std::string &input, std::string *out, std::string *err);

class GasDevice : public BtDevice, public Rs485Device, public MqttDevice {
 public:
  static constexpr const char *kVersion = "1.0";
  static constexpr uint32_t kPublishMs = 10000;
  static constexpr uint32_t kStaleMs = 30u * 60u * 1000u;  // ohne Paket so lange: Busfehler

  explicit GasDevice(const GasType &t) : type_(t) {}
  void set_entries(const std::string &raw);
  void set_publish_interval_s(long s) { publish_ms_ = static_cast<uint32_t>(s < 1 ? 1 : s > 3600 ? 3600 : s) * 1000u; }
  void set_propane(long pct) { propane_ = pct; }
  void set_europe(bool on) { europe_ = on; }

  // RS485 (Ca): Funktion = 0x10 + Platz*16 + Feld (docs/BT_GAS.md)
  static constexpr uint8_t kFnBase = 0x10, kFnPerSlot = 16;
  enum Field : uint8_t { F_ALL = 0, F_LEVEL, F_MASS, F_BATT, F_TEMP, F_RSSI, F_AGE, F_STATUS, F_QUALITY, F_HEIGHT, F_RAW, kFieldCount };
  bool rs485_online() const override;
  bool rs485_bus_fault() const override { return bus_fault(); }
  uint8_t rs485_write_state() const override { return 0; }
  uint8_t rs485_read(uint8_t, uint16_t *) override { return rs485_dev::UNKNOWN_FUNCTION; }
  uint8_t rs485_write(uint8_t fn, uint8_t) override { return fn >= kFnBase ? rs485_dev::BAD_PARAM : rs485_dev::UNKNOWN_FUNCTION; }
  uint8_t rs485_read_bytes(uint8_t fn, std::vector<uint8_t> *out) override;

  const char *id() const override { return type_.id; }
  void configure(const std::vector<BtAddr> &, std::function<uint32_t()> now_ms) override;  // die Einträge kommen über set_entries
  void on_advert(const BtAdvert &a) override;
  bool bus_fault() const override;
  std::vector<std::string> command_suffixes() const override { return {}; }
  void on_command(const std::string &, const std::string &) override {}
  void collect(bool full, std::vector<MqttOut> *out) override;

 protected:
  // Für TrumaLcDevice (Werte über eine Verbindung)
  int slot_of_mac(const BtAddr &mac) const;
  void set_rssi(size_t slot, int8_t rssi);
  void store(size_t slot, GasReading r);  // neuer Messwert: Lebenszeichen und Veröffentlichung
  void set_stale_ms(uint32_t ms);
  uint32_t clock() const { return now(); }
  long slot_mass_dg(size_t slot) const;  // Restinhalt wie veröffentlicht, -1 = unbekannt

 private:
  struct Slot {
    GasEntry cfg;
    GasBottle bottle;
    GasReading rec;              // letztes Paket; Füllstand und Höhe bleiben bei Paketen ohne Messwert stehen
    bool valid = false;
    int8_t rssi = 0;
    uint32_t seen_ms = 0, rev = 0, pub_rev = 0, pub_ms = 0;
    bool pub_any = false;
    int last_fault = -1;
    bool force = false;  // nach dem Verbinden: unabhängig von Zähler und Intervall senden
  };
  size_t next_ = 0;  // Platz, mit dem die nächste Ausgabe beginnt (reihum)
  uint32_t now() const { return now_ ? now_() : 0; }
  static long mass_dg(const Slot &s);  // Restinhalt in 0,1 kg, -1 = unbekannt

  const GasType &type_;
  mutable std::mutex mu_;
  std::function<uint32_t()> now_;
  std::array<Slot, kGasSlots> slots_;
  std::array<BtLiveness, kGasSlots> live_;
  uint32_t publish_ms_ = kPublishMs;
  uint32_t stale_ms_ = kStaleMs;
  long propane_ = 100;
  bool europe_ = true;
};

const BtDeviceDesc &dimes_descriptor();
const BtDeviceDesc &mopeka_descriptor();
const BtDeviceDesc &mopeka_std_descriptor();
const BtDeviceDesc &senso4s_descriptor();

}  // namespace lin_bus_adapter
