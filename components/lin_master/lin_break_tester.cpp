// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "lin_break_tester.h"

#if CONFIG_LIN_MASTER_BREAK_TESTER

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lin_master.h"
#include "lba_text.h"

namespace lin {

static const char *const TAG = "lin_brk_test";

uint32_t LinBreakTester::run_blocking(const Params &p) {
  running_ = true;
  stop_ = false;
  sent_ = 0;
  failed_ = 0;
  for (uint32_t i = 0; (p.count == 0 || i < p.count) && !stop_; i++) {
    const bool ok = fn_ ? fn_(p.id) : false;
    sent_++;
    if (!ok)
      failed_++;
    if (p.period_ms > 0)
      vTaskDelay(pdMS_TO_TICKS(p.period_ms));
  }
  running_ = false;
  return sent_;
}

void LinBreakTester::task_entry(void *arg) {
  auto *self = static_cast<LinBreakTester *>(arg);
  self->run_blocking(self->params_);
  ESP_LOGI(TAG, LBA_T_LM_BREAK_TEST_DONE, (unsigned) self->sent_.load(),
           (unsigned) self->failed_.load());
  vTaskDelete(nullptr);
}

bool LinBreakTester::start(const Params &p) {
  bool expected = false;
  if (!running_.compare_exchange_strong(expected, true))
    return false;
  params_ = p;
  if (xTaskCreatePinnedToCore(&LinBreakTester::task_entry, kTaskName, kTaskStack, this, 3, nullptr, 1) != pdPASS) {
    running_ = false;
    return false;
  }
  return true;
}

LinBreakTester::HeaderFn raw_header_fn(const BreakConfig &cfg) {
  return [cfg](uint8_t id) {
    if (send_break(cfg) != ESP_OK)
      return false;
    const uint8_t hdr[2] = {0x55, protected_id(id)};
    uart_write_bytes(static_cast<uart_port_t>(cfg.uart_num), hdr, sizeof(hdr));
    return true;
  };
}

}  // namespace lin

#endif  // CONFIG_LIN_MASTER_BREAK_TESTER
