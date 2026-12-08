// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Alde, interner 9600-Baud-Bus als reiner Empfänger (Slave-Device der Art RX_ONLY): macht aus den dekodierten Werten (alde_bus.h) die MQTT-Schnittstelle
// unter <base>/slave/<id>/ und die Home-Assistant-Entitäten. Kein Zustand außer den letzten Werten; der Bus wird nie beschrieben.
//   <base>/slave/<id>/state          retained JSON mit allen bisher empfangenen Werten (Schlüssel = alde_bus::field_key), höchstens einmal je Sekunde
//   <base>/slave/<id>/availability   retained online/offline: online, solange gültige Frames eintreffen (offline nach kStaleMs ohne Frame)
//   <base>/slave/<id>/lin/bus_fault  ON/OFF (Busfehler des Beobachters, veröffentlicht von MasterMqtt über die Funktion aus bus_fault()): ON, wenn kStaleMs lang
//                                    kein gültiger Frame kam, gerechnet ab dem Start, solange noch keiner kam. Die Entität (Diagnose) gibt es von Anfang an.
// Eine Entität erscheint in Home Assistant erst, wenn ihr Wert zum ersten Mal empfangen wurde (nicht vorher, und nie für Felder, die das Modell nicht liefert).
// Alles läuft in der Main-Loop: on_frame (Frame-Sink des Observers) und collect (MasterMqtt::loop) sind nicht nebenläufig.
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "adapter_discovery.h"
#include "alde_bus.h"
#include "master_device_mqtt.h"
#include "rs485_device.h"

namespace lin_bus_adapter {

// RS485 (Befehl CS, Adressen 2 = alde_3020, 3 = alde_3030p): nur lesen. Funktion 0x10 + Feldnummer (alde_bus.h) liefert den letzten Wert des Feldes, 0x1F die Gültigkeitsmaske
// (Bit n = Feld n hat einen Wert). Ein Feld, das das Modell nicht liefert: Funktion unbekannt; ohne Wert oder bei stillem Bus (alive() false): OFFLINE.
// Threads: on_frame/collect laufen in der Main-Loop, die Rs485Device-Methoden im RS485-Task; der Zustand liegt hinter mu_.
class AldeBusDevice : public MqttDevice, public Rs485Device {
 public:
  static constexpr uint32_t kStaleMs = 30000;      // der Bus gilt als still, wenn so lange kein gültiger Frame kam (der Plan wiederholt sich alle 388 ms)
  static constexpr uint32_t kMinPublishMs = 1000;  // Mindestabstand zweier Zustandsnachrichten
  using NowFn = std::function<uint32_t()>;         // Millisekunden, darf überlaufen

  AldeBusDevice(const AdapterDiscoveryConfig &cfg, const std::string &id, const std::string &name, const std::string &version, alde::Variant variant, NowFn now);

  // Frame-Sink des Observers: ein gültiger Frame (andere Status werden ignoriert). Hält den Bus "lebendig", auch wenn der Frame nichts liefert.
  void on_frame(const lin::ObservedFrame &f);

  std::vector<std::string> command_suffixes() const override { return {}; }  // nur lesen
  void on_command(const std::string &, const std::string &) override {}
  void collect(bool full, std::vector<MqttOut> *out) override;

  bool has(alde_bus::Field f) const;
  int32_t value(alde_bus::Field f) const;
  bool alive() const;  // zuletzt vor weniger als kStaleMs ein gültiger Frame (Zeit aus NowFn)
  // Busfehler: seit kStaleMs kein gültiger Frame (vor dem ersten Frame: seit dem Start). Gegenstück zu alive(), aber mit Frist ab Start (alive() ist vor dem ersten Frame false).
  bool bus_fault() const;

  std::string root() const { return cfg_.base_topic + "/slave/" + id_; }

  // Rs485Device
  bool rs485_online() const override { return alive(); }
  bool rs485_bus_fault() const override { return bus_fault(); }
  uint8_t rs485_write_state() const override { return RS485_WS_IDLE; }
  uint8_t rs485_read(uint8_t fn, uint16_t *value) override;
  uint8_t rs485_write(uint8_t fn, uint8_t value) override;

 private:
  bool alive_() const;       // ohne Sperre (mu_ muss gehalten werden)
  bool bus_fault_() const;
  mutable std::mutex mu_;    // Werte, Zeitstempel und Merker (Main-Loop und RS485-Task)
  AdapterDiscoveryConfig cfg_;
  std::string id_, name_, version_;
  alde::Variant variant_;
  NowFn now_;
  bool has_[alde_bus::kFieldCount] = {};
  int32_t val_[alde_bus::kFieldCount] = {};
  bool announced_[alde_bus::kFieldCount] = {};
  bool seen_frame_ = false;   // seit dem Start ein gültiger Frame
  uint32_t start_ms_ = 0;     // Zeit der Erzeugung (Frist des Busfehlers vor dem ersten Frame)
  bool fault_announced_ = false;
  uint32_t last_frame_ms_ = 0;
  bool dirty_ = false;        // neue Werte seit der letzten Zustandsnachricht
  bool state_sent_ = false;
  uint32_t last_state_ms_ = 0;
  int avail_sent_ = -1;       // zuletzt gemeldet: 1 online, 0 offline, -1 noch nichts

  std::string state_json() const;
  std::string discovery_topic(alde_bus::Field f) const;
  std::string discovery_payload(alde_bus::Field f) const;
  std::string fault_discovery_topic() const;
  std::string fault_discovery_payload() const;
};

}  // namespace lin_bus_adapter
