// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

// Scheduler des LIN-Masters: Geräte melden mit next(), was sie als Nächstes auf dem Bus wollen; hier wird ausgewählt, ausgeführt und
// gezählt. Der Bus-Mutex (execute/execute_sequence) und das Timing der einzelnen Frames bleiben unverändert in lin_master.cpp.
#include <algorithm>
#include <string>

#include "esp_timer.h"
#include "lin_master.h"

namespace lin {

int pick_candidate(const Candidate *c, size_t n, size_t rr_start) {
  int best = -1;
  if (n == 0)
    return best;
  for (size_t i = 0; i < n; i++) {
    const size_t idx = (rr_start + i) % n;
    if (!c[idx].ready)
      continue;
    if (best < 0 || c[idx].priority < c[best].priority)  // strikt kleiner: bei Gleichstand gewinnt der erste ab rr_start
      best = static_cast<int>(idx);
  }
  return best;
}

void LinMaster::add_device(MasterDevice *dev) {
  std::lock_guard<std::mutex> lock(dev_stats_mutex_);
  devices_.push_back(dev);
  slot_buf_.emplace_back();
  cand_buf_.emplace_back();
  dev_stats_.emplace_back();
  dev_stats_start_us_.push_back(esp_timer_get_time());
}

static bool slot_valid(const Slot &s) { return s.count >= 1 && s.count <= kMaxSequenceSteps; }

void LinMaster::update_fault_(MasterDevice &dev, const std::vector<Result> &res) {
  if (dev.type() != MASTER_DEVICE::DEVICE)  // nur Geräte der Registry; der Break-Test (SCHEDULED) läuft ohne Ende und könnte den Fehler nie löschen
    return;
  bool fault = false, all_ok = !res.empty();
  for (const auto &r : res) {
    if (is_bus_fault(r.status))
      fault = true;
    if (r.status != Status::OK)
      all_ok = false;
  }
  // Fehler: dieses Gerät setzen. Alles OK: dieses Gerät löschen. Nur INVALID: keine Aussage über den Bus, nichts ändern.
  if (!fault && !all_ok)
    return;
  if (dev.bus_fault_.exchange(fault) != fault)
    fault_devices_.fetch_add(fault ? 1 : -1);
}

void LinMaster::run_slot_(MasterDevice &dev, const Slot &slot, int stat_index, uint32_t now_ms) {
  const int64_t t0 = esp_timer_get_time();
  std::vector<Result> res;
  if (slot.count == 1) {
    res.push_back(execute(slot.steps[0].rq));  // ein Schritt: wie bisher ein einzelner Auftrag (Pause des ersten Schritts ohne Wirkung)
  } else {
    std::vector<SequenceStep> steps(slot.steps, slot.steps + slot.count);
    res = execute_sequence(steps);
  }
  const uint32_t bus_ms = static_cast<uint32_t>((esp_timer_get_time() - t0) / 1000);
  if (stat_index >= 0) {
    bool failed = false;
    for (const auto &r : res)
      if (r.status != Status::OK)
        failed = true;
    const int32_t late = static_cast<int32_t>(now_ms - slot.due_ms);
    std::lock_guard<std::mutex> lock(dev_stats_mutex_);
    DeviceStats &st = dev_stats_[static_cast<size_t>(stat_index)];
    st.executed++;
    if (failed)
      st.failed++;
    st.last_late_ms = late > 0 ? static_cast<uint32_t>(late) : 0;
    st.max_late_ms = std::max(st.max_late_ms, st.last_late_ms);
    st.max_bus_ms = std::max(st.max_bus_ms, bus_ms);
  }
  update_fault_(dev, res);
  dev.on_done(slot, res.data(), res.size(), now_ms);  // ohne gehaltene Sperre des Masters
}

size_t LinMaster::run_devices(uint32_t now_ms) {
  const size_t n = devices_.size();
  if (n == 0)
    return 0;
  for (size_t i = 0; i < n; i++) {
    Slot &s = slot_buf_[i];
    Candidate &c = cand_buf_[i];
    c.ready = devices_[i]->next(now_ms, &s) && slot_valid(s);
    c.priority = s.priority;
  }
  const int w = pick_candidate(cand_buf_.data(), n, rr_ % n);
  if (w < 0)
    return 0;
  rr_ = (static_cast<size_t>(w) + 1) % n;
  run_slot_(*devices_[static_cast<size_t>(w)], slot_buf_[static_cast<size_t>(w)], w, now_ms);
  return 1;
}

bool LinMaster::service(MasterDevice &dev, uint32_t now_ms) {
  Slot s;
  if (!dev.next(now_ms, &s) || !slot_valid(s))
    return false;
  int idx = -1;
  for (size_t i = 0; i < devices_.size(); i++)
    if (devices_[i] == &dev)
      idx = static_cast<int>(i);
  run_slot_(dev, s, idx, now_ms);
  return true;
}

bool LinMaster::device_stats(const char *name, DeviceStats *out, bool reset) {
  std::lock_guard<std::mutex> lock(dev_stats_mutex_);
  for (size_t i = 0; i < devices_.size(); i++) {
    if (std::string(devices_[i]->name()) == name) {
      const int64_t now_us = esp_timer_get_time();
      if (out) {
        *out = dev_stats_[i];
        out->interval_ms = static_cast<uint32_t>((now_us - dev_stats_start_us_[i]) / 1000);
      }
      if (reset) {
        dev_stats_[i] = DeviceStats();
        dev_stats_start_us_[i] = now_us;
      }
      return true;
    }
  }
  return false;
}

}  // namespace lin
