// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Update-Modus: "OTA starten" merkt den Auftrag im RTC-Speicher und startet neu. Der nächste Start lädt das Update ohne LIN, Bluetooth und Discovery
// (große zusammenhängende Heap-Blöcke für TLS) und startet danach immer wieder neu. Hier nur die Logik ohne ESP-IDF; der Ablauf steht in main.cpp.
#include <atomic>
#include <cstdint>
#include <string>

#include "adapter_commands.h"
#include "mqtt_transport.h"
#include "ota_update.h"

namespace lin_bus_adapter {

// Liegt in RTC_NOINIT-Speicher: übersteht einen Neustart, nicht das Ausschalten.
struct UpdateRecord {
  uint32_t magic;
  uint32_t kind;
  uint32_t mqtt;
  char message[96];
  uint32_t check;
};

struct UpdateBoot {
  bool run{false};      // dieser Start ist der Update-Modus
  bool mqtt{false};     // MQTT war beim Auslösen verbunden
  std::string failure;  // Ergebnis eines gescheiterten Updates, das noch zu melden ist
};

void update_store_request(UpdateRecord *r, bool mqtt);
void update_store_failure(UpdateRecord *r, const std::string &message);
void update_clear(UpdateRecord *r);
// Beim Start: liest und löscht den Eintrag. ram_kept = Inhalt übersteht diese Reset-Art, planned = geplanter Software-Neustart.
// Ein Auftrag läuft nur nach einem geplanten Neustart; bis zum Ende steht vorsorglich "unterbrochen" im Speicher (Absturz -> Meldung, keine Schleife).
UpdateBoot update_take(UpdateRecord *r, bool ram_kept, bool planned);

// Ablauf im Update-Modus; step() etwa alle 100 ms aufrufen.
class UpdateRun {
 public:
  static constexpr uint32_t kWifiWaitMs = 60000;
  static constexpr uint32_t kMqttWaitMs = 15000;
  static constexpr uint32_t kTotalMs = 600000;
  static constexpr uint32_t kCancelWaitMs = 30000;
  static constexpr uint32_t kReportMs = 3000;  // Zeit, das Ergebnis noch zu melden
  enum class Action : uint8_t { NONE, START, CANCEL, RESTART };

  UpdateRun(bool mqtt, uint32_t now) : mqtt_(mqtt), begin_(now), since_(now) {}
  Action step(uint32_t now, bool wifi, bool mqtt_connected, const OtaStatus &ota, bool busy);
  bool waiting() const { return phase_ == Phase::WIFI || phase_ == Phase::MQTT; }
  void fail(uint32_t now, const std::string &why);  // beendet den Lauf (auch Abbruch vor dem Download, Start abgelehnt)
  const std::string &failure() const { return failure_; }

 private:
  enum class Phase : uint8_t { WIFI, MQTT, RUNNING, CANCELLING, REPORT };
  bool mqtt_;
  uint32_t begin_, since_;
  Phase phase_{Phase::WIFI};
  std::string failure_;
};

// MQTT im Update-Modus: nur Verfügbarkeit, OTA-Zustand und der Abbruch-Befehl. Discovery und Gerätewerte bleiben unberührt.
class UpdateMqtt : public MqttListener {
 public:
  UpdateMqtt(MqttTransport *t, const std::string &base, AdapterCommands *cmds) : t_(t), base_(base), cmds_(cmds) {}
  void on_mqtt_connected() override { connected_event_ = true; }
  void on_mqtt_disconnected() override {}
  void on_mqtt_message(const std::string &topic, const std::string &payload, bool retained) override { cmds_->on_message(topic, payload, retained); }
  void loop(const std::string &state, int percent, const std::string &message);  // Main-Task

 private:
  bool send_(const std::string &key, const std::string &value, std::string *sent);
  MqttTransport *t_;
  std::string base_;
  AdapterCommands *cmds_;
  std::atomic<bool> connected_event_{false};
  bool subscribed_{false};
  std::string online_, state_, percent_, message_;
};

}  // namespace lin_bus_adapter
