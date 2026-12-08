// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Slave-Devices: statische Registry, Gegenstück zu master_registry.h. Jedes Gerät bringt einen Descriptor mit, der zur Compilezeit feststeht
// (Kennung, Name, Version, LIN-Profil). Zur Laufzeit ist pro Gerät nur ein Wert veränderbar: der Schalter "dev.<id>" in der Konfiguration
// (NVS, wirkt nach Neustart, Standard aus).
//
// Unterschied zum Master: Es ist IMMER HÖCHSTENS EIN Slave-Gerät aktiv (ein Slave-Stack besitzt UART und Bustreiber). Wird ein Gerät
// eingeschaltet, schaltet der Nachher-Hook (slave_enable_after_set) das bisher eingeschaltete aus. Beim Start gewinnt, falls im NVS dennoch
// mehrere an sind, das erste der Tabelle. Ohne aktives Slave-Gerät ist der Adapter in der Slave-Rolle passiv (kein LIN-Stack).
//
// Kennungen sind je Tabelle eindeutig. Dieselbe Kennung darf in der Master- und in der Slave-Tabelle stehen, wenn es dasselbe Gerät ist (gleicher
// Anzeigename): "dev.<id>" ist ein gemeinsamer Namensraum, der Schlüssel gilt dann in beiden Rollen (CFG_BOTH, siehe add_device_cfg_key) und die
// Rolle des Adapters entscheidet, was der Schalter bedeutet (Master: CI-Master-Gerät; Slave: Slave-Gerät).
// Reine Logik ohne ESP-IDF (host-testbar); die Tabelle der echten Geräte steht in slave_devices.cpp.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "config.h"
#include "master_registry.h"

