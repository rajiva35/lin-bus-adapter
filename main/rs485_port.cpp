// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "rs485_port.h"

#include <vector>

#include "driver/uart.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "status_info.h"

// Bewusst KEIN esp_log in dieser Datei: Der RS485-Master prüft jedes Byte, auf dem Bus darf nur das Protokoll laufen.

namespace lin_bus_adapter {

Rs485Port::Rs485Port(const Rs485Dispatcher &dispatcher, const Rs485Config &cfg)
    : dispatcher_(dispatcher), cfg_(cfg), parser_([this](const Rs485Command &c) { this->handle(c); }, cfg.cmd_timeout_ms) {}

esp_err_t Rs485Port::install() {
  const uart_port_t u = static_cast<uart_port_t>(cfg_.uart_num);
  uart_config_t uc = {};
  uc.baud_rate = static_cast<int>(cfg_.baud);
  uc.data_bits = UART_DATA_8_BITS;
  uc.parity = UART_PARITY_DISABLE;
  uc.stop_bits = UART_STOP_BITS_1;
  uc.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  uc.source_clk = UART_SCLK_DEFAULT;
  esp_err_t err = uart_param_config(u, &uc);
  if (err != ESP_OK)
    return err;
  err = uart_set_pin(u, cfg_.tx_pin, cfg_.rx_pin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
  if (err != ESP_OK)
    return err;
  return uart_driver_install(u, 256, 256, 0, nullptr, 0);
}

void Rs485Port::handle(const Rs485Command &cmd) {
  std::vector<uint8_t> response;
  if (!dispatcher_.dispatch(cmd, response) || response.empty())
    return;
  const uart_port_t u = static_cast<uart_port_t>(cfg_.uart_num);
  uart_write_bytes(u, response.data(), response.size());
  uart_wait_tx_done(u, pdMS_TO_TICKS(200));
  vTaskDelay(pdMS_TO_TICKS(cfg_.echo_guard_ms));
  uart_flush_input(u);  // Echo/eigene Bytes verwerfen
  parser_.reset();
  responses_++;
}

void Rs485Port::poll_once(uint32_t now_ms) {
  const uart_port_t u = static_cast<uart_port_t>(cfg_.uart_num);
  uint8_t buf[32];
  const int n = uart_read_bytes(u, buf, sizeof(buf), pdMS_TO_TICKS(20));
  for (int i = 0; i < n; i++)
    parser_.feed(buf[i], now_ms);
  parser_.tick(now_ms);
}

void Rs485Port::task_entry(void *arg) {
  auto *self = static_cast<Rs485Port *>(arg);
  for (;;)
    self->poll_once(static_cast<uint32_t>(esp_timer_get_time() / 1000));
}

esp_err_t Rs485Port::start() {
  esp_err_t err = install();
  if (err != ESP_OK)
    return err;
  // 6144 bytes (status_info.h): "#:CW>#" saves wifi.enable to NVS in this task (flash write, debug logging of the NVS driver); 3072 were
  // too small for the same operation in the console task (cfg save). The free stack of this task is shown by the console command "status".
  return xTaskCreatePinnedToCore(&Rs485Port::task_entry, kTaskRs485.name, kTaskRs485.stack, this, 4, nullptr, 1) == pdPASS ? ESP_OK : ESP_FAIL;
}

}  // namespace lin_bus_adapter
