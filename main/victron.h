#pragma once
// BT-Device „victron“: liest die Instant-Readout-Werbepakete von bis zu 8 Victron-Geräten passiv mit (keine Verbindung).
// Konfiguration: <cfg set victron.mac <MAC> <Schlüssel>> legt an oder ersetzt den Schlüssel, ohne Schlüssel wird der Eintrag entfernt.
// Jedes Gerät behält seinen Platz 1..8, auch wenn ein anderes entfernt wird.
//   MQTT  <base>/bt/victron/<Platz>/…  (status, bus_fault, rssi und die Werte des Gerätetyps)
// Home-Assistant-Entitäten hängen vom Typ ab und werden deshalb erst gesendet, wenn das erste Paket entschlüsselt ist.
#include <array>
#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "bt_registry.h"
#include "victron_proto.h"

namespace lin_bus_adapter {

constexpr size_t kVictronSlots = kBtMaxMacs;

struct VictronEntry {
  bool used = false;
  BtAddr mac;
  std::string key;  // 32 Hex-Zeichen
};
using VictronEntries = std::array<VictronEntry, kVictronSlots>;

// Gespeicherte Form: je Platz "MAC=Schlüssel" oder leer, mit Komma getrennt, ohne leere Plätze am Ende.
bool victron_entries_parse(const std::string &raw, VictronEntries *out, std::string *err);
std::string victron_entries_format(const VictronEntries &e);
// input: "<MAC> <Schlüssel>" (anlegen/ersetzen), "<MAC>" (entfernen), "" (alles löschen).
bool victron_cfg_merge(const std::string &current, const std::string &input, std::string *out, std::string *err);
bool victron_cfg_check(const std::string &value, std::string *err);
std::string victron_cfg_show(const std::string &raw);  // ohne Schlüssel
std::string victron_mac_list(const std::string &raw);
int victron_slot_of(const std::string &raw, const BtAddr &mac);  // 1..8, 0 = nicht eingetragen

class VictronDevice : public BtDevice, public MqttDevice {
 public:
  static constexpr const char *kId = "victron";
  static constexpr const char *kName = "Victron Instant Readout";
  static constexpr const char *kVersion = "1.0";
  static constexpr long kPublishS = 10;
  static constexpr uint32_t kGapMs = 200;      // Abstand zwischen zwei Sendepaketen (MqttOut-Warteschlange und Heap schonen)
  static constexpr size_t kDiscPerStep = 4;    // Discovery-Nachrichten je Sendepaket

  void set_node(const AdapterDiscoveryConfig &cfg) {
    std::lock_guard<std::mutex> l(mu_);
    cfg_ = cfg;
  }
  void set_entries(const std::string &raw);
  void set_publish_interval_s(long s) { publish_ms_ = static_cast<uint32_t>(s < 1 ? 1 : s > 3600 ? 3600 : s) * 1000u; }

  const char *id() const override { return kId; }
  void configure(const std::vector<BtAddr> &macs, std::function<uint32_t()> now_ms) override;
  void on_advert(const BtAdvert &a) override;
  bool bus_fault() const override;
  std::vector<std::string> command_suffixes() const override { return {}; }
  void on_command(const std::string &, const std::string &) override {}
  void collect(bool full, std::vector<MqttOut> *out) override;

 private:
  struct Slot {
    VictronEntry cfg;
    uint8_t key[16] = {};
    const VicType *type = nullptr;
    uint16_t model = 0;
    std::vector<VicValue> values;
    const char *status = "no data";
    int8_t rssi = 0;
    uint32_t rev = 0, pub_rev = 0, pub_ms = 0;
    bool force = true;          // alle Werte erneut (nach dem Verbinden)
    int last_fault = -1;
    std::string signature;      // Typ und Felder, für die die Discovery gesendet wurde
    bool removals_done = false; // nicht passende Entitäten einmal je Start entfernen
    const char *pub_status = nullptr;
  };
  uint32_t now() const { return now_ ? now_() : 0; }
  void queue_discovery(size_t i);
  mutable std::mutex mu_;
  std::function<uint32_t()> now_;
  AdapterDiscoveryConfig cfg_;
  std::array<Slot, kVictronSlots> slots_;
  std::array<BtLiveness, kVictronSlots> live_;
  std::deque<MqttOut> disc_;
  uint32_t publish_ms_ = kPublishS * 1000, last_step_ms_ = 0;
  bool stepped_ = false;
  size_t next_ = 0;
};

const BtDeviceDesc &victron_descriptor();

}  // namespace lin_bus_adapter