namespace lin_bus_adapter {

// Kennung: gleiche Regeln wie beim Master (1..11 Zeichen a-z, 0-9, _ ; beginnt mit einem Buchstaben; "dev.<id>" höchstens 15 Zeichen).
constexpr bool slave_id_valid(const char *id) { return master_id_valid(id); }

enum class SlaveChecksum : uint8_t { CLASSIC, ENHANCED, ENHANCED_NP };  // ENHANCED_NP: PID ohne Parität in der Prüfsumme (Truma-Master-Variante)
const char *slave_checksum_name(SlaveChecksum c);                       // "classic", "enhanced", "enhanced-np"

// Leitungsparameter, die ein Slave-Gerät fest vorgibt (Quelltext, zur Laufzeit nicht änderbar).
struct SlaveProfile {
  uint32_t baud = 9600;
  uint8_t stop_bits = 1;
  uint8_t data_bits = 8;
  SlaveChecksum checksum = SlaveChecksum::ENHANCED;
};

// Art des Slave-Geräts: TX_STACK = vollständiger Slave-Stack (besitzt UART und Bustreiber, antwortet auf dem Bus, zum Beispiel inetbox);
// RX_ONLY = reiner Empfänger: UART und Bustreiber werden nur zum Lesen betrieben (nichts wird gesendet, IO27 hochohmig), die Bytes laufen über
// den Observer (Ring, Frame-Parser) in einen Dekoder. Der Observer läuft dabei immer, unabhängig von slave.observer (das schaltet nur das Log).
// RESPONDER = Debug-Slave (dbg_slave): liest wie RX_ONLY und antwortet auf eingestellte Frame-IDs mit festen Daten (Prüfstand für die Master-Entwicklung,
// Tabelle zur Laufzeit über "slave resp ..."). Er hat KEIN festes Leitungsprofil: Baudrate, Stoppbits und Prüfsumme kommen aus slave.baud/stop/checksum
// (das Profil im Descriptor ist nur ein Platzhalter, siehe slave_line_from_cfg()).
enum class SlaveKind : uint8_t { TX_STACK, RX_ONLY, RESPONDER };

struct SlaveDeviceDesc {
  const char *id;       // z. B. "inetbox": Konfiguration (dev.<id>), MQTT-Topics (<base>/slave/<id>/...)
  const char *name;     // Anzeigename
  const char *version;  // Version des Geräte-Codes
  SlaveProfile profile;
  SlaveKind kind = SlaveKind::TX_STACK;
  // RS485-Schnittstelle (Befehl CS, rs485_device.h): feste Adresse 1..14 (0 = keine), je Tabelle eindeutig und für alle Zeit unverändert (Clients verlassen sich darauf).
  // Anders als beim Master gibt es keinen Hook: die Instanz eines Slave-Geräts entsteht in main.cpp und wird dort unter dieser Adresse angemeldet.
  uint8_t rs485_id = 0;
};

using SlaveTable = std::vector<const SlaveDeviceDesc *>;

// Die Leitung kommt aus slave.baud/slave.stop/slave.checksum statt aus dem Descriptor.
inline bool slave_line_from_cfg(const SlaveDeviceDesc &d) { return d.kind == SlaveKind::RESPONDER; }

inline std::string slave_enable_key(const std::string &id) { return "dev." + id; }

// Prüft die Tabelle (Kennungen gültig und je Tabelle eindeutig, Name/Version vorhanden, Profil plausibel) und, wenn masters angegeben ist, dass
// eine Kennung, die auch in der Master-Tabelle steht, denselben Anzeigenamen hat (dasselbe Gerät, sonst Namenskonflikt). false + err.
bool slave_table_valid(const SlaveTable &t, const MasterTable *masters, std::string *err);

// Hängt je Gerät den Schalter "dev.<id>" (BOOL, Standard aus, Neustart nötig, Slave; bei gleicher Kennung in der Master-Tabelle Master und Slave) an.
void append_slave_cfg_keys(std::vector<CfgKey> *keys, const SlaveTable &t);

// Steht die Kennung in beiden Tabellen? Dann läuft das Gerät in beiden Rollen (nur anders), und Hinweise "läuft in dieser Rolle nicht" entfallen.
bool device_id_shared(const std::string &id, const MasterTable &masters, const SlaveTable &slaves);

std::string slave_line_text(const SlaveProfile &p);  // z. B. "9600 8N2, enhanced"

// Nachher-Hook für Config::add_after_set: Wird dev.<slave> eingeschaltet, werden alle anderen Slave-Schalter im RAM ausgeschaltet.
// Rückgabe = Hinweis für die Konsole (eine Zeile je ausgeschaltetem Gerät), sonst leer. Ausschalten und fremde Schlüssel: nichts.
// slave_role = die gewählte Rolle ist Slave. Nur dann gilt die Ausschließlichkeit: In der Master-Rolle laufen keine Slave-Geräte, und weil ein
// Schalter mit gemeinsamer Kennung dort das Master-Gerät ist, dürfte das Einschalten eines Slave-Schalters ihn sonst ungewollt ausschalten.
std::string slave_enable_after_set(const SlaveTable &t, Config &cfg, const std::string &name, const std::string &normalized, bool slave_role = true);

// Hinweis für die Konsole beim Setzen von slave.baud/slave.stop/slave.checksum: Ist ein Slave-Gerät mit festem Profil eingeschaltet, gibt es die Leitung vor und diese
// Werte (nur für einen Observer ohne Slave-Gerät) wirken nicht, sie bleiben aber gespeichert (wie master.* bei aktivem Master-Gerät). Leer, wenn
// kein Slave-Gerät eingeschaltet ist, das eingeschaltete seine Leitung aus diesen Werten nimmt (RESPONDER) oder der Schlüssel ein anderer ist.
std::string slave_line_note(const SlaveTable &t, const EnabledFn &enabled, const std::string &key);

// ---- Auswahl beim Start ----
enum class SlaveReason : uint8_t { NONE, NOT_ENABLED, NOT_SLAVE, SUPERSEDED };
struct SlavePick {
  const SlaveDeviceDesc *desc = nullptr;
  bool enabled = false;
  bool active = false;
  SlaveReason reason = SlaveReason::NONE;
  std::string superseded_by;  // bei SUPERSEDED: Kennung des aktiven Geräts
};
struct SlaveSelection {
  std::vector<SlavePick> picks;  // in Tabellenreihenfolge
  const SlavePick *find(const std::string &id) const;
  bool active(const std::string &id) const;
  const SlaveDeviceDesc *active_device() const;  // das (einzige) aktive Gerät oder nullptr
  bool any_active() const { return active_device() != nullptr; }
};
// Geht die Tabelle der Reihe nach durch: das erste eingeschaltete Gerät wird aktiv, wenn der Adapter Slave ist; weitere eingeschaltete
// bekommen SUPERSEDED (kein Löschen im NVS). Gilt beim Start und als Vorhersage für den nächsten Start.
SlaveSelection resolve_slave_devices(const SlaveTable &t, const EnabledFn &enabled, bool slave_role);

// Eingeschaltete Geräte, die nicht gestartet wurden, weil ein anderes aktiv ist: "a, b" (leer = keins).
std::string slave_superseded_ids(const SlaveSelection &s);

// ---- Zustand für "slave list" ----
enum class SlaveState : uint8_t { OFF, ACTIVE, ACTIVE_OFF_AFTER_REBOOT, ON_AFTER_REBOOT, NOT_STARTED_ROLE, NOT_STARTED_SUPERSEDED, TAP_ACTIVE };
struct SlaveStateInfo {
  SlaveState state = SlaveState::OFF;
  std::string superseded_by;
  int tap_pin = -1;  // TAP_ACTIVE: GPIO des Beobachter-Eingangs
};
// enabled = RAM-Stand von dev.<id>; boot_slave = Adapter läuft seit dem Start in der Slave-Rolle; requested_slave = gewählte Rolle ist Slave;
// boot = Auswahl beim Start; now = Vorhersage für den nächsten Start aus dem RAM-Stand.
// tap_pin >= 0: das Gerät läuft in der Master-Rolle als Beobachter an diesem GPIO (gemeinsame Kennung, alde.tap_pin); das gilt vor allem anderen.
SlaveStateInfo slave_state(const SlaveDeviceDesc &d, bool enabled, bool boot_slave, bool requested_slave, const SlaveSelection &boot,
                           const SlaveSelection &now, int tap_pin = -1);
std::string slave_state_text(const SlaveStateInfo &s);

}  // namespace lin_bus_adapter
