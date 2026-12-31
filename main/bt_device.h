// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Schnittstelle eines BT-Devices (Bluetooth Low Energy), allgemein und ohne Bluetooth-Stack (host-testbar). Ein BT-Device ist eine dritte Gerätekategorie neben
// Master- und Slave-Devices: Es hängt nicht am LIN-Bus, läuft in jeder Rolle und auch ohne LIN-Device, und es dürfen mehrere BT-Devices gleichzeitig laufen
// (docs/BT_DEVICES.md). Der gemeinsame BT-Host (bt_host.h) übernimmt Scan, Verbindungsaufbau und Wiederverbinden und ruft das Gerät nur mit fertigen Ereignissen.
//
// Threads: Alle Ereignisse (on_*) und tick() laufen in der Main-Loop, nie im Bluetooth-Task. Rs485Device/MqttDevice/bus_fault() des Geräts werden aus dem
// RS485-Task, dem MQTT-Task bzw. der Main-Loop gerufen: der gemeinsame Zustand liegt im Gerät hinter seiner Sperre (wie bei den Master- und Slave-Devices).
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include "bt_types.h"

namespace lin_bus_adapter {

// Eine aufgebaute Verbindung (vom BT-Host an das Gerät gereicht). Nur aus der Main-Loop benutzen; gültig bis on_disconnected().
// 128-Bit-UUID eines GATT-Merkmals, niederwertigstes Byte zuerst (wie auf dem Funkweg)
using BtUuid = std::array<uint8_t, 16>;

class BtConn {
 public:
  virtual ~BtConn() = default;
  virtual BtAddr peer() const = 0;
  // Schreibt ein Attribut (Handle fest vom Gerät vorgegeben). with_response == false: Schreiben ohne Antwort. true = Auftrag angenommen, nicht Ergebnis.
  virtual bool write(uint16_t handle, const uint8_t *data, size_t len, bool with_response) = 0;
  // Meldungen (Notifications) eines Merkmals einschalten: schreibt 0x0001 in den Konfigurationsdeskriptor (cccd_handle).
  virtual bool subscribe(uint16_t cccd_handle) = 0;
  // Für Art POLL: Merkmal über seine UUID lesen bzw. (mit Antwort) beschreiben. Ergebnis über BtDevice::on_gatt; immer nur ein Auftrag zugleich.
  virtual bool read_uuid(const BtUuid &) { return false; }
  virtual bool write_uuid(const BtUuid &, const uint8_t *, size_t) { return false; }
  virtual void close() {}  // Verbindung beenden (POLL: nach der Messung)
  // Gesicherte Verbindung: koppeln bzw. verschlüsseln, die zwei Merkmale suchen und die Meldungen des zweiten einschalten. true = begonnen; das
  // Ergebnis (mit den Handles) kommt über BtDevice::on_setup.
  virtual bool setup_secure(const BtUuid &, const BtUuid &) { return false; }
};

// Busfehler-Frist der BT-Devices: Ein BT-Device gilt als gestört, wenn seit dem Start oder dem letzten gültigen Datensatz kStaleMs vergangen sind
// (wie beim Alde-Beobachter). Thread-sicher: die Main-Loop meldet, der MQTT-/RS485-Task fragt.
class BtLiveness {
 public:
  static constexpr uint32_t kStaleMs = 30000;
  // stale_ms: Frist des Geräts; Sensoren, die im Stand selten senden, brauchen mehr als den Standard
  void start(uint32_t now_ms, uint32_t stale_ms = kStaleMs) {
    stale_.store(stale_ms);
    start_.store(now_ms);
    seen_.store(false);
    started_.store(true);
  }
  void seen(uint32_t now_ms) {
    last_.store(now_ms);
    seen_.store(true);
  }
  bool started() const { return started_.load(); }
  bool fault(uint32_t now_ms) const {
    if (!started_.load())
      return false;
    const uint32_t ref = seen_.load() ? last_.load() : start_.load();
    return static_cast<uint32_t>(now_ms - ref) >= stale_.load();
  }

 private:
  std::atomic<uint32_t> start_{0}, last_{0}, stale_{kStaleMs};
  std::atomic<bool> seen_{false}, started_{false};
};

// Art POLL: Messstand eines Sensors für "bt list <id>"
struct BtPollInfo {
  bool measured = false;   // age_ms gilt: es gab schon eine Messung
  bool failed = false;     // der letzte Versuch ist gescheitert
  uint32_t age_ms = 0;     // seit der letzten Messung
  uint32_t due_in_ms = 0;  // bis zur nächsten Messung; 0 = fällig
};

class BtDevice {
 public:
  virtual ~BtDevice() = default;
  virtual const char *id() const = 0;
  // Einmal vor dem ersten Ereignis: die MACs aus der Konfiguration (mindestens eine, höchstens max_macs des Descriptors) und die Uhr (Millisekunden).
  virtual void configure(const std::vector<BtAddr> &macs, std::function<uint32_t()> now_ms) = 0;
  // Ein Werbepaket eines Geräts mit einer der MACs (nur diese; der BT-Host filtert).
  virtual void on_advert(const BtAdvert &a) { (void) a; }
  // Verbindung zu einer der MACs steht (nur Art CONNECT). Das Gerät schaltet Meldungen ein und beginnt mit seinem Ablauf.
  virtual void on_connected(BtConn *c) { (void) c; }
  virtual void on_disconnected(const BtAddr &peer) { (void) peer; }
  // Ergebnis von BtConn::setup_secure (Handles nur bei ok)
  virtual void on_setup(const BtAddr &peer, bool ok, uint16_t write_handle, uint16_t notify_handle) {
    (void) peer;
    (void) ok;
    (void) write_handle;
    (void) notify_handle;
  }
  virtual void on_notify(const BtAddr &peer, uint16_t handle, const uint8_t *data, size_t len) {
    (void) peer;
    (void) handle;
    (void) data;
    (void) len;
  }
  // Art POLL: soll jetzt eine Verbindung zu dieser MAC aufgebaut werden?
  virtual bool wants_connection(const BtAddr &peer) {
    (void) peer;
    return false;
  }
  // Art POLL: der Aufbau zu dieser MAC ist gescheitert (es gab keine Verbindung)
  virtual void on_connect_failed(const BtAddr &peer) { (void) peer; }
  // Art POLL: Messstand; false = keine Angabe
  virtual bool poll_info(const BtAddr &peer, uint32_t now_ms, BtPollInfo *out) const {
    (void) peer;
    (void) now_ms;
    (void) out;
    return false;
  }
  // Ergebnis von BtConn::read_uuid / write_uuid (data nur beim Lesen)
  virtual void on_gatt(const BtAddr &peer, bool ok, const uint8_t *data, size_t len) {
    (void) peer;
    (void) ok;
    (void) data;
    (void) len;
  }
  // Regelmäßig (Main-Loop, höchstens alle 100 ms): Zeitgesteuertes wie Abfragen oder Wiederholen.
  virtual void tick(uint32_t now_ms) { (void) now_ms; }
  // BT-Busfehler (siehe BtLiveness); thread-sicher.
  virtual bool bus_fault() const = 0;
};

}  // namespace lin_bus_adapter
