// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "lin_master.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "lba_text.h"

namespace lin {

static const char *const TAG = "lin_master";
static constexpr size_t QUEUE_MAX = 16;
static constexpr uint32_t ECHO_TIMEOUT_MARGIN_MS = 3;
// RX-Timeout des UART-Treibers in Zeichen (uart_set_rx_timeout). Der Treiber legt empfangene Bytes erst in den Ringpuffer, wenn der FIFO-Schwellwert
// erreicht ist oder die Leitung so lange still ist. Der IDF-Standard sind 10 Zeichen (bei 19200 Baud rund 5 ms): Das Echo des Headers (2 Bytes,
// rund 1 ms) wäre dann erst nach rund 6 ms lesbar und die Wartezeit des Masters (nur wenige Millisekunden) schon abgelaufen (ECHO_ERROR).
// Mit 1 Zeichen verkürzt sich die Verzögerung auf ein Zeichen; rx_ready_ms() rechnet sie in jede Wartezeit ein.
static constexpr uint8_t RX_TIMEOUT_SYMBOLS = 1;
// FIFO-Schwelle (uart_set_rx_full_threshold): Der Treiber liefert Bytes auch dann aus, wenn so viele im FIFO liegen. IDF-Standard sind 120, also praktisch nie.
// Der RX-Timeout allein reicht nicht: Er feuert nur nach einer Pause von mindestens einem Zeichen. Antwortet ein Slave schneller (Antwortverzug unter einem Zeichen,
// bei 19200 Baud unter 0,52 ms), gibt es zwischen Header-Echo und Antwort keine Pause, und das Echo wird erst zusammen mit der ganzen Antwort lesbar (bei
// 19200 Baud nach 6,3 bis 8 ms, das Echo-Fenster endet nach 7 ms: sporadisch ECHO_ERROR ohne Bytes). Mit der Schwelle 1 wird jedes Byte sofort ausgeliefert.
static constexpr int RX_FULL_THRESHOLD = 1;
static constexpr uint32_t SILENCE_MS = 5;  // Pause nach dem letzten Antwortbyte, ab der eine Antwort mit automatischer Länge als beendet gilt

// ---------------------------------------------------------------- Namen
const char *checksum_name(Checksum c) {
  switch (c) {
    case Checksum::AUTO: return "auto";
    case Checksum::CLASSIC: return "classic";
    case Checksum::ENHANCED: return "enhanced";
    case Checksum::ENHANCED_NP: return "enhanced-np";
  }
  return "?";
}

const char *status_name(Status s) {
  switch (s) {
    case Status::OK: return "OK";
    case Status::TIMEOUT: return "TIMEOUT";
    case Status::CHECKSUM: return "CHECKSUM";
    case Status::ECHO_ERROR: return "ECHO_ERROR";
    case Status::INVALID: return "INVALID";
    case Status::UART_ERROR: return "UART_ERROR";
  }
  return "?";
}

// ---------------------------------------------------------------- Konfiguration
MasterConfig MasterConfig::from_kconfig() {
  MasterConfig c;
#ifdef CONFIG_LIN_MASTER_BAUD
  c.baud = CONFIG_LIN_MASTER_BAUD;
#endif
#ifdef CONFIG_LIN_MASTER_STOP_BITS
  c.stop_bits = CONFIG_LIN_MASTER_STOP_BITS;
#endif
#ifdef CONFIG_LIN_MASTER_BREAK_BITS_X10
  c.brk.break_bits = CONFIG_LIN_MASTER_BREAK_BITS_X10 / 10.0f;
#endif
#ifdef CONFIG_LIN_MASTER_DELIMITER_EXTRA_US
  c.brk.delimiter_extra_us = CONFIG_LIN_MASTER_DELIMITER_EXTRA_US;
#endif
#ifdef CONFIG_LIN_MASTER_RESPONSE_FACTOR_X10
  c.response_factor = CONFIG_LIN_MASTER_RESPONSE_FACTOR_X10 / 10.0f;
#endif
#ifdef CONFIG_LIN_MASTER_FRAME_GAP_MS
  c.frame_gap_ms = CONFIG_LIN_MASTER_FRAME_GAP_MS;
#endif
#ifndef CONFIG_LIN_MASTER_TX_ECHO
  c.tx_echo = false;
#endif
#if defined(CONFIG_LIN_MASTER_CHECKSUM_CLASSIC)
  c.default_checksum = Checksum::CLASSIC;
#elif defined(CONFIG_LIN_MASTER_CHECKSUM_ENHANCED_NP)
  c.default_checksum = Checksum::ENHANCED_NP;
#else
  c.default_checksum = Checksum::ENHANCED;
#endif
  return c;
}

// ---------------------------------------------------------------- Protokollfunktionen
uint8_t protected_id(uint8_t id) {
  id &= 0x3F;
  const uint8_t p0 = ((id >> 0) ^ (id >> 1) ^ (id >> 2) ^ (id >> 4)) & 1;
  const uint8_t p1 = (~((id >> 1) ^ (id >> 3) ^ (id >> 4) ^ (id >> 5))) & 1;
  return id | (p0 << 6) | (p1 << 7);
}

uint8_t checksum_with_seed(const uint8_t *data, size_t n, uint8_t seed) {
  uint16_t sum = seed;
  for (size_t i = 0; i < n; i++) {
    sum += data[i];
    if (sum >= 256)
      sum -= 255;
  }
  return static_cast<uint8_t>(~sum);
}

static uint32_t bits_per_byte(const MasterConfig &c) { return 1u + 8u + c.stop_bits; }

// Zeit in ms (aufgerundet), bis n Bytes im Ringpuffer des Treibers lesbar sind: Übertragung plus Verzögerung durch den RX-Timeout.
static uint32_t rx_ready_ms(const MasterConfig &c, uint32_t nbytes) {
  const uint64_t bits = static_cast<uint64_t>(nbytes + RX_TIMEOUT_SYMBOLS) * bits_per_byte(c);
  return static_cast<uint32_t>((bits * 1000u + c.baud - 1) / c.baud);
}

uint32_t frame_nominal_us(const MasterConfig &c, uint8_t len) {
  if (len == 0)
    len = 8;
  const float bit_us = 1e6f / static_cast<float>(c.baud);
  const float header = break_dominant_us(c.brk) + break_delimiter_us(c.brk) + 2.0f * bits_per_byte(c) * bit_us;
  const float resp = static_cast<float>(len + 1) * bits_per_byte(c) * bit_us;
  return static_cast<uint32_t>(header + resp);
}

uint32_t frame_max_us(const MasterConfig &c, uint8_t len) {
  return static_cast<uint32_t>(c.response_factor * static_cast<float>(frame_nominal_us(c, len)));
}

uint32_t response_timeout_ms(const MasterConfig &c, uint8_t len) {
  if (len == 0)
    len = 8;
  const float bit_us = 1e6f / static_cast<float>(c.baud);
  const float resp_us = c.response_factor * static_cast<float>(len + 1) * bits_per_byte(c) * bit_us;
  const float latency_us = static_cast<float>(RX_TIMEOUT_SYMBOLS) * bits_per_byte(c) * bit_us;  // Verzögerung durch den RX-Timeout des Treibers
  return static_cast<uint32_t>(std::ceil((resp_us + latency_us) / 1000.0f)) + ECHO_TIMEOUT_MARGIN_MS;
}

// ---------------------------------------------------------------- LinMaster
LinMaster::LinMaster(const MasterConfig &cfg) : cfg_(cfg) {}

esp_err_t LinMaster::setup() {
  cfg_.brk.uart_num = cfg_.uart_num;
  cfg_.brk.baud = cfg_.baud;
  cfg_.brk.stop_bits = cfg_.stop_bits;
  const uart_port_t u = static_cast<uart_port_t>(cfg_.uart_num);
  uart_config_t uc = {};
  uc.baud_rate = static_cast<int>(cfg_.baud);
  uc.data_bits = UART_DATA_8_BITS;
  uc.parity = UART_PARITY_DISABLE;
  uc.stop_bits = cfg_.stop_bits == 2 ? UART_STOP_BITS_2 : UART_STOP_BITS_1;
  uc.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  uc.source_clk = UART_SCLK_DEFAULT;
  esp_err_t err = uart_param_config(u, &uc);
  if (err != ESP_OK)
    return err;
  err = uart_set_pin(u, cfg_.tx_pin, cfg_.rx_pin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
  if (err != ESP_OK)
    return err;
  err = uart_driver_install(u, 256, 0, 0, nullptr, 0);
  if (err != ESP_OK)
    return err;
  uart_set_rx_timeout(u, RX_TIMEOUT_SYMBOLS);  // kurze Verzögerung zwischen Empfang und Lesbarkeit (siehe RX_TIMEOUT_SYMBOLS)
  uart_set_rx_full_threshold(u, RX_FULL_THRESHOLD);  // jedes Byte sofort ausliefern (siehe RX_FULL_THRESHOLD)
  up_ = true;
  ESP_LOGI(TAG, LBA_T_LM_READY, cfg_.uart_num, cfg_.tx_pin, cfg_.rx_pin,
           (unsigned) cfg_.baud, (double) cfg_.brk.break_bits);
  return ESP_OK;
}

void LinMaster::teardown() {
  if (up_) {
    uart_driver_delete(static_cast<uart_port_t>(cfg_.uart_num));
    up_ = false;
  }
}

Checksum LinMaster::resolve_checksum(const Request &rq) const {
  if (rq.checksum != Checksum::AUTO)
    return rq.checksum;
  if (rq.id >= 0x3C)  // Diagnose-Frames 60..63 verwenden immer die klassische Prüfsumme
    return Checksum::CLASSIC;
  return cfg_.default_checksum == Checksum::AUTO ? Checksum::ENHANCED_NP : cfg_.default_checksum;
}

void LinMaster::wait_frame_gap() {
  const int64_t now = esp_timer_get_time();
  if (next_allowed_us_ > now) {
    const uint32_t ms = static_cast<uint32_t>((next_allowed_us_ - now + 999) / 1000);
    vTaskDelay(pdMS_TO_TICKS(ms));  // ein einziger Aufruf, keine Warteschleife
  }
}

void LinMaster::finish(const Request &rq, Result &r, int64_t t0_us) {
  r.duration_us = static_cast<uint32_t>(esp_timer_get_time() - t0_us);
  switch (r.status) {
    case Status::OK: stats_.ok++; break;
    case Status::TIMEOUT: stats_.timeout++; break;
    case Status::CHECKSUM: stats_.checksum++; break;
    case Status::ECHO_ERROR: stats_.echo++; break;
    case Status::INVALID: stats_.invalid++; break;
    default: break;
  }
  if (trace_)
    trace_(rq, r);
}

Result LinMaster::execute(const Request &rq) {
  std::lock_guard<std::mutex> lock(exec_mutex_);
  return execute_locked(rq);
}

std::pair<Result, Result> LinMaster::execute_pair(const Request &first, uint32_t wait_ms, const Request &second) {
  std::lock_guard<std::mutex> lock(exec_mutex_);
  std::pair<Result, Result> out;
  out.first = execute_locked(first);
  if (wait_ms > 0)
    vTaskDelay(pdMS_TO_TICKS(wait_ms));
  out.second = execute_locked(second);
  return out;
}

std::vector<Result> LinMaster::execute_sequence(const std::vector<SequenceStep> &steps) {
  std::lock_guard<std::mutex> lock(exec_mutex_);
  std::vector<Result> out;
  const size_t n = steps.size() < kMaxSequenceSteps ? steps.size() : kMaxSequenceSteps;
  for (size_t i = 0; i < n; i++) {
    if (i > 0 && steps[i].wait_before_ms > 0)
      vTaskDelay(pdMS_TO_TICKS(steps[i].wait_before_ms));
    out.push_back(execute_locked(steps[i].rq));
  }
  return out;
}

void LinMaster::clear_stats() {
  std::lock_guard<std::mutex> lock(exec_mutex_);
  stats_ = Stats();
}

esp_err_t LinMaster::set_line(uint32_t baud, uint8_t stop_bits) {
  BreakConfig probe = cfg_.brk;
  probe.baud = baud;
  probe.stop_bits = stop_bits;
  if (!break_config_valid(probe))
    return ESP_ERR_INVALID_ARG;
  std::lock_guard<std::mutex> lock(exec_mutex_);
  cfg_.baud = baud;
  cfg_.stop_bits = stop_bits;
  cfg_.brk.baud = baud;
  cfg_.brk.stop_bits = stop_bits;
  if (!up_)
    return ESP_OK;
  const uart_port_t u = static_cast<uart_port_t>(cfg_.uart_num);
  uart_wait_tx_done(u, pdMS_TO_TICKS(20));
  esp_err_t err = uart_set_baudrate(u, baud);
  if (err == ESP_OK)
    err = uart_set_stop_bits(u, stop_bits == 2 ? UART_STOP_BITS_2 : UART_STOP_BITS_1);
  if (err == ESP_OK)
    err = uart_set_rx_timeout(u, RX_TIMEOUT_SYMBOLS);  // der Treiber rechnet in Bitzeiten der aktuellen Zeichenlänge
  if (err == ESP_OK)
    err = uart_set_rx_full_threshold(u, RX_FULL_THRESHOLD);
  return err;
}

Result LinMaster::execute_locked(const Request &rq) {
  Result r;
  r.id = rq.id;
  r.type = rq.type;
  const int64_t t0 = esp_timer_get_time();

  const bool needs_data = rq.type == ReqType::PUBLISH;
  if (!up_ || rq.id > 0x3F || rq.len > 8 || (needs_data && rq.len == 0)) {
    r.status = up_ ? Status::INVALID : Status::UART_ERROR;
    finish(rq, r, t0);
    return r;
  }

  const uart_port_t u = static_cast<uart_port_t>(cfg_.uart_num);
  const Checksum cs = resolve_checksum(rq);
  r.checksum_used = cs;
  r.pid = protected_id(rq.id);

  wait_frame_gap();
  const int64_t start = esp_timer_get_time();

  // --- Header: Break, dann Sync + PID in EINEM Schreibaufruf (lückenlos)
  uart_flush_input(u);
  if (send_break(cfg_.brk) != ESP_OK) {
    r.status = Status::UART_ERROR;
    finish(rq, r, t0);
    return r;
  }
  uart_flush_input(u);  // verwirft das Echo des Break-Trägerbytes
  const uint8_t header[2] = {0x55, r.pid};
  uart_write_bytes(u, header, sizeof(header));

  bool echo_ok = true;
  uint8_t pre[2] = {0, 0};  // bei Echo-Prüfung aus: gelesene Bytes, die zur Antwort gehören (kein Echo vorhanden)
  size_t pre_len = 0;
  if (cfg_.tx_echo) {
    uint8_t e[2] = {0, 0};
    const int n = uart_read_bytes(u, e, 2, pdMS_TO_TICKS(rx_ready_ms(cfg_, 2) + ECHO_TIMEOUT_MARGIN_MS + 2));
    echo_ok = n == 2 && e[0] == header[0] && e[1] == header[1];
    if (!echo_ok) {  // was tatsächlich angekommen ist, damit "lin trace" es zeigen kann
      r.raw_len = static_cast<uint8_t>(std::max(0, std::min(n, 2)));
      memcpy(r.raw, e, r.raw_len);
      r.rx_level = static_cast<int8_t>(gpio_get_level(static_cast<gpio_num_t>(cfg_.rx_pin)) ? 1 : 0);
    }
  } else if (rq.type == ReqType::SUBSCRIBE) {
    // Echo-Prüfung aus: Ein vorhandenes Echo (Transceiver) steht trotzdem im Empfangspuffer und muss vor der Antwort heraus, sonst beginnt die
    // Antwort mit Sync+PID und die letzten Bytes fehlen. Es wird nur verbraucht, nicht geprüft; ein Echo-Fehler entsteht hier nie.
    // Ohne Echo-Hardware sind die ersten gelesenen Bytes bereits die Antwort und werden als Anfang der Antwort behalten.
    // (Bekannte Grenze: beginnt die Antwort eines Geräts ohne Echo-Hardware genau mit 0x55 und der PID, wird sie als Echo verbraucht.)
    const int n = std::max(0, uart_read_bytes(u, pre, 2, pdMS_TO_TICKS(rx_ready_ms(cfg_, 2) + ECHO_TIMEOUT_MARGIN_MS + 2)));
    if (!(n == 2 && pre[0] == header[0] && pre[1] == header[1]))
      pre_len = static_cast<size_t>(n);
  }
  next_allowed_us_ = start + static_cast<int64_t>(cfg_.frame_gap_ms ? cfg_.frame_gap_ms * 1000u : frame_max_us(cfg_, rq.len));
  if (!echo_ok) {
    r.status = Status::ECHO_ERROR;
    finish(rq, r, t0);
    return r;
  }

  if (rq.type == ReqType::HEADER_ONLY) {
    r.status = Status::OK;
    finish(rq, r, t0);
    return r;
  }

  // --- Master sendet Daten
  if (rq.type == ReqType::PUBLISH) {
    uint8_t frame[9];
    memcpy(frame, rq.data, rq.len);
    uint8_t seed = 0;
    if (cs == Checksum::ENHANCED)
      seed = r.pid;
    else if (cs == Checksum::ENHANCED_NP)
      seed = rq.id;
    frame[rq.len] = checksum_with_seed(rq.data, rq.len, seed);
    r.len = rq.len;
    memcpy(r.data, rq.data, rq.len);
    r.checksum_calc = frame[rq.len];
    uart_write_bytes(u, frame, rq.len + 1u);
    if (cfg_.tx_echo) {
      uint8_t e[9];
      const uint32_t to = rx_ready_ms(cfg_, rq.len + 1u) + ECHO_TIMEOUT_MARGIN_MS + 2;
      const int n = uart_read_bytes(u, e, rq.len + 1u, pdMS_TO_TICKS(to));
      if (n != static_cast<int>(rq.len + 1u) || memcmp(e, frame, rq.len + 1u) != 0) {
        r.raw_len = static_cast<uint8_t>(std::max(0, std::min(n, 9)));
        memcpy(r.raw, e, r.raw_len);
        r.rx_level = static_cast<int8_t>(gpio_get_level(static_cast<gpio_num_t>(cfg_.rx_pin)) ? 1 : 0);
        r.status = Status::ECHO_ERROR;
        finish(rq, r, t0);
        return r;
      }
    }
    r.status = Status::OK;
    finish(rq, r, t0);
    return r;
  }

  // --- Rohmodus: alles lesen, was nach dem Header kommt, ohne Längen- und Prüfsummenauswertung
  if (rq.raw_max > 0) {
    const size_t cap = std::min<size_t>(rq.raw_max, kMaxRawBytes);
    uint8_t rbuf[kMaxRawBytes] = {};
    size_t n = std::min<size_t>(pre_len, cap);
    memcpy(rbuf, pre, n);
    if (n == 0)
      n = static_cast<size_t>(std::max(0, uart_read_bytes(u, rbuf, 1, pdMS_TO_TICKS(rq.timeout_ms ? rq.timeout_ms : response_timeout_ms(cfg_, 8)))));
    while (n > 0 && n < cap) {  // Byte für Byte bis zur Stille (SILENCE_MS nach dem letzten Byte) oder bis cap erreicht ist
      const int got = uart_read_bytes(u, rbuf + n, 1, pdMS_TO_TICKS(SILENCE_MS));
      if (got <= 0)
        break;
      n += static_cast<size_t>(got);
    }
    memcpy(r.raw, rbuf, n);
    r.raw_len = static_cast<uint8_t>(n);
    r.status = n > 0 ? Status::OK : Status::TIMEOUT;
    finish(rq, r, t0);
    return r;
  }

  // --- Slave antwortet
  uint8_t buf[10] = {};
  size_t n = pre_len;
  memcpy(buf, pre, pre_len);
  const bool auto_len = rq.len == 0;
  const uint32_t timeout = rq.timeout_ms ? rq.timeout_ms : response_timeout_ms(cfg_, rq.len);
  if (auto_len) {
    if (n == 0)
      n = static_cast<size_t>(std::max(0, uart_read_bytes(u, buf, 1, pdMS_TO_TICKS(timeout))));
    while (n > 0 && n < 9) {
      const int got = uart_read_bytes(u, buf + n, 1, pdMS_TO_TICKS(SILENCE_MS));
      if (got <= 0)
        break;
      n += static_cast<size_t>(got);
    }
  } else if (n < rq.len + 1u) {
    n += static_cast<size_t>(std::max(0, uart_read_bytes(u, buf + n, rq.len + 1u - n, pdMS_TO_TICKS(timeout))));
  }
  memcpy(r.raw, buf, n);
  r.raw_len = static_cast<uint8_t>(n);

  const size_t need_min = auto_len ? 2 : static_cast<size_t>(rq.len) + 1;
  if (n < need_min) {
    r.status = Status::TIMEOUT;
    finish(rq, r, t0);
    return r;
  }

  const uint8_t dlen = static_cast<uint8_t>(auto_len ? n - 1 : rq.len);
  r.len = dlen;
  memcpy(r.data, buf, dlen);
  r.checksum_rx = buf[dlen];

  // Prüfsumme der Slave-Antwort. Bei "enhanced" werden beide Varianten akzeptiert (mit/ohne Paritätsbits in der PID):
  // Beide Varianten (mit/ohne Paritätsbits in der PID) werden beim Lesen akzeptiert; die tatsächlich passende
  // steht im Ergebnis (checksum_used). Welche ein Gerät verwendet, ist je Gerät zu verifizieren.
  const uint8_t c_classic = checksum_with_seed(buf, dlen, 0);
  const uint8_t c_par = checksum_with_seed(buf, dlen, r.pid);
  const uint8_t c_nopar = checksum_with_seed(buf, dlen, rq.id);
  if (cs == Checksum::CLASSIC) {
    r.checksum_calc = c_classic;
    r.status = r.checksum_rx == c_classic ? Status::OK : Status::CHECKSUM;
  } else if (r.checksum_rx == c_par) {
    r.checksum_calc = c_par;
    r.checksum_used = Checksum::ENHANCED;
    r.status = Status::OK;
  } else if (r.checksum_rx == c_nopar) {
    r.checksum_calc = c_nopar;
    r.checksum_used = Checksum::ENHANCED_NP;
    r.status = Status::OK;
  } else {
    r.checksum_calc = c_par;
    r.status = Status::CHECKSUM;
  }
  finish(rq, r, t0);
  return r;
}

// ---------------------------------------------------------------- Queue, Task, Bus-Prüfung
bool LinMaster::submit(const Request &rq, ResultCallback cb) {
  std::lock_guard<std::mutex> lock(queue_mutex_);
  if (queue_.size() >= QUEUE_MAX)
    return false;
  queue_.push_back(Job{rq, std::move(cb)});
  return true;
}

size_t LinMaster::run_pending() {
  size_t done = 0;
  for (;;) {
    Job job;
    {
      std::lock_guard<std::mutex> lock(queue_mutex_);
      if (queue_.empty())
        break;
      job = std::move(queue_.front());
      queue_.pop_front();
    }
    Result r = execute(job.rq);
    if (job.cb)
      job.cb(r);
    done++;
  }
  return done;
}

void LinMaster::task_entry(void *arg) {
  auto *self = static_cast<LinMaster *>(arg);
  for (;;) {
    self->run_pending();
    const uint32_t now = static_cast<uint32_t>(esp_timer_get_time() / 1000);
    self->run_devices(now);
    vTaskDelay(pdMS_TO_TICKS(1));
  }
}

bool LinMaster::start_task(int core, int priority) {
  return xTaskCreatePinnedToCore(&LinMaster::task_entry, kTaskName, kTaskStack, this, priority, nullptr, core) == pdPASS;
}

uint32_t LinMaster::probe_bus(uint32_t listen_ms) {
  if (!up_)
    return 0;
  const uart_port_t u = static_cast<uart_port_t>(cfg_.uart_num);
  uart_flush_input(u);
  uint32_t seen = 0;
  const uint32_t slices = std::max<uint32_t>(1, listen_ms / 20);
  uint8_t buf[32];
  for (uint32_t i = 0; i < slices; i++) {
    const int n = uart_read_bytes(u, buf, sizeof(buf), pdMS_TO_TICKS(20));
    if (n > 0)
      seen += static_cast<uint32_t>(n);
  }
  return seen;
}

}  // namespace lin
