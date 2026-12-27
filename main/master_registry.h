// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Master-Devices: statische Registry. Jedes Gerät bringt einen Descriptor mit, der zur Compilezeit feststeht (Kennung, Name, Version,
// LIN-Profil, Frame-IDs, Fabrikfunktion). Zur Laufzeit ist pro Gerät nur ein Wert veränderbar: der Schalter "dev.<id>" in der
// Konfiguration (NVS, wirkt nach Neustart). Alles Weitere (Baudrate, Heartbeat, ...) steht fest im Quelltext des Geräts.
//
// Mehrere Geräte dürfen gleichzeitig aktiv sein, wenn ihre LIN-Leitung übereinstimmt (lin::same_line) und sich ihre Frame-IDs nicht
// überschneiden. Reine Logik ohne ESP-IDF (host-testbar); die Tabelle der echten Geräte steht in master_devices.cpp.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "adapter_discovery.h"
#include "config.h"
#include "lin_master.h"
#include "lin_profile.h"
#include "master_device_mqtt.h"
#include "rs485_device.h"

namespace lin_bus_adapter {

// Kennung: 1..11 Zeichen aus a-z, 0-9, _ ; beginnt mit einem Buchstaben. Grund: Der Konfigurationsschlüssel "dev.<id>" darf höchstens
// 15 Zeichen haben (NVS-Grenze), "dev." sind 4. constexpr, damit ein static_assert beim Descriptor den Build bei einer zu langen Kennung abbricht.
constexpr size_t kMasterIdMaxLen = 11;
constexpr bool master_id_valid(const char *id) {
  if (id == nullptr || id[0] < 'a' || id[0] > 'z')
    return false;
  size_t n = 0;
  for (; id[n] != '\0'; n++) {
    const char c = id[n];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
      return false;
    if (n >= kMasterIdMaxLen)
      return false;
  }
  return n >= 1;
}

struct MasterDeviceDesc {
  const char *id;       // z. B. "dom_rc10": Konfiguration (dev.<id>), MQTT-Topics (<base>/master/<id>/...), Name des MasterDevice
  const char *name;     // Anzeigename ("Dometic RC 10")
  const char *version;  // Version des Geräte-Codes (MQTT <base>/<id>/info/version)
  lin::LinProfile profile;
  uint64_t frame_ids;   // benutzte Frame-IDs als Maske (lin::ids / lin::id_range); 60..63 (Diagnose) zählen nicht
  lin::MasterDevice *(*create)();  // legt die Instanz an (nur für aktive Geräte); name() der Instanz == id
  // Home-Assistant-Discovery des Geräts (alle Entitäten, wie sie bei aktivem Gerät aussehen). nullptr = keine Entitäten.
  void (*discovery)(const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out);
  // MQTT-Schnittstelle der Instanz (Werte veröffentlichen, Befehle annehmen) oder nullptr. Ohne RTTI: das Gerät wandelt seinen Zeiger selbst um.
  MqttDevice *(*mqtt_of)(lin::MasterDevice *dev) = nullptr;
  // RS485-Schnittstelle (Befehl CM, rs485_device.h): feste Adresse 1..14 (0 = keine) und Hook, der die Instanz als Rs485Device liefert.
  // Beides gehört zusammen (master_table_valid), die Adresse ist eindeutig und ändert sich nie (Clients verlassen sich darauf).
  uint8_t rs485_id = 0;
  Rs485Device *(*rs485_of)(lin::MasterDevice *dev) = nullptr;
};

using MasterTable = std::vector<const MasterDeviceDesc *>;
using EnabledFn = std::function<bool(const std::string &id)>;  // ist dev.<id> (RAM-Stand) an?

// Schlüssel des Geräteschalters: "dev." + Kennung. Der Schlüssel selbst ist der Schalter (BOOL ein/aus). Der Namensraum "dev." gehört den Geräten,
// ein fester Schlüssel mit diesem Präfix wäre ein Fehler (host_test/test_master.cpp prüft das gegen config_keys()). Der Funktionsname bleibt.
inline std::string master_enable_key(const std::string &id) { return "dev." + id; }

// Prüft die Tabelle (Kennungen gültig, das heißt höchstens 11 Zeichen und damit ein Schlüssel "dev.<id>" mit höchstens 15 Zeichen, eindeutig, Profil plausibel,
// RS485-Adresse 0 oder 1..14 und eindeutig, Adresse und Hook zusammen). false + err.
bool master_table_valid(const MasterTable &t, std::string *err);

// Legt den Geräteschalter key ("dev.<id>", BOOL, Standard aus, Neustart nötig) mit scope (CFG_MASTER oder CFG_SLAVE) an. Gibt es den Schlüssel
// schon (dieselbe Kennung steht in der Master- und in der Slave-Tabelle), wird er nicht doppelt angelegt, sondern sein Geltungsbereich zu CFG_BOTH
// erweitert. Die Reihenfolge der beiden append-Aufrufe ist egal; so entsteht der Scope aus den Tabellen und muss nicht je Gerät gesetzt werden.
void add_device_cfg_key(std::vector<CfgKey> *keys, const std::string &key, uint8_t scope);

// Hängt je Gerät den Schalter "dev.<id>" (BOOL, Standard aus, Neustart nötig, Master; bei gleicher Kennung in der Slave-Tabelle Master und Slave) an.
void append_master_cfg_keys(std::vector<CfgKey> *keys, const MasterTable &t);

// ---- Verträglichkeit ----
enum class PairConflict : uint8_t { NONE, LINE, FRAME_IDS };
PairConflict master_pair_conflict(const MasterDeviceDesc &a, const MasterDeviceDesc &b);
std::string master_line_text(const lin::LinProfile &p);  // z. B. "19200 8N1, enhanced, break 13.5 bit"
std::string master_ids_text(uint64_t mask);              // z. B. "0x0B 0x0C" (ohne Diagnose-IDs), leer = "-"

// Schreibwächter für "cfg set dev.<id> on": lehnt ab, wenn das Gerät mit einem anderen eingeschalteten nicht verträglich ist.
// Gilt nur für die Schlüssel der Tabelle; Ausschalten ist immer erlaubt. err = Meldung mit der Lösung (welche Geräte zuerst aus).
bool check_master_enable(const MasterTable &t, const std::string &key, const std::string &normalized, const EnabledFn &enabled,
                         std::string *err);

// ---- Auswahl beim Start ----
enum class MasterReason : uint8_t { NONE, NOT_ENABLED, NOT_MASTER, CONFLICT };
struct MasterPick {
  const MasterDeviceDesc *desc = nullptr;
  bool enabled = false;
  bool active = false;
  MasterReason reason = MasterReason::NONE;
  std::string conflict_with;  // bei CONFLICT: Kennung(en) der aktiven Geräte, mit denen es nicht verträglich ist
};
struct MasterSelection {
  std::vector<MasterPick> picks;  // in Tabellenreihenfolge
  const MasterPick *find(const std::string &id) const;
  bool active(const std::string &id) const;
  std::vector<const MasterDeviceDesc *> active_devices() const;
  bool any_active() const;
};
// Geht die Tabelle der Reihe nach durch: ein eingeschaltetes Gerät wird aktiv, wenn der Adapter Master ist und es mit den bereits
// aktiven verträglich ist (sonst Grund CONFLICT, kein Löschen im NVS). Gilt beim Start und als Vorhersage für den nächsten Start.
MasterSelection resolve_master_devices(const MasterTable &t, const EnabledFn &enabled, bool master_role);
std::string master_active_ids(const MasterSelection &s);  // "a, b" (leer, wenn keins aktiv)

// ---- Zustand für "master list" ----
enum class MasterState : uint8_t { OFF, ACTIVE, ACTIVE_OFF_AFTER_REBOOT, ON_AFTER_REBOOT, NOT_STARTED_ROLE, NOT_STARTED_CONFLICT };
struct MasterStateInfo {
  MasterState state = MasterState::OFF;
  std::string conflict_with;
};
// enabled = RAM-Stand von dev.<id>; boot_master = Adapter läuft seit dem Start als Master; requested_master = gewählte Rolle ist Master;
// boot = Auswahl beim Start (tatsächlich gestartet nur mit boot_master); now = Vorhersage für den nächsten Start aus dem RAM-Stand.
MasterStateInfo master_state(const MasterDeviceDesc &d, bool enabled, bool boot_master, bool requested_master, const MasterSelection &boot,
                             const MasterSelection &now);
std::string master_state_text(const MasterStateInfo &s);

// ---- Home Assistant ----
// Discovery aller Geräte der Tabelle: aktive Geräte mit ihren Entitäten, inaktive mit LEEREN retained Nachrichten (entfernt früher
// angelegte Entitäten, wie bei ota.mqtt). cfg.enabled == false: keine Nachrichten.
std::vector<DiscoveryMessage> build_master_discovery(const MasterTable &t, const MasterSelection &sel, const AdapterDiscoveryConfig &cfg);
// Wie build_master_discovery, gibt die Nachrichten aber einzeln an sink: höchstens ein Gerät (seine Nachrichten) liegt zugleich im Speicher, und die
// Nutzlast inaktiver Geräte ist schon leer, wenn sie ankommt.
// Höchstzahl der Entitäten eines Geräts und Zahl je Teil (bei mehr Entitäten anheben; test_govee prüft)
constexpr size_t kMasterDiscoveryMax = 20, kMasterDiscoveryPart = 2;
// Gibt je Gerät mit Discovery Erzeuger (einen je Teil) an sink: active = das Gerät läuft (seine Nachrichten haben Inhalt), sonst sind es Entfernen-Nachrichten (leere
// Nutzlast). Der Erzeuger liefert nichts, wenn cfg.enabled aus ist.
void for_each_master_discovery_group(const MasterTable &t, const MasterSelection &sel, const std::function<void(bool active, DiscoveryGen gen)> &sink);
void for_each_master_discovery(const MasterTable &t, const MasterSelection &sel, const AdapterDiscoveryConfig &cfg,
                               const std::function<void(DiscoveryMessage &&)> &sink);

}  // namespace lin_bus_adapter
