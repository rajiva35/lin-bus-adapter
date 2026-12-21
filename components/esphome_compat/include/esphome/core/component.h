// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Minimaler Ersatz für esphome::Component / PollingComponent.
// Der "Scheduler" wird vom Main-Loop-Task aufgerufen (main/main.cpp), wie ESPHome's Application::loop().
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome {

namespace setup_priority {
constexpr float BUS = 1000.0f;
constexpr float DATA = 600.0f;
constexpr float LATE = -100.0f;
}  // namespace setup_priority

class Component {
 public:
  virtual ~Component() = default;
  virtual void setup() {}
  virtual void loop() {}
  virtual void dump_config() {}
  // Vom Kern (ab 1.0.56) überschrieben. Mit CUSTOM_ESPHOME_UART tut er darin nichts, hier ruft es niemand auf.
  virtual void on_shutdown() {}
  virtual float get_setup_priority() const { return setup_priority::DATA; }

  void mark_failed() { this->failed_ = true; }
  bool is_failed() const { return this->failed_; }

  void set_interval(const std::string &name, uint32_t interval_ms, std::function<void()> &&f);
  // Vom Main-Loop aufgerufen: führt Intervalle und loop() aus.
  virtual void scheduler_tick(uint32_t now_ms);

 protected:
  struct Interval {
    std::string name;
    uint32_t interval_ms;
    uint32_t last_ms;
    std::function<void()> fn;
  };
  std::vector<Interval> intervals_;
  bool failed_{false};
};

class PollingComponent : public Component {
 public:
  PollingComponent() = default;
  explicit PollingComponent(uint32_t update_interval_ms) : update_interval_ms_(update_interval_ms) {}
  virtual void update() = 0;
  void set_update_interval(uint32_t ms) { this->update_interval_ms_ = ms; }
  uint32_t get_update_interval() const { return this->update_interval_ms_; }
  void scheduler_tick(uint32_t now_ms) override;

 protected:
  uint32_t update_interval_ms_{500};
  uint32_t last_update_ms_{0};
};

}  // namespace esphome
