#include "lin_observer_port.h"

#include "driver/uart.h"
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

}  // namespace

bool lin_observer_rx_start(int uart_num, LinObserverTapFn tap, void *ctx) {
  static RxCtx rx;  // lebt bis zum Neustart (es läuft höchstens ein Observer-Task)
  rx = RxCtx{uart_num, tap, ctx};
  return xTaskCreatePinnedToCore(rx_task, kTaskLinObsRx.name, kTaskLinObsRx.stack, &rx, kRxPriority, &s_rx_task, 0) == pdPASS;
}

int64_t lin_observer_rx_stack_free_min() { return s_rx_task != nullptr ? (int64_t) uxTaskGetStackHighWaterMark(s_rx_task) : -1; }

}  // namespace lin_bus_adapter
