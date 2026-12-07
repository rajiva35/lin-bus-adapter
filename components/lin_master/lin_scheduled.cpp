// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "lin_scheduled.h"

namespace lin {

bool ScheduledFrame::start(const Request &rq, uint32_t period_ms, uint32_t count) {
  SequenceStep s;
  s.rq = rq;
  return start_sequence(&s, 1, period_ms, count);
}

bool ScheduledFrame::start_sequence(const SequenceStep *steps, size_t n, uint32_t period_ms, uint32_t count) {
  if (period_ms < 1 || steps == nullptr || n < 1 || n > kMaxSequenceSteps)
    return false;
  for (size_t i = 0; i < n; i++)
    if (steps[i].rq.id > 0x3F)
      return false;
  std::lock_guard<std::mutex> lock(mutex_);
  if (running_)
    return false;
  for (size_t i = 0; i < n; i++)
    steps_[i] = steps[i];
  nsteps_ = static_cast<uint8_t>(n);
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
  return steps_[0].rq;
}

std::vector<SequenceStep> ScheduledFrame::sequence() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return std::vector<SequenceStep>(steps_, steps_ + nsteps_);
}

uint32_t ScheduledFrame::period_ms() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return period_ms_;
}

void ScheduledFrame::set_label(std::string l) {
  std::lock_guard<std::mutex> lock(mutex_);
  label_ = std::move(l);
}

std::string ScheduledFrame::label() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return label_;
}

uint32_t ScheduledFrame::count() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return count_;
}

void ScheduledFrame::set_on_result(ResultFn fn) {
  std::lock_guard<std::mutex> lock(mutex_);
  on_result_ = std::move(fn);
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
  *out = Slot();
  for (uint8_t i = 0; i < nsteps_; i++)
    out->steps[i] = steps_[i];
  out->count = nsteps_;
  out->priority = priority_;
  out->due_ms = due;
  return true;
}

void ScheduledFrame::on_done(const Slot &slot, const Result *results, size_t n, uint32_t now_ms) {
  bool ok = n > 0 && n == slot.count;  // alle Schritte ausgeführt und OK
  for (size_t i = 0; ok && i < n; i++)
    ok = results[i].status == Status::OK;
  DoneFn done;
  ResultFn on_result;
  uint32_t sent = 0, failed = 0, number = 0;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (first_) {
      first_ = false;
      next_due_ms_ = now_ms;
    }
    sent_++;
    if (!ok)
      failed_++;
    number = sent_;
    on_result = on_result_;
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
  if (on_result)
    on_result(slot, results, n, number);  // außerhalb der Sperre, vor der Fertig-Meldung
  if (done)
    done(sent, failed);  // außerhalb der Sperre: die Meldung darf start()/stop() aufrufen
}

}  // namespace lin
