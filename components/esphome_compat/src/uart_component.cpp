// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "uart_component.h"

namespace esphome {
namespace uart {

static const char *const TAG = "uart";
// How long a blocking read waits for the requested bytes.
static constexpr uint32_t UART_READ_WAIT_MS = 100;

bool UARTComponent::check_read_timeout_(size_t len) {
  if (this->available() >= len)
    return true;

  uint32_t start_time = millis();
  while (this->available() < len) {
    if (millis() - start_time > UART_READ_WAIT_MS) {
      ESP_LOGE(TAG, "Reading from UART timed out at byte %u!", (unsigned) this->available());
      return false;
    }
    yield();
  }
  return true;
}

}  // namespace uart
}  // namespace esphome
