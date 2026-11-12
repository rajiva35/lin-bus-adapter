#include "console_port.h"

#include <cstdio>

#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace lin_bus_adapter {

void console_stdout_write(const std::string &s) {
  fwrite(s.data(), 1, s.size(), stdout);
  fflush(stdout);
}

static void console_task(void *arg) {
  auto *console = static_cast<Console *>(arg);
  uint8_t buf[32];
  for (;;) {
    const int n = uart_read_bytes(UART_NUM_0, buf, sizeof(buf), pdMS_TO_TICKS(50));
    for (int i = 0; i < n; i++)
      console->feed(static_cast<char>(buf[i]));
  }
}

esp_err_t console_start_uart0(Console &console) {
  if (!uart_is_driver_installed(UART_NUM_0)) {
    const esp_err_t err = uart_driver_install(UART_NUM_0, 256, 0, 0, nullptr, 0);
    if (err != ESP_OK)
      return err;
  }
  return xTaskCreatePinnedToCore(console_task, "console", 4096, &console, 3, nullptr, 1) == pdPASS ? ESP_OK : ESP_FAIL;
}

}  // namespace lin_bus_adapter
