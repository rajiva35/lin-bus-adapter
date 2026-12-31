// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Register der BT-Devices (dritte Gerätekategorie, siehe bt_device.h und docs/BT_DEVICES.md): Descriptor je Gerät, Prüfung der Tabelle, Konfigurationsschlüssel,
// Wächter für Eingaben, Auswahl der aktiven Geräte und Discovery. BT-Devices sind unabhängig von der LIN-Rolle: kein Konflikt mit Master- oder Slave-Devices,
// auch das Ein-Gerät-Gebot der Slave-Devices gilt nicht für sie, und mehrere BT-Devices laufen gleichzeitig. Es gibt nur zwei Grenzen: eine MAC gehört genau einem
// Gerät, und gleichzeitige Verbindungen (Art CONNECT) sind knapp (LBA_BT_MAX_CONN).
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "adapter_discovery.h"
#include "bt_device.h"
#include "config.h"
#include "master_device_mqtt.h"
#include "master_registry.h"
#include "rs485_device.h"
#include "slave_registry.h"

namespace lin_bus_adapter {

enum class BtKind : uint8_t {
  CONNECT,    // aktive GATT-Verbindung (belegt einen Verbindungsplatz je MAC), z. B. Truma Cooler
  ADVERTISE,  // nur passiv: wertet Werbepakete aus, keine Verbindung (kein Platz belegt), z. B. Ruuvi
  POLL,       // verbindet kurz je Messung; alle POLL-Geräte zusammen belegen einen Platz, z. B. Truma LevelControl
};

constexpr uint8_t kBtMaxMacs = 8;                     // so viele MACs trägt ein Gerät höchstens (Schlüssel <id>.mac, ein Wert mit Kommas)
constexpr uint8_t kRs485BtMax = kRs485MasterMax;      // CA und Ca haben je einen eigenen Adressraum 1..14 (ohne 13)

// Zusätzliche Einstellung eines BT-Geräts: Schlüssel <id>.<suffix> (INT, wirkt nach Neustart). Beim Start ruft main.cpp apply mit dem Wert auf, nachdem das Gerät
// angelegt und konfiguriert ist. id + 1 + suffix hat höchstens 15 Zeichen (Grenze der NVS-Schlüssel).
struct BtDevice;
struct BtSetting {
  const char *suffix;  // z. B. "interval"
  long def, min, max;
  const char *help;
  void (*apply)(BtDevice *dev, long value);
};

// Für Geräte mit eigener Konfigurationsform und typabhängiger Discovery (victron); sonst nullptr.
struct BtCustom {
  bool (*cfg_merge)(const std::string &current, const std::string &input, std::string *out, std::string *err);  // cfg set <id>.mac ...
  bool (*cfg_check)(const std::string &value, std::string *err);                                              // gespeicherte Form
  std::string (*cfg_show)(const std::string &raw);                                                            // Anzeige ohne Geheimnisse
  std::string (*mac_list)(const std::string &raw);                                                            // MACs mit Komma
  int (*slot_of)(const std::string &raw, const BtAddr &mac);                                                  // 1.., 0 = fehlt
  void (*setup)(BtDevice *dev, const std::string &raw);                                                        // nach configure()
  void (*set_discovery)(BtDevice *dev, const AdapterDiscoveryConfig &cfg);
  std::string (*list_show)(const std::string &raw, const BtDevice *dev);                                      // bt list; dev = nullptr: läuft nicht
  uint8_t discovery_parts;                                                                                    // Discovery in Teilen (Heap)
  void (*discovery_part)(const AdapterDiscoveryConfig &cfg, const std::string &raw, size_t part, std::vector<DiscoveryMessage> *out);
  const char *mac_help;                                                                                        // Hilfetext zu <id>.mac
};

struct BtDeviceDesc {
  const char *id;       // z. B. "cooler_c44": Konfiguration (dev.<id>, <id>.mac), MQTT-Topics (<base>/bt/<id>/...), 1..11 Zeichen (master_id_valid)
  const char *name;     // Anzeigename
  const char *version;  // Version des Geräte-Codes
  BtKind kind;
  uint8_t max_macs;     // 1..kBtMaxMacs: so viele Geräte (MACs) bedient dieses Gerät
  // RS485: feste Adresse 1..14 (0 = keine) und Hook, der die Instanz als Rs485Device liefert. writable == true: Befehl CA (Gerät nimmt Kommandos an),
  // false: Befehl Ca (nur Daten). Die Adresse ist je Befehl eindeutig und ändert sich nie (Clients verlassen sich darauf).
  uint8_t rs485_id;
  bool writable;
  BtDevice *(*create)();
  // Discovery-Nachrichten des Geräts. macs = die MACs, mit denen das Gerät läuft (leer, wenn es nicht läuft): Geräte mit mehreren Tags legen je MAC Entitäten an und
  // entfernen die der nicht belegten Plätze (leere Nachricht). nullptr = keine Entitäten.
  void (*discovery)(const AdapterDiscoveryConfig &cfg, const std::vector<BtAddr> &macs, std::vector<DiscoveryMessage> *out);
  MqttDevice *(*mqtt_of)(BtDevice *dev) = nullptr;
  Rs485Device *(*rs485_of)(BtDevice *dev) = nullptr;
  uint8_t discovery_per_mac = 0;  // > 0: discovery() liefert je Platz so viele Nachrichten und beachtet AdapterDiscoveryConfig::in_part
  bool active_scan = false;  // braucht Scan-Antworten (govee): der Adapter sendet dann Scan-Anfragen, solange das Gerät läuft
  const BtSetting *settings = nullptr;  // optionale Einstellungen (Feld mit n_settings Einträgen)
  size_t n_settings = 0;
  const BtCustom *custom = nullptr;
  // Discovery-Einstellungen für Geräte, die eine Entität erst zur Laufzeit anmelden (freshjet); nullptr = nicht nötig
  void (*set_discovery)(BtDevice *dev, const AdapterDiscoveryConfig &cfg) = nullptr;
};

using BtTable = std::vector<const BtDeviceDesc *>;

// Schlüssel: "dev.<id>" (Schalter, BOOL) und "<id>.mac" (Text: eine MAC oder mehrere mit Komma). "<id>.mac" hat höchstens 15 Zeichen, weil die Kennung höchstens 11 hat.
inline std::string bt_enable_key(const std::string &id) { return "dev." + id; }
inline std::string bt_mac_key(const std::string &id) { return id + ".mac"; }
inline std::string bt_setting_key(const std::string &id, const char *suffix) { return id + "." + suffix; }

// Stand der Konfiguration (RAM), den Wächter und Auswahl brauchen.
struct BtCfgView {
  std::function<bool(const std::string &id)> enabled;       // dev.<id> an?
  std::function<std::string(const std::string &id)> macs;   // <id>.mac (Rohtext)
  std::function<long(const std::string &key)> number;       // Wert einer INT-Einstellung (<id>.<suffix>); nicht gesetzt = Standardwert
  std::function<std::string(const std::string &id)> raw;  // nur Geräte mit custom: gespeicherter Wert von <id>.mac (macs liefert dann nur die MACs)
};

// Prüft die Tabelle: Kennungen gültig (master_id_valid) und über Master-, Slave- und BT-Tabelle hinweg eindeutig, Name/Version/create vorhanden, max_macs 1..8,
// RS485-Adresse 0 oder 1..14 ohne 13, je Befehl (CA/Ca) eindeutig, Adresse und Hook zusammen. masters/slaves dürfen nullptr sein. false + err (Englisch, Entwicklerfehler).
bool bt_table_valid(const BtTable &t, const MasterTable *masters, const SlaveTable *slaves, std::string *err);

// Hängt die Schlüssel an: je Gerät dev.<id> und <id>.mac (Scope beider: CFG_BOTH, wirken nach Neustart).
void append_bt_cfg_keys(std::vector<CfgKey> *keys, const BtTable &t);

// Zusatzprüfung des Werts von <id>.mac im Konfigurationsschema (Format und höchstens kBtMaxMacs, Meldung in Landessprache).
bool bt_mac_list_check(const std::string &value, std::string *err);

// Wie viele Verbindungsplätze die eingeschalteten CONNECT-Geräte mit gültiger MAC-Liste belegen (je MAC einen), ohne das Gerät skip_id.
size_t bt_slots_used(const BtTable &t, const BtCfgView &v, const std::string &skip_id = std::string());

// Wächter für Config::add_guard: lehnt ab (false, err gesetzt),
//   * dev.<id> = an ohne gültige MAC-Liste (zuerst <id>.mac setzen), oder bei einem CONNECT-Gerät, wenn die Verbindungsplätze nicht reichen (max_conn),
//   * <id>.mac mit ungültigem Format, mehr MACs als max_macs, derselben MAC zweimal, einer MAC, die schon ein anderes BT-Gerät hat, leer bei eingeschaltetem
//     Gerät, oder wenn bei einem eingeschalteten CONNECT-Gerät die Plätze nicht reichen.
// Alle anderen Schlüssel: true. normalized: bei dev.<id> "1"/"0", bei <id>.mac der Text.
bool check_bt_config(const BtTable &t, const std::string &key, const std::string &normalized, const BtCfgView &v, size_t max_conn, std::string *err);

enum class BtReason : uint8_t { NONE, NOT_ENABLED, NO_MAC, NO_SLOT };

struct BtPick {
  const BtDeviceDesc *desc = nullptr;
  bool enabled = false;
  bool active = false;
  BtReason reason = BtReason::NONE;  // wenn nicht aktiv: warum
  std::vector<BtAddr> macs;          // wenn aktiv
  std::string raw;                   // nur custom: gespeicherte Konfiguration beim Start
};

struct BtSelection {
  std::vector<BtPick> picks;  // in Reihenfolge der Tabelle
  size_t slots_used = 0;
  const BtPick *find(const std::string &id) const {
    for (const BtPick &p : picks)
      if (id == p.desc->id)
        return &p;
    return nullptr;
  }
  bool active(const std::string &id) const {
    const BtPick *p = find(id);
    return p != nullptr && p->active;
  }
  size_t active_count() const {
    size_t n = 0;
    for (const BtPick &p : picks)
      n += p.active ? 1 : 0;
    return n;
  }
};

// Welche Geräte laufen? Eingeschaltet und gültige MAC-Liste (sonst NO_MAC); CONNECT-Geräte nur, solange die Verbindungsplätze reichen (sonst NO_SLOT, in
// Reihenfolge der Tabelle). Unabhängig von der LIN-Rolle.
BtSelection resolve_bt_devices(const BtTable &t, const BtCfgView &v, size_t max_conn);

enum class BtState : uint8_t { OFF, ACTIVE, ACTIVE_OFF_AFTER_REBOOT, ON_AFTER_REBOOT, NOT_STARTED_NO_MAC, NOT_STARTED_NO_SLOT };

// Zustand eines Geräts für bt list: boot = Auswahl beim Start (was läuft), now = Auswahl aus dem aktuellen RAM-Stand (was nach einem Neustart liefe).
BtState bt_state(const BtDeviceDesc &d, const BtSelection &boot, const BtSelection &now);
std::string bt_state_text(BtState s, const BtDeviceDesc &d, size_t max_conn);

// Nachrichten je Teil: mit Inhalt (rund 1 KB je Nachricht) bzw. für freie Plätze (nur Topics)
constexpr size_t kBtDiscoveryPartUsed = 2, kBtDiscoveryPartFree = 10;

// Discovery-Nachrichten (aktive mit Entitäten, inaktive leer = in Home Assistant entfernen). cfg.enabled == false: keine.
std::vector<DiscoveryMessage> build_bt_discovery(const BtTable &t, const BtSelection &sel, const AdapterDiscoveryConfig &cfg);
// Wie build_bt_discovery, gibt die Nachrichten aber einzeln an sink (siehe for_each_master_discovery).
// Wie for_each_master_discovery_group für BT-Devices (aktive Geräte mit ihren MAC-Adressen).
void for_each_bt_discovery_group(const BtTable &t, const BtSelection &sel, const std::function<void(bool active, DiscoveryGen gen)> &sink);
void for_each_bt_discovery(const BtTable &t, const BtSelection &sel, const AdapterDiscoveryConfig &cfg, const std::function<void(DiscoveryMessage &&)> &sink);

}  // namespace lin_bus_adapter
