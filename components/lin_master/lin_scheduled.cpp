// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "lin_scheduled.h"

namespace lin {

bool ScheduledFrame::start(const Request &rq, uint32_t period_ms, uint32_t count) {
  if (period_ms < 1 || rq.id > 0x3F)
    return false;
  std::lock_guard<std::mutex> lock(mutex_);
  if (running_)
    return false;
  rq_ = rq;
  period_ms_ = period_ms;
  count_ = count;
  first_ = true;
  sent_ = 0;
  failed_ = 0;
  running_ = true;
  return true;
}

void ScheduledFrame::stop() {
  std::lock_guard<std::mutex> lock(mutex_);
  running_ = false;
}

Request ScheduledFrame::request() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return rq_;
}

void ScheduledFrame::set_on_done(DoneFn fn) {
  std::lock_guard<std::mutex> lock(mutex_);
  on_done_ = std::move(fn);
}

bool ScheduledFrame::next(uint32_t now_ms, Slot *out) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!running_)
    return false;
  uint32_t due = next_due_ms_;
  if (first_) {
    due = now_ms;  // erster Lauf: sofort fällig (die Zeitplanung beginnt in on_done)
  } else if (static_cast<int32_t>(now_ms - next_due_ms_) < 0) {
    return false;
  }
  *out = Slot::single(rq_, priority_, due);
  return true;
}

void ScheduledFrame::on_done(const Slot &slot, const Result *results, size_t n, uint32_t now_ms) {
  (void) slot;
  const bool ok = n > 0 && results[0].status == Status::OK;
  DoneFn done;
  uint32_t sent = 0, failed = 0;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (first_) {
      first_ = false;
      next_due_ms_ = now_ms;
    }
    sent_++;
    if (!ok)
      failed_++;
    next_due_ms_ += period_ms_;
    // Hinterher gelaufen (z. B. Frame dauerte länger als die Periode): nicht aufholen, sondern neu anfangen.
    if (static_cast<int32_t>(now_ms - next_due_ms_) > static_cast<int32_t>(period_ms_))
      next_due_ms_ = now_ms + period_ms_;
    if (count_ > 0 && sent_ >= count_ && running_) {  // fester Lauf fertig (ein stop() währenddessen meldet nichts)
      running_ = false;
      done = on_done_;
      sent = sent_;
      failed = failed_;
    }
  }
  if (done)
    done(sent, failed);  // außerhalb der Sperre: die Meldung darf start()/stop() aufrufen
}

}  // namespace lin
