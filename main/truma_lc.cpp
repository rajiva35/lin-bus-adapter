// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)
#include "truma_lc.h"

#include "esp_log.h"
#include "lba_text.h"

namespace lin_bus_adapter {

namespace {
constexpr const char *TAG = "bt";
}

void TrumaLcDevice::set_poll_s(long s) {
  poll_ms_ = static_cast<uint32_t>(s < 60 ? 60 : s > 3600 ? 3600 : s) * 1000u;
  // drei verpasste Messungen, mindestens wie bei den anderen Gassensoren
  const uint32_t stale = 3u * poll_ms_ + 120000u;
  set_stale_ms(stale > kStaleMs ? stale : kStaleMs);
}

void TrumaLcDevice::on_advert(const BtAdvert &a) {
  const int i = slot_of_mac(a.addr);
  if (i >= 0)
    set_rssi(static_cast<size_t>(i), a.rssi);
}

bool TrumaLcDevice::wants_connection(const BtAddr &peer) {
  const int i = slot_of_mac(peer);
  if (i < 0 || step_ != Step::IDLE)
    return false;
  return !scheduled_[i] || static_cast<int32_t>(clock() - next_ms_[i]) >= 0;
}

void TrumaLcDevice::on_connected(BtConn *c) {
  slot_ = slot_of_mac(c->peer());
  conn_ = c;
  start_ms_ = clock();
  step_ = Step::PASSWORD;
  if (slot_ >= 0)
    addr_[slot_] = c->peer();
  if (slot_ < 0 || !c->read_uuid(kLcUuidPassword))
    fail(start_ms_, step_reason());
}

const char *TrumaLcDevice::step_reason() const {
  if (step_ == Step::PASSWORD)
    return LBA_T_LC_R_PASSWORD;
  if (step_ == Step::READ)
    return LBA_T_LC_R_READ;
  return LBA_T_LC_R_TRIGGER;
}

void TrumaLcDevice::count_failure(size_t slot, const char *reason) {
  const std::string mac = bt_addr_str(addr_[slot]);
  ESP_LOGD(TAG, LBA_T_LC_LOG_FAIL, mac.c_str(), reason);
  if (fails_[slot] < kSilentFails)
    fails_[slot]++;
  if (fails_[slot] >= kSilentFails && !warned_[slot]) {
    warned_[slot] = true;
    ESP_LOGW(TAG, LBA_T_LC_LOG_SILENT, mac.c_str(), reason);
  }
}

void TrumaLcDevice::measured(size_t slot, const GasReading &r) {
  const std::string mac = bt_addr_str(addr_[slot]);
  const long mass = slot_mass_dg(slot);
  ok_ms_[slot] = clock();
  measured_[slot] = true;
  fails_[slot] = 0;
  if (warned_[slot]) {
    warned_[slot] = false;
    ESP_LOGI(TAG, LBA_T_LC_LOG_BACK, mac.c_str());
  }
  char m[32] = "?";
  if (mass >= 0)
    snprintf(m, sizeof(m), "%ld.%ld", mass / 10, mass % 10);
  ESP_LOGD(TAG, LBA_T_LC_LOG_VALUE, mac.c_str(), r.level_pm / 10, r.level_pm % 10, m, r.batt_pct, r.temp_c10 / 10);
}

void TrumaLcDevice::on_connect_failed(const BtAddr &peer) {
  const int i = slot_of_mac(peer);
  if (i < 0)
    return;
  addr_[i] = peer;
  count_failure(static_cast<size_t>(i), LBA_T_LC_R_CONNECT);
}

bool TrumaLcDevice::poll_info(const BtAddr &peer, uint32_t now, BtPollInfo *out) const {
  const int i = slot_of_mac(peer);
  if (i < 0)
    return false;
  out->measured = measured_[i];
  out->failed = fails_[i] != 0;
  // now kann wenige Millisekunden vor der gespeicherten Zeit liegen
  const int32_t age = static_cast<int32_t>(now - ok_ms_[i]);
  out->age_ms = measured_[i] && age > 0 ? static_cast<uint32_t>(age) : 0;
  const int32_t due = static_cast<int32_t>(next_ms_[i] - now);
  out->due_in_ms = scheduled_[i] && due > 0 ? static_cast<uint32_t>(due) : 0;
  return true;
}

void TrumaLcDevice::fail(uint32_t now, const char *reason) {
  if (slot_ >= 0) {
    count_failure(static_cast<size_t>(slot_), reason);
    next_ms_[slot_] = now + kRetryMs;
    scheduled_[slot_] = true;
  }
  step_ = Step::IDLE;
  slot_ = -1;
  BtConn *c = conn_;
  conn_ = nullptr;
  if (c != nullptr)
    c->close();
}

void TrumaLcDevice::on_gatt(const BtAddr &peer, bool ok, const uint8_t *data, size_t len) {
  if (step_ == Step::IDLE || conn_ == nullptr || !(conn_->peer() == peer))
    return;
  const uint32_t now = clock();
  if (!ok) {
    fail(now, step_reason());
    return;
  }
  if (step_ == Step::PASSWORD) {
    if (!lc_key(data, len, key_)) {
      fail(now, LBA_T_LC_R_PASSWORD);
      return;
    }
    step_ = Step::INIT;
    if (!conn_->write_uuid(kLcUuidTrigger, &kLcTriggerInit, 1))
      fail(now, step_reason());
  } else if (step_ == Step::INIT) {
    step_ = Step::GAP;
    step_ms_ = now;
  } else if (step_ == Step::GO) {
    step_ = Step::WAIT;
    step_ms_ = now;
  } else if (step_ == Step::READ) {
    GasReading r;
    if (!lc_decode(key_, data, len, &r)) {
      fail(now, LBA_T_LC_R_DECODE);
      return;
    }
    store(static_cast<size_t>(slot_), r);
    measured(static_cast<size_t>(slot_), r);
    next_ms_[slot_] = now + poll_ms_;
    scheduled_[slot_] = true;
    step_ = Step::IDLE;
    slot_ = -1;
    BtConn *c = conn_;
    conn_ = nullptr;
    c->close();
  }
}

void TrumaLcDevice::on_disconnected(const BtAddr &peer) {
  const int i = slot_of_mac(peer);
  if (step_ == Step::IDLE || i != slot_)
    return;  // nach einer fertigen oder abgebrochenen Messung
  conn_ = nullptr;
  fail(clock(), step_reason());
}

void TrumaLcDevice::tick(uint32_t now) {
  if (step_ == Step::IDLE)
    return;
  if (static_cast<uint32_t>(now - start_ms_) >= kSessionMs) {
    fail(now, step_reason());
  } else if (step_ == Step::GAP && static_cast<uint32_t>(now - step_ms_) >= kTriggerGapMs) {
    step_ = Step::GO;
    if (!conn_->write_uuid(kLcUuidTrigger, &kLcTriggerGo, 1))
      fail(now, step_reason());
  } else if (step_ == Step::WAIT && static_cast<uint32_t>(now - step_ms_) >= kMeasureWaitMs) {
    step_ = Step::READ;
    if (!conn_->read_uuid(kLcUuidMeasure))
      fail(now, step_reason());
  }
}

namespace {
BtDevice *lc_create() { return new TrumaLcDevice(); }
void lc_apply_poll(BtDevice *d, long s) { static_cast<TrumaLcDevice *>(static_cast<GasDevice *>(d))->set_poll_s(s); }
void lc_apply_pub(BtDevice *d, long s) { static_cast<GasDevice *>(d)->set_publish_interval_s(s); }
const BtSetting kSettings[] = {{"poll", TrumaLcDevice::kPollDefaultS, 60, 3600, LBA_T_CFG_H_LC_POLL, lc_apply_poll},
                               {"pub", GasDevice::kPublishMs / 1000, 1, 3600, LBA_T_CFG_H_GAS_PUB, lc_apply_pub}};
}  // namespace

const BtDeviceDesc &truma_lc_descriptor() {
  static const BtDeviceDesc d = [] {
    BtDeviceDesc x = gas_truma_lc_base_desc(kSettings, sizeof(kSettings) / sizeof(kSettings[0]), LBA_T_CFG_H_LC_MAC);
    x.kind = BtKind::POLL;
    x.create = lc_create;
    return x;
  }();
  return d;
}

}  // namespace lin_bus_adapter
