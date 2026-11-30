// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once

#ifdef USE_ESP32_FRAMEWORK_ESP_IDF

#include <driver/uart.h>
#include "esphome/core/component.h"
#include "uart_component.h"

namespace esphome {
namespace uart {

class IDFUARTComponent : public UARTComponent, public Component {
 public:
  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::BUS; }

  void set_rx_full_threshold(size_t rx_full_threshold) override;
  void set_rx_timeout(size_t rx_timeout) override;

  void write_array(const uint8_t *data, size_t len) override;

  bool peek_byte(uint8_t *data) override;
  bool read_array(uint8_t *data, size_t len) override;

  size_t available() override;
  void flush() override;

  uint8_t get_hw_serial_number() { return this->uart_num_; }
  // MQTT-Projekt: UART-Nummer wird explizit gewählt (UART0 ist die Konsole). Vor setup() aufrufen.
  void set_uart_num(uart_port_t uart_num) { this->uart_num_ = uart_num; }

  // MQTT-Projekt: Byte-Abgriff für den Observer. Jedes Byte, das der Leser (Slave-Kern) aus dem UART-Treiber holt, wird zusätzlich an
  // fn(ctx, Bytes, Anzahl, esp_timer-Zeit in µs, untere 32 Bit) gemeldet. fn muss kurz sein und darf nicht blockieren (der Aufruf läuft im
  // Lese-Task des Slaves). nullptr = aus (Standard); dann ändert sich am Lesepfad nichts. Erst ctx, dann fn setzen; vor setup() oder später.
  using RxTapFn = void (*)(void *ctx, const uint8_t *data, size_t len, uint32_t t_us);
  void set_rx_tap(RxTapFn fn, void *ctx) {
    this->tap_ctx_ = ctx;
    this->tap_fn_ = fn;
  }

  void load_settings(bool dump_config) override;
  void load_settings() override { this->load_settings(true); }

 protected:
  void check_logger_conflict() override;
  uart_port_t uart_num_{UART_NUM_MAX};
  // LinBusListener::uartEventTask_ waits for this to become non-null, so it must start as nullptr.
  volatile QueueHandle_t uart_event_queue_{nullptr};
  uart_config_t get_config_();

  bool has_peek_{false};
  uint8_t peek_byte_;

  void tap_(const uint8_t *data, size_t len);
  RxTapFn volatile tap_fn_{nullptr};
  void *volatile tap_ctx_{nullptr};
};

}  // namespace uart
}  // namespace esphome

#endif  // USE_ESP32_FRAMEWORK_ESP_IDF
