// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)
#include "truma_lc.h"

#include "lba_text.h"

namespace lin_bus_adapter {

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
  if (slot_ < 0 || !c->read_uuid(kLcUuidPassword))
    fail(start_ms_);
}

void TrumaLcDevice::fail(uint32_t now) {
  if (slot_ >= 0) {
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
    fail(now);
    return;
  }
  if (step_ == Step::PASSWORD) {
    step_ = Step::INIT;
    if (!lc_key(data, len, key_) || !conn_->write_uuid(kLcUuidTrigger, &kLcTriggerInit, 1))
      fail(now);
  } else if (step_ == Step::INIT) {
    step_ = Step::GAP;
    step_ms_ = now;
  } else if (step_ == Step::GO) {
    step_ = Step::WAIT;
    step_ms_ = now;
  } else if (step_ == Step::READ) {
    GasReading r;
    if (!lc_decode(key_, data, len, &r)) {
      fail(now);
      return;
    }
    store(static_cast<size_t>(slot_), r);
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
  fail(clock());
}

void TrumaLcDevice::tick(uint32_t now) {
  if (step_ == Step::IDLE)
    return;
  if (static_cast<uint32_t>(now - start_ms_) >= kSessionMs) {
    fail(now);
  } else if (step_ == Step::GAP && static_cast<uint32_t>(now - step_ms_) >= kTriggerGapMs) {
    step_ = Step::GO;
    if (!conn_->write_uuid(kLcUuidTrigger, &kLcTriggerGo, 1))
      fail(now);
  } else if (step_ == Step::WAIT && static_cast<uint32_t>(now - step_ms_) >= kMeasureWaitMs) {
    step_ = Step::READ;
    if (!conn_->read_uuid(kLcUuidMeasure))
      fail(now);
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
