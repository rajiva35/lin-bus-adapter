// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Break-Testwerkzeug: sendet wiederholt LIN-Header (Break + Sync + PID), um Break-Länge, Delimiter und Abstände mit dem
// Oszilloskop auszumessen. Es sendet NUR Header, wartet auf keine Antwort.
// Vollständig entfernbar über die Kconfig-Option LIN_MASTER_BREAK_TESTER (CONFIG_LIN_MASTER_BREAK_TESTER).
// Wiederverwendbar auf einem anderen ESP32: HeaderFn selbst liefern oder raw_header_fn() benutzen.
#include "sdkconfig.h"

#if CONFIG_LIN_MASTER_BREAK_TESTER

#include <atomic>
#include <cstdint>
#include <functional>

#include "lin_break.h"

namespace lin {

class LinBreakTester {
 public:
  using HeaderFn = std::function<bool(uint8_t id)>;  // sendet einen Header, false = Fehler

  struct Params {
    uint8_t id = 0x3D;
    uint32_t count = 1;       // 0 = bis stop()
    uint32_t period_ms = 20;  // Abstand der Header (Beginn zu Beginn, grob; ms-Raster)
  };

  explicit LinBreakTester(HeaderFn fn) : fn_(std::move(fn)) {}

  // Name und Stack-Größe des Test-Tasks (für "status").
  static constexpr const char *kTaskName = "lin_brk_test";
  static constexpr uint32_t kTaskStack = 3072;

  bool start(const Params &p);  // eigener Task; false = läuft schon
  void stop() { stop_ = true; }
  bool running() const { return running_; }
  uint32_t sent() const { return sent_; }
  uint32_t failed() const { return failed_; }
  uint32_t run_blocking(const Params &p);  // synchron (Task und Tests)

 private:
  static void task_entry(void *arg);
  HeaderFn fn_;
  Params params_;
  std::atomic<bool> running_{false};
  std::atomic<bool> stop_{false};
  std::atomic<uint32_t> sent_{0};
  std::atomic<uint32_t> failed_{0};
};

// Eigenständiger Header-Sender für einen bereits installierten UART-Treiber (ohne LinMaster).
LinBreakTester::HeaderFn raw_header_fn(const BreakConfig &cfg);

}  // namespace lin

#endif  // CONFIG_LIN_MASTER_BREAK_TESTER
