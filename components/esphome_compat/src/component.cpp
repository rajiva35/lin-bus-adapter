// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "esphome/core/component.h"

namespace esphome {

void Component::set_interval(const std::string &name, uint32_t interval_ms, std::function<void()> &&f) {
  for (auto &iv : this->intervals_) {
    if (iv.name == name) {
      iv.interval_ms = interval_ms;
      iv.fn = std::move(f);
      return;
    }
  }
  this->intervals_.push_back(Interval{name, interval_ms, millis(), std::move(f)});
}

void Component::scheduler_tick(uint32_t now_ms) {
  for (auto &iv : this->intervals_) {
    // Vorzeichenlose Differenz: überlaufsicher.
    if ((now_ms - iv.last_ms) >= iv.interval_ms) {
      iv.last_ms = now_ms;
      iv.fn();
    }
  }
  this->loop();
}

void PollingComponent::scheduler_tick(uint32_t now_ms) {
  if ((now_ms - this->last_update_ms_) >= this->update_interval_ms_) {
    this->last_update_ms_ = now_ms;
    this->update();
  }
  Component::scheduler_tick(now_ms);
}

}  // namespace esphome
