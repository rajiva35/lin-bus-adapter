// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "update_mode.h"

#include <cstring>

#include "adapter_discovery.h"
#include "lba_text.h"

namespace lin_bus_adapter {

namespace {
constexpr uint32_t kMagic = 0x4C425550;  // "LBUP"
constexpr uint32_t kRequest = 1, kFailure = 2;

uint32_t checksum(const UpdateRecord &r) {
  uint32_t h = 2166136261u;
  const uint8_t *p = reinterpret_cast<const uint8_t *>(&r);
  for (size_t i = 0; i < offsetof(UpdateRecord, check); i++)
    h = (h ^ p[i]) * 16777619u;
  return h;
}

void store(UpdateRecord *r, uint32_t kind, bool mqtt, const std::string &message) {
  memset(r, 0, sizeof(*r));
  r->magic = kMagic;
  r->kind = kind;
  r->mqtt = mqtt ? 1 : 0;
  strncpy(r->message, message.c_str(), sizeof(r->message) - 1);
  r->check = checksum(*r);
}
}  // namespace

void update_store_request(UpdateRecord *r, bool mqtt) { store(r, kRequest, mqtt, ""); }
void update_store_failure(UpdateRecord *r, const std::string &message) { store(r, kFailure, false, message); }
void update_clear(UpdateRecord *r) { memset(r, 0, sizeof(*r)); }

UpdateBoot update_take(UpdateRecord *r, bool ram_kept, bool planned) {
  UpdateBoot b;
  if (ram_kept && r->magic == kMagic && r->check == checksum(*r)) {
    if (r->kind == kRequest && planned) {
      b.run = true;
      b.mqtt = r->mqtt != 0;
      update_store_failure(r, LBA_T_UPD_INTERRUPTED);
      return b;
    }
    if (r->kind == kFailure) {
      r->message[sizeof(r->message) - 1] = 0;
      b.failure = r->message;
    }
  }
  update_clear(r);
  return b;
}

void UpdateRun::fail(uint32_t now, const std::string &why) {
  if (phase_ == Phase::REPORT)
    return;
  failure_ = why;
  phase_ = Phase::REPORT;
  since_ = now;
}

UpdateRun::Action UpdateRun::step(uint32_t now, bool wifi, bool mqtt_connected, const OtaStatus &ota, bool busy) {
  if (phase_ == Phase::WIFI) {
    if (wifi) {
      phase_ = Phase::MQTT;
      since_ = now;
    } else if (now - since_ >= kWifiWaitMs) {
      fail(now, LBA_T_UPD_NO_WIFI);
    }
  }
  if (phase_ == Phase::MQTT && (!mqtt_ || mqtt_connected || now - since_ >= kMqttWaitMs)) {
    phase_ = Phase::RUNNING;
    return Action::START;
  }
  if (phase_ == Phase::RUNNING) {
    if (ota.state == OtaState::FAILED) {
      fail(now, ota.message);
    } else if (ota.state == OtaState::IDLE && !busy) {
      fail(now, LBA_T_UPD_CANCELLED);
    } else if (ota.state != OtaState::REBOOTING && now - begin_ >= kTotalMs) {
      phase_ = Phase::CANCELLING;
      since_ = now;
      return Action::CANCEL;
    }
  }
  if (phase_ == Phase::CANCELLING && (!busy || now - since_ >= kCancelWaitMs))
    fail(now, LBA_T_UPD_TIMEOUT);
  if (phase_ == Phase::REPORT && now - since_ >= kReportMs)
    return Action::RESTART;
  return Action::NONE;
}

bool UpdateMqtt::send_(const std::string &key, const std::string &value, std::string *sent) {
  if (*sent == value && !value.empty())
    return true;
  if (!t_->publish(base_ + key, value, 1, true))
    return false;
  *sent = value;
  return true;
}

void UpdateMqtt::loop(const std::string &state, int percent, const std::string &message) {
  if (connected_event_.exchange(false)) {  // nach jedem Verbinden alles erneut
    subscribed_ = false;
    online_.clear();
    state_.clear();
    percent_.clear();
    message_.clear();
  }
  if (!t_->connected())
    return;
  if (!subscribed_)
    subscribed_ = t_->subscribe(ota_cancel_topic(base_), 1);
  cmds_->dispatch();
  send_("/status", "online", &online_);
  send_("/info/ota", state, &state_);
  send_("/info/ota_progress", std::to_string(percent), &percent_);
  send_("/info/ota_message", message, &message_);
}

}  // namespace lin_bus_adapter
