// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "lin_responder.h"

#include <cstring>

namespace lin {

void LinResponder::configure(FrameChecksum cs, uint32_t baud, uint8_t stop_bits) {
  std::lock_guard<std::mutex> lock(mu_);
  cs_ = cs;
  byte_us_ = lin_byte_time_us(baud, stop_bits);
  gap_us_ = 3 * byte_us_;
  st_ = St::IDLE;
}

bool LinResponder::set(uint8_t id, const uint8_t *data, size_t len) {
  if (id > 0x3F || data == nullptr || len < 1 || len > kMaxData)
    return false;
  std::lock_guard<std::mutex> lock(mu_);
  Entry &e = table_[id];
  e.id = id;
  e.len = static_cast<uint8_t>(len);
  memset(e.data, 0, sizeof(e.data));
  memcpy(e.data, data, len);
  used_[id] = true;
  return true;
}

bool LinResponder::remove(uint8_t id) {
  if (id > 0x3F)
    return false;
  std::lock_guard<std::mutex> lock(mu_);
  const bool had = used_[id];
  used_[id] = false;
  return had;
}

void LinResponder::clear() {
  std::lock_guard<std::mutex> lock(mu_);
  for (bool &u : used_)
    u = false;
}

std::vector<LinResponder::Entry> LinResponder::list() const {
  std::lock_guard<std::mutex> lock(mu_);
  std::vector<Entry> v;
  for (size_t i = 0; i < 64; i++)
    if (used_[i])
      v.push_back(table_[i]);
  return v;
}

size_t LinResponder::size() const {
  std::lock_guard<std::mutex> lock(mu_);
  size_t n = 0;
  for (bool u : used_)
    n += u ? 1 : 0;
  return n;
}

LinResponder::Stats LinResponder::stats() const {
  std::lock_guard<std::mutex> lock(mu_);
  return stats_;
}

void LinResponder::reset_stats() {
  std::lock_guard<std::mutex> lock(mu_);
  stats_ = Stats();
}

void LinResponder::on_sent(uint32_t t_us, uint32_t latency_us) {
  std::lock_guard<std::mutex> lock(mu_);
  t_last_ = t_us;  // das Schreiben blockiert; die Echo-Bytes werden erst danach gelesen
  stats_.responses++;
  if (latency_us > stats_.max_latency_us)
    stats_.max_latency_us = latency_us;
}

size_t LinResponder::on_byte(uint8_t b, uint32_t t_us, uint8_t out[kMaxFrame]) {
  std::lock_guard<std::mutex> lock(mu_);
  const uint32_t gap = t_us - t_last_;
  t_last_ = t_us;

  if (st_ == St::ECHO) {
    if (gap > gap_us_) {  // Echo bleibt aus: Fehler, dieses Byte ist ein Bus-Byte
      stats_.echo_missing++;
      st_ = St::IDLE;
    } else {
      if (b != echo_[echo_pos_]) {  // Kollision: aufgeben, bis der nächste Break kommt
        stats_.echo_mismatch++;
        st_ = St::IDLE;
        return 0;
      }
      if (++echo_pos_ >= echo_n_) {
        stats_.echo_ok++;
        st_ = St::IDLE;
      }
      return 0;
    }
  }

  // Ein Header ist zusammenhängend: nach einer Lücke zählt ein angefangener nicht mehr
  if ((st_ == St::BREAK || st_ == St::SYNC) && gap > gap_us_)
    st_ = St::IDLE;

  switch (st_) {
    case St::IDLE:
      if (b == 0x00)
        st_ = St::BREAK;
      return 0;
    case St::BREAK:
      if (b == 0x55)
        st_ = St::SYNC;
      else if (b != 0x00)
        st_ = St::IDLE;
      return 0;
    case St::SYNC: {
      st_ = St::IDLE;
      if (b == 0x00) {  // wieder ein Break
        st_ = St::BREAK;
        return 0;
      }
      if (!lin_pid_valid(b)) {
        stats_.bad_pid++;
        return 0;
      }
      const uint8_t id = b & 0x3F;
      if (!used_[id]) {
        stats_.no_entry++;
        return 0;
      }
      const Entry &e = table_[id];
      memcpy(out, e.data, e.len);
      out[e.len] = lin_checksum(e.data, e.len, cs_ == FrameChecksum::CLASSIC ? 0 : b);
      const size_t n = static_cast<size_t>(e.len) + 1;
      memcpy(echo_, out, n);
      echo_n_ = n;
      echo_pos_ = 0;
      st_ = St::ECHO;
      return n;
    }
    case St::ECHO:
      break;
  }
  return 0;
}

}  // namespace lin
