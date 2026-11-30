// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "boot_guard.h"

namespace lin_bus_adapter {

void BootGuard::write_(uint8_t v) {
  if (v == stored_)
    return;
  if (store_ && store_->write_count(v))
    stored_ = v;
}

bool BootGuard::begin(bool crash) {
  safe_ = false;
  count_ = 0;
  if (limit_ <= 0 || store_ == nullptr)
    return false;
  uint8_t c = 0;
  if (!store_->read_count(&c))
    c = 0;
  stored_ = c;
  if (!crash) {
    write_(0);
    return false;
  }
  const int n = c < 255 ? c + 1 : 255;
  count_ = n;
  if (n >= limit_) {
    safe_ = true;
    write_(0);  // der Safe Mode gilt nur für diesen Start
    return true;
  }
  write_(static_cast<uint8_t>(n));
  return false;
}

void BootGuard::stable() {
  if (limit_ <= 0 || store_ == nullptr)
    return;
  write_(0);
}

}  // namespace lin_bus_adapter
