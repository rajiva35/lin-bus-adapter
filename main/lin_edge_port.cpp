// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "lin_edge_port.h"

#include <atomic>
#include <cstddef>

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_err.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal/gpio_ll.h"
#include "lin_edge.h"
#include "status_info.h"

namespace lin_bus_adapter {

namespace {

// Ring zwischen Interrupt (ein Schreiber) und Task (ein Leser). Der Interrupt legt Zeit und Pegel ab; Feld für Feld, danach erst der Schreibindex.
constexpr uint32_t kRing = 1024;  // Flanken (ein Alde-Frame hat unter 200)
uint32_t s_t[kRing];
uint8_t s_lv[kRing];
std::atomic<uint32_t> s_head{0};  // nächster freier Platz (Interrupt)
std::atomic<uint32_t> s_tail{0};  // nächster zu lesender Platz (Task)
std::atomic<uint32_t> s_dropped{0};
std::atomic<uint32_t> s_edges{0};
int s_gpio = -1;

LinEdgeDecoder s_dec;
LinEdgeByteFn s_byte_fn = nullptr;
void *s_ctx = nullptr;
TaskHandle_t s_task = nullptr;
constexpr UBaseType_t kEdgePriority = 10;  // wie der UART-Lese-Task des Observers: über der Main-Loop (5), unter WLAN (23)

// Nur IRAM-sicheres: Registerlesen (gpio_ll_get_level ist inline) und esp_timer_get_time (liegt im IRAM). Nichts aus dem Flash, kein Log, kein Mutex.
void IRAM_ATTR edge_isr(void *) {
  const uint32_t t = (uint32_t) esp_timer_get_time();
  const uint8_t lv = (uint8_t) gpio_ll_get_level(&GPIO, (gpio_num_t) s_gpio);
  const uint32_t h = s_head.load(std::memory_order_relaxed);
  if ((uint32_t) (h - s_tail.load(std::memory_order_acquire)) >= kRing) {
    s_dropped.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  s_t[h % kRing] = t;
  s_lv[h % kRing] = lv;
  s_head.store(h + 1, std::memory_order_release);
}

void edge_task(void *) {
  for (;;) {
    bool any = false;
    uint32_t tail = s_tail.load(std::memory_order_relaxed);
    while (tail != s_head.load(std::memory_order_acquire)) {
      s_dec.on_edge(s_lv[tail % kRing] != 0, s_t[tail % kRing]);
      tail++;
      s_edges.fetch_add(1, std::memory_order_relaxed);
      any = true;
    }
    s_tail.store(tail, std::memory_order_release);
    s_dec.tick((uint32_t) esp_timer_get_time());
    vTaskDelay(pdMS_TO_TICKS(any ? 1 : 5));  // das letzte Byte kommt spätestens nach der Wartezeit durch tick
  }
}

}  // namespace

bool lin_edge_rx_start(int gpio, uint32_t baud, LinEdgeByteFn byte_fn, void *ctx) {
  if (s_task != nullptr || byte_fn == nullptr)
    return false;
  s_gpio = gpio;
  s_byte_fn = byte_fn;
  s_ctx = ctx;
  s_dec.configure(baud);
  s_dec.set_byte_sink([](uint8_t b, uint32_t t) { s_byte_fn(s_ctx, &b, 1, t); });
  gpio_config_t io = {};
  io.pin_bit_mask = 1ULL << gpio;
  io.mode = GPIO_MODE_INPUT;
  io.pull_up_en = GPIO_PULLUP_DISABLE;     // Pegel kommt vom externen Teiler
  io.pull_down_en = GPIO_PULLDOWN_DISABLE;
  io.intr_type = GPIO_INTR_ANYEDGE;
  if (gpio_config(&io) != ESP_OK)
    return false;
  gpio_install_isr_service(ESP_INTR_FLAG_IRAM);  // Fehler "schon von einem anderen Treiber installiert" ist harmlos; ob es klappt, zeigt gpio_isr_handler_add unten
  if (xTaskCreatePinnedToCore(edge_task, kTaskLinEdgeRx.name, kTaskLinEdgeRx.stack, nullptr, kEdgePriority, &s_task, 0) != pdPASS)
    return false;
  return gpio_isr_handler_add((gpio_num_t) gpio, edge_isr, nullptr) == ESP_OK;
}

LinEdgeStats lin_edge_rx_stats() {
  LinEdgeStats s;
  s.edges = s_edges.load();
  s.dropped = s_dropped.load();
  const LinEdgeDecoder::Stats &d = s_dec.stats();
  s.bytes = d.bytes;
  s.breaks = d.breaks;
  s.framing_errors = d.framing_errors;
  s.glitches = d.glitches;
  s.repeated_edges = d.repeated_edges;
  return s;
}

int64_t lin_edge_rx_stack_free_min() { return s_task != nullptr ? (int64_t) uxTaskGetStackHighWaterMark(s_task) : -1; }

}  // namespace lin_bus_adapter
