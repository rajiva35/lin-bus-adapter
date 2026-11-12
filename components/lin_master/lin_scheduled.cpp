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

void ScheduledFrame::poll(LinMaster &master, uint32_t now_ms) {
  Request rq;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!running_)
      return;
    if (first_) {
      first_ = false;
      next_due_ms_ = now_ms;
    } else if (static_cast<int32_t>(now_ms - next_due_ms_) < 0) {
      return;
    }
    rq = rq_;
  }
  const Result r = master.execute(rq);  // blockiert für die Frame-Dauer; stop() bleibt währenddessen möglich
  std::lock_guard<std::mutex> lock(mutex_);
  sent_++;
  if (r.status != Status::OK)
    failed_++;
  next_due_ms_ += period_ms_;
  // Hinterher gelaufen (z. B. Frame dauerte länger als die Periode): nicht aufholen, sondern neu anfangen.
  if (static_cast<int32_t>(now_ms - next_due_ms_) > static_cast<int32_t>(period_ms_))
    next_due_ms_ = now_ms + period_ms_;
  if (count_ > 0 && sent_ >= count_)
    running_ = false;
}

}  // namespace lin
