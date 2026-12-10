// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#ifdef USE_ESP32_FRAMEWORK_ESP_IDF

#include "uart_component_esp_idf.h"
#include "esphome/core/application.h"
#include "esphome/core/defines.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esp_timer.h"

namespace esphome {
namespace uart {
static const char *const TAG = "uart.idf";
// RX flow-control threshold (IDF default UART_FIFO_LEN - 6); hardware flow control itself is off.
static constexpr uint8_t UART_RX_FLOW_CTRL_THRESH = 122;
// Blocking read timeout; LIN bytes arrive within a few ms or not at all.
static constexpr uint32_t UART_READ_TIMEOUT_MS = 20;

// MQTT-Projekt: gelesene Bytes an den Observer melden (nur wenn ein Abgriff gesetzt ist; sonst bleibt der Lesepfad unverändert).
void IDFUARTComponent::tap_(const uint8_t *data, size_t len) {
  RxTapFn fn = this->tap_fn_;
  if (fn != nullptr && len > 0)
    fn(this->tap_ctx_, data, len, (uint32_t) esp_timer_get_time());
}

uart_config_t IDFUARTComponent::get_config_() {
  uart_parity_t parity = UART_PARITY_DISABLE;
  if (this->parity_ == UART_CONFIG_PARITY_EVEN) {
    parity = UART_PARITY_EVEN;
  } else if (this->parity_ == UART_CONFIG_PARITY_ODD) {
    parity = UART_PARITY_ODD;
  }

  uart_word_length_t data_bits;
  switch (this->data_bits_) {
    case 5:
      data_bits = UART_DATA_5_BITS;
      break;
    case 6:
      data_bits = UART_DATA_6_BITS;
      break;
    case 7:
      data_bits = UART_DATA_7_BITS;
      break;
    case 8:
      data_bits = UART_DATA_8_BITS;
      break;
    default:
      data_bits = UART_DATA_BITS_MAX;
      break;
  }

  // Zero-init: newer ESP-IDF versions added fields (e.g. sleep-retention flags) to
  // uart_config_t — leaving them uninitialized makes uart_param_config() fail with
  // ESP_ERR_NOT_SUPPORTED ("not able to power down in light sleep") depending on stack garbage.
  uart_config_t uart_config{};
  uart_config.baud_rate = this->baud_rate_;
  uart_config.data_bits = data_bits;
  uart_config.parity = parity;
  uart_config.stop_bits = this->stop_bits_ == 1 ? UART_STOP_BITS_1 : UART_STOP_BITS_2;
  uart_config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  uart_config.source_clk = UART_SCLK_DEFAULT;
  uart_config.rx_flow_ctrl_thresh = UART_RX_FLOW_CTRL_THRESH;

  return uart_config;
}

void IDFUARTComponent::setup() {
  if (this->uart_num_ >= UART_NUM_MAX) {
    ESP_LOGW(TAG, "UART number not set (set_uart_num) - UART setup aborted.");
    this->mark_failed();
    return;
  }
  ESP_LOGCONFIG(TAG, "Setting up UART %u...", this->uart_num_);

  uart_config_t uart_config = this->get_config_();
  esp_err_t err = uart_param_config(this->uart_num_, &uart_config);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "uart_param_config failed: %s", esp_err_to_name(err));
    this->mark_failed();
    return;
  }

  err = uart_driver_install(this->uart_num_, this->rx_buffer_size_,
                            0,  // UART TX ring buffer size.
                                // If set to zero, driver will not use TX buffer, TX function will block task until all
                                // data have been sent out.
                            this->event_queue_size_,  // 0: no event queue (the reader only uses uart_read_bytes(), see set_event_queue_size())
                            this->event_queue_size_ > 0 ? const_cast<QueueHandle_t *>(&this->uart_event_queue_) : nullptr, 0);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "uart_driver_install failed: %s", esp_err_to_name(err));
    this->mark_failed();
    return;
  }

  int8_t tx = this->tx_pin_ != nullptr ? this->tx_pin_->get_pin() : -1;
  int8_t rx = this->rx_pin_ != nullptr ? this->rx_pin_->get_pin() : -1;

  err = uart_set_pin(this->uart_num_, tx, rx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "uart_set_pin failed: %s", esp_err_to_name(err));
    this->mark_failed();
    return;
  }

  uint32_t invert = 0;
  if (this->tx_pin_ != nullptr && this->tx_pin_->is_inverted())
    invert |= UART_SIGNAL_TXD_INV;
  if (this->rx_pin_ != nullptr && this->rx_pin_->is_inverted())
    invert |= UART_SIGNAL_RXD_INV;

  err = uart_set_line_inverse(this->uart_num_, invert);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "uart_set_line_inverse failed: %s", esp_err_to_name(err));
    this->mark_failed();
    return;
  }
}

