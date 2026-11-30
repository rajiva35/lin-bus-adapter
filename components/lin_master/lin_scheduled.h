// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// ScheduledFrame: Master-Gerät, das einen Auftrag (Request) periodisch im Master-Task ausführt. Eine allgemeine Schnittstelle für
//   * den Break-Test (HEADER_ONLY, "lin hdr"),
//   * später Heartbeat (PUBLISH, z. B. Steuerframe) und Status-Abfrage (SUBSCRIBE) von CI-Bus-Geräten.
// Alles läuft im Master-Task (Scheduler: LinMaster::run_devices), es gibt keinen eigenen Task. Raster = Aufrufabstand des Scheduler (ca. 1 ms).
// start()/stop() dürfen aus einem anderen Task (Konsole) kommen.
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>

#include "lin_master.h"

namespace lin {

class ScheduledFrame : public MasterDevice {
 public:
  explicit ScheduledFrame(std::string name) : name_(std::move(name)) {}

  MASTER_DEVICE type() const override { return MASTER_DEVICE::SCHEDULED; }
  const char *name() const override { return name_.c_str(); }

  // period_ms >= 1 (Beginn zu Beginn). count = 0: bis stop(). false = läuft schon oder ungültige Parameter.
  bool start(const Request &rq, uint32_t period_ms, uint32_t count = 0);
  void stop();
  bool running() const { return running_; }
  uint32_t sent() const { return sent_; }
  uint32_t failed() const { return failed_; }
  Request request() const;

  // Wird im Master-Task aufgerufen, wenn der Lauf mit fester Anzahl (count > 0) fertig ist (nicht bei stop()). Argumente: gesendet, fehlgeschlagen.
  // Ohne Sperre aufgerufen, darf also start()/stop() und die Konsole benutzen. Gilt ab der nächsten Ausführung im Scheduler.
  using DoneFn = std::function<void(uint32_t sent, uint32_t failed)>;
  void set_on_done(DoneFn fn);

  // Scheduler-Schnittstelle (MasterDevice): fällig, wenn die Periode um ist; next() ist idempotent, die Zeitplanung läuft in on_done().
  bool next(uint32_t now_ms, Slot *out) override;
  void on_done(const Slot &slot, const Result *results, size_t n, uint32_t now_ms) override;
  void set_priority(uint8_t p) { priority_ = p; }  // 0 = höchste, Standard 128

 private:
  std::string name_;
  mutable std::mutex mutex_;
  Request rq_;
  uint32_t period_ms_{20};
  uint32_t count_{0};
  uint32_t next_due_ms_{0};
  bool first_{true};
  uint8_t priority_{128};
  std::atomic<bool> running_{false};
  std::atomic<uint32_t> sent_{0};
  std::atomic<uint32_t> failed_{0};
  DoneFn on_done_;
};

}  // namespace lin
