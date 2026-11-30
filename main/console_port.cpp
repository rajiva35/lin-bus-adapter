// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "console_port.h"

#include <cstdio>

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "status_info.h"
#include "lba_text.h"

namespace lin_bus_adapter {

void console_stdout_write(const std::string &s) {
  fwrite(s.data(), 1, s.size(), stdout);
  fflush(stdout);
}

// Commands run in this task (cfg save writes NVS with debug logging, reboot, lin ...). 4096 bytes were not enough
// (stack overflow at "cfg save" in the first hardware test), so the stack is larger now.
static constexpr uint32_t CONSOLE_STACK = kTaskConsole.stack;  // status_info.h

static void console_task(void *arg) {
  auto *console = static_cast<Console *>(arg);
  uint8_t buf[32];
  uint32_t reported = CONSOLE_STACK;  // lowest free stack already reported (start: stack size)
  for (;;) {
    const int n = uart_read_bytes(UART_NUM_0, buf, sizeof(buf), pdMS_TO_TICKS(50));
    for (int i = 0; i < n; i++)
      console->feed(static_cast<char>(buf[i]));
    if (n > 0) {  // only in the critical range (below kStackLowBytes); the summary of all tasks is in "status"
      uint32_t lowest = reported;
      if (stack_report_due((uint32_t) uxTaskGetStackHighWaterMark(nullptr), lowest)) {
        reported = lowest;
        ESP_LOGW("lba_console", LBA_T_CONPORT_STACK, (unsigned) lowest, (unsigned) CONSOLE_STACK);
      }
    }
  }
}

esp_err_t console_start_uart0(Console &console) {
  if (!uart_is_driver_installed(UART_NUM_0)) {
    const esp_err_t err = uart_driver_install(UART_NUM_0, 256, 0, 0, nullptr, 0);
    if (err != ESP_OK)
      return err;
  }
  return xTaskCreatePinnedToCore(console_task, kTaskConsole.name, CONSOLE_STACK, &console, 3, nullptr, 1) == pdPASS ? ESP_OK : ESP_FAIL;
}

}  // namespace lin_bus_adapter
