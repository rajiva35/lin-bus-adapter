// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// UART-Anbindung des RS485-Busses (ESP-IDF). Halbduplex mit automatischer Richtungsumschaltung im Wandler:
// kein DE/RE-Pin. Der ESP sendet nur als Antwort auf einen vollständigen Befehl.
//
// Auf dieser UART wird NICHT geloggt. Eigene Sendedaten und ein evtl. Echo des Wandlers werden verworfen
// (während des Sendens und nach dem Senden für echo_guard_ms), damit Antwortbytes nie als Befehl gelesen werden.
#include <cstdint>

#include "esp_err.h"
#include "rs485.h"

namespace lin_bus_adapter {

struct Rs485Config {
  int uart_num = 1;
  int tx_pin = 25;
  int rx_pin = 26;
  uint32_t baud = 9600;                // 8N1
  uint32_t cmd_timeout_ms = 1000;      // unvollständiger Befehl wird danach verworfen
  uint32_t echo_guard_ms = 20;         // Empfang nach dem Senden verwerfen
};

class Rs485Port {
 public:
  Rs485Port(const Rs485Dispatcher &dispatcher, const Rs485Config &cfg);

  esp_err_t start();                   // Treiber installieren und Task starten
  void poll_once(uint32_t now_ms);     // ein Lesedurchlauf (vom Task benutzt, in Tests direkt aufrufbar)
  const Rs485Parser &parser() const { return parser_; }
  uint32_t responses() const { return responses_; }

 private:
  esp_err_t install();
  void handle(const Rs485Command &cmd);
  static void task_entry(void *arg);

  const Rs485Dispatcher &dispatcher_;
  Rs485Config cfg_;
  Rs485Parser parser_;
  uint32_t responses_{0};
};

}  // namespace lin_bus_adapter
