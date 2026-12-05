// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "dometic_absorber.h"

namespace lin_bus_adapter {

using namespace dometic_absorber;

lin::Request DometicAbsorber::status_request() const {
  lin::Request r;
  r.id = kIdStatus;
  r.type = lin::ReqType::SUBSCRIBE;
  r.checksum = cs_;
  r.len = kFrameLen;
  return r;
}

bool DometicAbsorber::handle_status(const lin::Result &r) {
  if (r.status == lin::Status::OK && r.len == kFrameLen) {
    st_ = decode_status(r.data);
    have_status_ = true;
    online_ = true;
    fails_ = 0;
    cs_detected_ = true;
    return false;
  }
  bool flipped = false;
  if (r.status == lin::Status::CHECKSUM && !cs_detected_) {
    cs_ = cs_ == lin::Checksum::ENHANCED ? lin::Checksum::CLASSIC : lin::Checksum::ENHANCED;
    if (cs_flips_ < 255)
      cs_flips_++;
    flipped = true;
  }
  if (fails_ < 255)
    fails_++;
  if (fails_ >= kOfflineAfter)
    online_ = false;
  return flipped;
}

bool DometicAbsorber::next(uint32_t now_ms, lin::Slot *out) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!have_deadline_ || (int32_t) (now_ms - next_poll_ms_) >= 0) {
    *out = lin::Slot::single(status_request(), kPrioStatus, have_deadline_ ? next_poll_ms_ : now_ms);
    return true;
  }
  return false;
}

void DometicAbsorber::on_done(const lin::Slot &, const lin::Result *r, size_t n, uint32_t now_ms) {
  std::lock_guard<std::mutex> lock(mu_);
  if (n == 0)
    return;
  const bool flipped = handle_status(r[n - 1]);
  next_poll_ms_ = now_ms + ((flipped && cs_flips_ <= 2) ? kRetryMs : kPollMs);
  have_deadline_ = true;
}

void DometicAbsorber::collect(bool full, std::vector<MqttOut> *out) {
  std::lock_guard<std::mutex> lock(mu_);
  const std::string avail = online_ ? "online" : "offline";
  if (full || avail != last_avail_) {
    out->push_back({"availability", avail, true});
    last_avail_ = avail;
  }
  // Auch ohne je einen Status gelesen zu haben (Kühlschrank nicht erreichbar): "Online" = OFF und der Fehlertext müssen in HA sichtbar werden.
  const std::string json = state_json(st_, online_);
  if (full || json != last_state_) {
    out->push_back({"state", json, true});
    last_state_ = json;
  }
}

uint8_t DometicAbsorber::rs485_read(uint8_t fn, uint16_t *value) {
  if (fn != kFnPower && fn != kFnMode && fn != kFnLevel && fn != kFnSource && fn != kFnStatus && fn != kFnError)
    return rs485_dev::UNKNOWN_FUNCTION;
  std::lock_guard<std::mutex> lock(mu_);
  if (!online_)  // keine veralteten Werte herausgeben (online_ ist erst nach einem gültigen Status wahr)
    return rs485_dev::OFFLINE;
  switch (fn) {
    case kFnPower: *value = st_.power_on ? 1 : 0; break;
    case kFnMode: *value = mode_to_rs485(st_.mode); break;
    case kFnLevel: *value = st_.level; break;
    case kFnSource: *value = (uint8_t) st_.source; break;
    case kFnStatus: *value = status_word(st_); break;
    default: *value = st_.error_code; break;  // kFnError
  }
  return rs485_dev::OK;
}

uint8_t DometicAbsorber::rs485_write(uint8_t fn, uint8_t) {
  // Version 1 kann nur lesen: bekannte Funktionen sind nicht schreibbar, alle anderen gibt es nicht
  if (fn == kFnPower || fn == kFnMode || fn == kFnLevel || fn == kFnSource || fn == kFnStatus || fn == kFnError)
    return rs485_dev::BAD_PARAM;
  return rs485_dev::UNKNOWN_FUNCTION;
}

bool DometicAbsorber::online() const {
  std::lock_guard<std::mutex> lock(mu_);
  return online_;
}
bool DometicAbsorber::has_status() const {
  std::lock_guard<std::mutex> lock(mu_);
  return have_status_;
}
Status DometicAbsorber::status() const {
  std::lock_guard<std::mutex> lock(mu_);
  return st_;
}
bool DometicAbsorber::checksum_enhanced() const {
  std::lock_guard<std::mutex> lock(mu_);
  return cs_ == lin::Checksum::ENHANCED;
}

namespace {
lin::MasterDevice *create() { return new DometicAbsorber(); }
MqttDevice *mqtt_of(lin::MasterDevice *d) { return static_cast<DometicAbsorber *>(d); }
Rs485Device *rs485_of(lin::MasterDevice *d) { return static_cast<DometicAbsorber *>(d); }
}  // namespace

const MasterDeviceDesc &dometic_rm10_desc() {
  static const MasterDeviceDesc d{DometicAbsorber::kId, DometicAbsorber::kName, DometicAbsorber::kVersion, DometicAbsorber::kProfile,
                                  DometicAbsorber::kFrameIds, &create, &dometic_rm10_discovery, &mqtt_of, DometicAbsorber::kRs485Id, &rs485_of};
  return d;
}

}  // namespace lin_bus_adapter
