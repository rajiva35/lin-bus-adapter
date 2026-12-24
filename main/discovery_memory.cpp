// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "discovery_memory.h"

#include <algorithm>

namespace lin_bus_adapter {

namespace {
const uint8_t kMagic[4] = {'L', 'D', 1, 0};

uint32_t fnv1a(const std::string &s) {
  uint32_t h = 2166136261u;
  for (char c : s)
    h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
  return h;
}
}  // namespace

void DiscoveryMemory::load_() {
  if (loaded_)
    return;
  loaded_ = true;
  std::vector<uint8_t> b;
  if (!store_->load(&b) || b.size() < 4 || (b.size() % 4) != 0 || !std::equal(kMagic, kMagic + 4, b.begin()) || b.size() / 4 - 1 > kMaxTopics)
    return;  // unbekannter Stand: alle Löschungen durchlassen
  for (size_t i = 4; i < b.size(); i += 4)
    known_.push_back(static_cast<uint32_t>(b[i]) | (static_cast<uint32_t>(b[i + 1]) << 8) | (static_cast<uint32_t>(b[i + 2]) << 16) | (static_cast<uint32_t>(b[i + 3]) << 24));
  std::sort(known_.begin(), known_.end());
  initialized_ = true;
}

bool DiscoveryMemory::published_before(const std::string &topic) {
  std::lock_guard<std::mutex> l(mu_);
  load_();
  if (overflow_ || (initialized_ && std::binary_search(known_.begin(), known_.end(), fnv1a(topic))))
    return true;
  skipped_++;
  return false;
}

bool DiscoveryMemory::removal_needed(const std::string &topic) {
  std::lock_guard<std::mutex> l(mu_);
  load_();
  if (!initialized_ || overflow_ || std::binary_search(known_.begin(), known_.end(), fnv1a(topic)))
    return true;
  skipped_++;
  return false;
}

bool DiscoveryMemory::publish(const std::string &topic, const std::string &payload, int qos, bool retain) {
  static const std::string kSuffix = "/config";
  const bool discovery = topic.size() > prefix_.size() + kSuffix.size() && topic.compare(0, prefix_.size(), prefix_) == 0 &&
                         topic.compare(topic.size() - kSuffix.size(), kSuffix.size(), kSuffix) == 0;
  if (!discovery)
    return inner_->publish(topic, payload, qos, retain);
  std::lock_guard<std::mutex> l(mu_);
  load_();
  const uint32_t h = fnv1a(topic);
  auto it = std::lower_bound(known_.begin(), known_.end(), h);
  const bool known = it != known_.end() && *it == h;
  if (payload.empty() && !known && initialized_ && !overflow_) {
    skipped_++;
    return true;  // nie veröffentlicht: nichts zu löschen
  }
  if (!inner_->publish(topic, payload, qos, retain))
    return false;  // der Aufrufer versucht es später erneut
  activity_ = true;
  stamp_ = true;
  auto r = std::find(removed_.begin(), removed_.end(), h);
  if (payload.empty()) {
    if (known && r == removed_.end())
      removed_.push_back(h);
    return true;
  }
  if (r != removed_.end())
    removed_.erase(r);
  if (!known) {
    if (known_.size() >= kMaxTopics) {
      overflow_ = true;  // lieber wieder alles löschen als etwas vergessen
    } else {
      known_.insert(it, h);
    }
    dirty_ = true;
  }
  return true;
}

void DiscoveryMemory::save_(uint32_t now_ms) {
  std::vector<uint8_t> b;
  if (!overflow_) {  // bei Überlauf leer: beim nächsten Start unbekannter Stand
    b.assign(kMagic, kMagic + 4);
    for (uint32_t h : known_)
      for (int i = 0; i < 4; i++)
        b.push_back(static_cast<uint8_t>(h >> (8 * i)));
  }
  last_save_ms_ = now_ms;
  saved_once_ = true;
  if (store_->save(b))
    dirty_ = false;
}

void DiscoveryMemory::tick(uint32_t now_ms) {
  std::lock_guard<std::mutex> l(mu_);
  load_();
  if (!inner_->connected()) {
    removed_.clear();  // nicht sicher angekommen: beim nächsten Verbinden erneut löschen
    activity_ = false;
    stamp_ = false;
    return;
  }
  if (stamp_) {
    stamp_ = false;
    last_msg_ms_ = now_ms;
  }
  if (activity_ && static_cast<uint32_t>(now_ms - last_msg_ms_) >= kSettleMs && inner_->pending_bytes() == 0) {
    activity_ = false;
    for (uint32_t h : removed_) {
      auto it = std::lower_bound(known_.begin(), known_.end(), h);
      if (it != known_.end() && *it == h) {
        known_.erase(it);
        dirty_ = true;
      }
    }
    removed_.clear();
    if (!initialized_) {
      initialized_ = true;
      dirty_ = true;
    }
  }
  // Vor dem ersten Abschluss wird nichts gespeichert: ein Neustart dazwischen soll wieder alle Löschungen senden.
  if (dirty_ && initialized_ && (!saved_once_ || static_cast<uint32_t>(now_ms - last_save_ms_) >= kMinSaveGapMs))
    save_(now_ms);
}

size_t DiscoveryMemory::size() const {
  std::lock_guard<std::mutex> l(mu_);
  return known_.size();
}
uint32_t DiscoveryMemory::skipped() const {
  std::lock_guard<std::mutex> l(mu_);
  return skipped_;
}
bool DiscoveryMemory::initialized() const {
  std::lock_guard<std::mutex> l(mu_);
  return initialized_;
}

}  // namespace lin_bus_adapter
