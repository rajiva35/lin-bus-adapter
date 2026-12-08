// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "lin_observer_port.h"

#include "driver/uart.h"
#include "lin_responder.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "status_info.h"

namespace lin_bus_adapter {

namespace {

TaskHandle_t s_rx_task = nullptr;
constexpr UBaseType_t kRxPriority = 10;  // über der Main-Loop (5), unter dem LIN-Event-Task des Slaves (24) und dem WLAN (23)

struct RxCtx {
  int port;
  LinObserverTapFn tap;
  void *ctx;
};

void rx_task(void *arg) {
  RxCtx *c = static_cast<RxCtx *>(arg);
  for (;;) {
    uint8_t b;
    // Ein Byte pro Aufruf: kehrt sofort zurück, sobald eines da ist, der Zeitstempel liegt damit nahe an der Ankunft.
    if (uart_read_bytes((uart_port_t) c->port, &b, 1, pdMS_TO_TICKS(100)) == 1)
      c->tap(c->ctx, &b, 1, (uint32_t) esp_timer_get_time());
  }
}

constexpr UBaseType_t kResponderPriority = 24;  // wie der LIN-Event-Task des Slave-Stacks: die Antwort darf nicht hinter anderen Tasks warten

// Der Treiber legt empfangene Bytes erst in den Ringpuffer, wenn der FIFO-Schwellwert erreicht ist oder die Leitung so lange still ist. IDF-Standard: Schwelle 120 und
// Timeout 10 Zeichen. Die Bytes kommen dann gebündelt und verspätet an (bei 9600 Baud rund 11 ms nach dem letzten Byte): Die Zeitstempel des Beobachters stimmen nicht
// (Lücken, "no answer" trotz pünktlicher Antwort, Frames verschmelzen), und eine Antwort des Debug-Slaves käme zu spät (derselbe Befund wie beim Master, siehe
// lin_master.cpp: RX_TIMEOUT_SYMBOLS, RX_FULL_THRESHOLD). Mit 1 und 1 wird jedes Byte sofort ausgeliefert. Gilt für beide Lese-Tasks (Beobachter und Debug-Slave).
constexpr uint8_t kRxTimeoutSymbols = 1;
constexpr int kRxFullThreshold = 1;

void set_rx_delivery(int uart_num) {
  uart_set_rx_timeout((uart_port_t) uart_num, kRxTimeoutSymbols);
  uart_set_rx_full_threshold((uart_port_t) uart_num, kRxFullThreshold);
}

struct RespCtx {
  int port;
  LinObserverTapFn tap;
  void *ctx;
  lin::LinResponder *resp;
};

void responder_task(void *arg) {
  RespCtx *c = static_cast<RespCtx *>(arg);
  for (;;) {
    uint8_t b;
    if (uart_read_bytes((uart_port_t) c->port, &b, 1, pdMS_TO_TICKS(100)) != 1)
      continue;
    const uint32_t t = (uint32_t) esp_timer_get_time();
    c->tap(c->ctx, &b, 1, t);  // zuerst beobachten (nicht blockierend), damit die Reihenfolge im Ring stimmt: PID vor dem Echo
    uint8_t out[lin::LinResponder::kMaxFrame];
    const size_t n = c->resp->on_byte(b, t, out);
    if (n > 0) {
      const uint32_t latency = (uint32_t) esp_timer_get_time() - t;  // vor dem Schreiben: die PID wartete so lange auf den Sendebeginn
      uart_write_bytes((uart_port_t) c->port, out, n);               // blockiert, bis alles gesendet ist
      c->resp->on_sent((uint32_t) esp_timer_get_time(), latency);
    }
  }
}

}  // namespace

bool lin_responder_rx_start(int uart_num, LinObserverTapFn tap, void *ctx, lin::LinResponder *resp) {
  static RespCtx rc;  // lebt bis zum Neustart (es läuft höchstens ein Lese-Task)
  rc = RespCtx{uart_num, tap, ctx, resp};
  set_rx_delivery(uart_num);
  return xTaskCreatePinnedToCore(responder_task, kTaskLinObsRx.name, kTaskLinObsRx.stack, &rc, kResponderPriority, &s_rx_task, 0) == pdPASS;
}

bool lin_observer_rx_start(int uart_num, LinObserverTapFn tap, void *ctx) {
  static RxCtx rx;  // lebt bis zum Neustart (es läuft höchstens ein Observer-Task)
  rx = RxCtx{uart_num, tap, ctx};
  set_rx_delivery(uart_num);
  return xTaskCreatePinnedToCore(rx_task, kTaskLinObsRx.name, kTaskLinObsRx.stack, &rx, kRxPriority, &s_rx_task, 0) == pdPASS;
}

int64_t lin_observer_rx_stack_free_min() { return s_rx_task != nullptr ? (int64_t) uxTaskGetStackHighWaterMark(s_rx_task) : -1; }

}  // namespace lin_bus_adapter
