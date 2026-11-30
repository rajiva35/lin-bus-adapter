// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "pin_control.h"

#include <algorithm>

namespace lin_bus_adapter {

bool PinControl::exists(int pin) {
  if (pin < 0 || pin > 39)
    return false;
  if (pin >= 6 && pin <= 11)  // Flash
    return false;
  return !(pin == 20 || pin == 24 || (pin >= 28 && pin <= 31));
}

bool PinControl::output_capable(int pin) { return exists(pin) && pin < 34; }

PinControl::PinControl(PinHw hw, std::vector<ProtectedPin> protected_pins) : hw_(std::move(hw)), protected_(std::move(protected_pins)) {}

PinResult PinControl::check(int pin, std::string *protected_name) const {
  if (!exists(pin))
    return PinResult::NOT_AVAILABLE;
  for (const auto &p : protected_) {
    if (p.pin == pin) {
      if (protected_name)
        *protected_name = p.name;
      return PinResult::PROTECTED;
    }
  }
  return PinResult::OK;
}

void PinControl::note(int pin, PinMode mode, PinPull pull) {
  std::lock_guard<std::mutex> lock(mu_);
  if (check(pin) != PinResult::OK)
    return;
  state_[pin] = State{mode, mode == PinMode::OUTPUT ? PinPull::NONE : pull};
  if (mode == PinMode::OUTPUT && hw_.enable_readback)
    hw_.enable_readback(pin);  // ein reiner Ausgang liest am Pin nichts zurück
}

PinResult PinControl::make_input_(int pin, PinPull pull) {
  if (pull != PinPull::NONE && !output_capable(pin))  // 34..39 haben keine Pulls
    return PinResult::NOT_SUPPORTED;
  if (!hw_.to_input || !hw_.to_input(pin, pull))
    return PinResult::HW_ERROR;
  state_[pin] = State{PinMode::INPUT, pull};
  return PinResult::OK;
}

PinResult PinControl::to_output(int pin) {
  std::lock_guard<std::mutex> lock(mu_);
  const PinResult c = check(pin);
  if (c != PinResult::OK)
    return c;
  if (!output_capable(pin))
    return PinResult::NOT_SUPPORTED;
  auto it = state_.find(pin);
  if (it != state_.end() && it->second.mode == PinMode::OUTPUT)
    return PinResult::OK;  // schon Ausgang: Pegel nicht anfassen
  if (!hw_.to_output || !hw_.to_output(pin, false))
    return PinResult::HW_ERROR;
  state_[pin] = State{PinMode::OUTPUT, PinPull::NONE};
  return PinResult::OK;
}

PinResult PinControl::to_input(int pin) {
  std::lock_guard<std::mutex> lock(mu_);
  const PinResult c = check(pin);
  return c != PinResult::OK ? c : make_input_(pin, PinPull::NONE);
}

PinResult PinControl::set_high(int pin) {
  std::lock_guard<std::mutex> lock(mu_);
  const PinResult c = check(pin);
  if (c != PinResult::OK)
    return c;
  auto it = state_.find(pin);
  if (it != state_.end() && it->second.mode == PinMode::OUTPUT)
    return hw_.set_level && hw_.set_level(pin, true) ? PinResult::OK : PinResult::HW_ERROR;
  return make_input_(pin, PinPull::UP);
}

PinResult PinControl::set_low(int pin) {
  std::lock_guard<std::mutex> lock(mu_);
  const PinResult c = check(pin);
  if (c != PinResult::OK)
    return c;
  auto it = state_.find(pin);
  if (it != state_.end() && it->second.mode == PinMode::OUTPUT)
    return hw_.set_level && hw_.set_level(pin, false) ? PinResult::OK : PinResult::HW_ERROR;
  return make_input_(pin, PinPull::NONE);
}

PinResult PinControl::set_low_pulldown(int pin) {
  std::lock_guard<std::mutex> lock(mu_);
  const PinResult c = check(pin);
  if (c != PinResult::OK)
    return c;
  auto it = state_.find(pin);
  if (it != state_.end() && it->second.mode == PinMode::OUTPUT)
    return hw_.set_level && hw_.set_level(pin, false) ? PinResult::OK : PinResult::HW_ERROR;
  return make_input_(pin, PinPull::DOWN);
}

PinResult PinControl::status(int pin, PinInfo *out) {
  std::lock_guard<std::mutex> lock(mu_);
  const PinResult c = check(pin);
  if (c != PinResult::OK)
    return c;
  if (!hw_.read_level)
    return PinResult::HW_ERROR;
  PinInfo i;
  auto it = state_.find(pin);
  if (it != state_.end()) {
    i.mode = it->second.mode;
    i.pull = it->second.pull;
    i.pull_known = it->second.mode == PinMode::INPUT;
  }
  i.level = hw_.read_level(pin) != 0;
  if (out)
    *out = i;
  return PinResult::OK;
}

std::vector<int> PinControl::usable_pins() const {
  std::vector<int> v;
  for (int p = 0; p <= 39; p++)
    if (check(p) == PinResult::OK)
      v.push_back(p);
  return v;
}

}  // namespace lin_bus_adapter
