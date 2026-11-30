// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "lin_break.h"

#include <cmath>

#include "driver/uart.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lba_text.h"

namespace lin {

static const char *const TAG = "lin_break";
static constexpr float kCarrierDominantBits = 9.0f;  // Start-Bit + 8 Datenbits des Trägerbytes 0x00 (keine Parität)

bool break_config_valid(const BreakConfig &c) {
  return c.baud >= 1200 && c.baud <= 20000 && c.break_bits >= kBreakBitsMin && c.break_bits <= kBreakBitsMax &&
         c.stop_bits >= 1 && c.stop_bits <= 2 && c.uart_num >= 0 && c.uart_num < UART_NUM_MAX;
}

uint32_t break_baud(const BreakConfig &c) {
  // Abrunden: niedrigere Baudrate = längerer Break. Er soll nie kürzer als gewünscht werden.
  return static_cast<uint32_t>(std::floor(static_cast<float>(c.baud) * kCarrierDominantBits / c.break_bits));
}

float break_dominant_us(const BreakConfig &c) { return kCarrierDominantBits * 1e6f / static_cast<float>(break_baud(c)); }

float break_delimiter_us(const BreakConfig &c) {
  return static_cast<float>(c.stop_bits) * 1e6f / static_cast<float>(break_baud(c)) +
         static_cast<float>(c.delimiter_extra_us);
}

esp_err_t send_break(const BreakConfig &c) {
  if (!break_config_valid(c)) {
    ESP_LOGW(TAG, LBA_T_LM_BAD_BREAK_CFG);
    return ESP_ERR_INVALID_ARG;
  }
  const uart_port_t u = static_cast<uart_port_t>(c.uart_num);
  uart_wait_tx_done(u, pdMS_TO_TICKS(20));  // vorheriges Frame vollständig draußen
  uart_set_baudrate(u, break_baud(c));
  const uint8_t carrier = 0x00;
  uart_write_bytes(u, &carrier, 1);
  uart_wait_tx_done(u, pdMS_TO_TICKS(20));
  if (c.delimiter_extra_us > 0)
    esp_rom_delay_us(c.delimiter_extra_us);
  uart_set_baudrate(u, c.baud);
  return ESP_OK;
}

}  // namespace lin