void IDFUARTComponent::load_settings(bool dump_config) {
  uart_config_t uart_config = this->get_config_();
  esp_err_t err = uart_param_config(this->uart_num_, &uart_config);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "uart_param_config failed: %s", esp_err_to_name(err));
  }
  if (dump_config) {
    this->dump_config();
  }
}

void IDFUARTComponent::set_rx_full_threshold(size_t rx_full_threshold) {
  uart_set_rx_full_threshold(this->uart_num_, (int) rx_full_threshold);
}

void IDFUARTComponent::set_rx_timeout(size_t rx_timeout) {
  uart_set_rx_timeout(this->uart_num_, (uint8_t) rx_timeout);
}

void IDFUARTComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "UART Bus:");
  ESP_LOGCONFIG(TAG, "  Number: %u", this->uart_num_);
  LOG_PIN("  TX Pin: ", tx_pin_);
  LOG_PIN("  RX Pin: ", rx_pin_);
  if (this->rx_pin_ != nullptr) {
    ESP_LOGCONFIG(TAG, "  RX Buffer Size: %u", this->rx_buffer_size_);
  }
  ESP_LOGCONFIG(TAG, "  Baud Rate: %" PRIu32 " baud", this->baud_rate_);
  ESP_LOGCONFIG(TAG, "  Data Bits: %u", this->data_bits_);
  ESP_LOGCONFIG(TAG, "  Parity: %s", LOG_STR_ARG(parity_to_str(this->parity_)));
  ESP_LOGCONFIG(TAG, "  Stop bits: %u", this->stop_bits_);
  this->check_logger_conflict();
}

void IDFUARTComponent::write_array(const uint8_t *data, size_t len) {
  uart_write_bytes(this->uart_num_, data, len);
}

bool IDFUARTComponent::peek_byte(uint8_t *data) {
  if (!this->check_read_timeout_())
    return false;
  if (this->has_peek_) {
    *data = this->peek_byte_;
  } else {
    int len = uart_read_bytes(this->uart_num_, data, 1, pdMS_TO_TICKS(UART_READ_TIMEOUT_MS));
    if (len == 0) {
      *data = 0;
    } else {
      this->has_peek_ = true;
      this->peek_byte_ = *data;
      this->tap_(data, 1);  // gemeldet wird beim Holen aus dem Treiber, nicht noch einmal beim späteren read_array()
    }
  }
  return true;
}

bool IDFUARTComponent::read_array(uint8_t *data, size_t len) {
  size_t length_to_read = len;
  if (!this->check_read_timeout_(len))
    return false;
  if (this->has_peek_) {
    length_to_read--;
    *data = this->peek_byte_;
    data++;
    this->has_peek_ = false;
  }
  if (length_to_read > 0) {
    const int n = uart_read_bytes(this->uart_num_, data, length_to_read, pdMS_TO_TICKS(UART_READ_TIMEOUT_MS));
    if (n > 0)
      this->tap_(data, (size_t) n);  // nur die tatsächlich gelesenen Bytes
  }
  return true;
}

size_t IDFUARTComponent::available() {
  size_t available = 0;
  if (uart_get_buffered_data_len(this->uart_num_, &available) != ESP_OK) {
    return 0;
  }
  if (this->has_peek_)
    available++;

  return available;
}

void IDFUARTComponent::flush() {
  ESP_LOGVV(TAG, "    Flushing...");
  uart_wait_tx_done(this->uart_num_, portMAX_DELAY);
}

void IDFUARTComponent::check_logger_conflict() {}

}  // namespace uart
}  // namespace esphome

#endif  // USE_ESP32_FRAMEWORK_ESP_IDF
