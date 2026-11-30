// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "dometic_fridge.h"

#include <algorithm>
#include <cstring>

namespace lin_bus_adapter {

using namespace dometic;

namespace {
constexpr const char *kSufPower = "power/set";
constexpr const char *kSufMode = "mode/set";
constexpr const char *kSufSetting = "setting/set";
}  // namespace

lin::Request DometicFridge::status_request() {
  lin::Request r;
  r.id = kIdStatus;
  r.type = lin::ReqType::SUBSCRIBE;
  r.checksum = lin::Checksum::ENHANCED;
  r.len = kFrameLen;
  return r;
}

lin::Request DometicFridge::control_request(const uint8_t data[8]) {
  lin::Request r;
  r.id = kIdControl;
  r.type = lin::ReqType::PUBLISH;
  r.checksum = lin::Checksum::ENHANCED;
  r.len = kFrameLen;
  memcpy(r.data, data, kFrameLen);
  return r;
}

void DometicFridge::add_result(const std::string &line) {
  if (results_.size() >= kMaxResults)
    results_.pop_front();
  results_.push_back(line);
}

void DometicFridge::finish_sources(std::vector<std::string> *src, const char *error) {
  for (const std::string &p : *src)
    add_result(error == nullptr ? "OK " + p : "ERROR " + p + ": " + error);
  src->clear();
}

void DometicFridge::finish_rs485(bool *flag, bool ok) {
  if (!*flag)
    return;
  *flag = false;
  if (!pending_rs485_)
    wstate_ = ok ? RS485_WS_OK : RS485_WS_FAILED;
}

void DometicFridge::handle_status(const lin::Result &r) {
  if (r.status == lin::Status::OK && r.len == kFrameLen) {
    st_ = decode_status(r.data);
    have_status_ = true;
    online_ = true;
    fails_ = 0;
    return;
  }
  if (fails_ < 255)
    fails_++;
  if (fails_ >= kOfflineAfter)
    online_ = false;
}

bool DometicFridge::next(uint32_t now_ms, lin::Slot *out) {
  std::lock_guard<std::mutex> lock(mu_);
  if (phase_ == Phase::WRITE) {
    *out = write_slot_;
    return true;
  }
  if (phase_ == Phase::PRE_READ) {
    *out = lin::Slot::single(status_request(), kPrioWrite, now_ms);
    return true;
  }
  if (pending_.any() && !online_) {  // zwischen Annahme und Start offline geworden
    finish_sources(&pending_src_, "offline");
    finish_rs485(&pending_rs485_, false);
    pending_ = Want();
  }
  if (pending_.any()) {
    phase_ = Phase::PRE_READ;
    *out = lin::Slot::single(status_request(), kPrioWrite, now_ms);
    return true;
  }
  if (!have_deadline_ || (int32_t) (now_ms - next_poll_ms_) >= 0) {
    *out = lin::Slot::single(status_request(), kPrioStatus, have_deadline_ ? next_poll_ms_ : now_ms);
    return true;
  }
  return false;
}

void DometicFridge::on_done(const lin::Slot &, const lin::Result *r, size_t n, uint32_t now_ms) {
  std::lock_guard<std::mutex> lock(mu_);
  if (n == 0)
    return;
  switch (phase_) {
    case Phase::IDLE:
      handle_status(r[0]);
      next_poll_ms_ = now_ms + kPollMs;
      have_deadline_ = true;
      return;
    case Phase::PRE_READ: {
      handle_status(r[0]);
      next_poll_ms_ = now_ms + kPollMs;
      have_deadline_ = true;
      active_ = pending_;
      active_src_ = pending_src_;
      active_rs485_ = pending_rs485_;
      pending_ = Want();
      pending_src_.clear();
      pending_rs485_ = false;
      phase_ = Phase::IDLE;
      if (r[0].status != lin::Status::OK) {
        finish_sources(&active_src_, "no status");
        finish_rs485(&active_rs485_, false);
        return;
      }
      target_ = make_target(st_, active_);
      if (target_reached(st_, target_)) {  // schon so: nichts schreiben
        finish_sources(&active_src_, nullptr);
        finish_rs485(&active_rs485_, true);
        return;
      }
      uint8_t sync_frame[8], plain_frame[8];
      build_control(st_, target_, true, sync_frame);
      build_control(st_, target_, false, plain_frame);
      write_slot_ = lin::Slot();
      write_slot_.count = 3;
      write_slot_.steps[0] = {control_request(sync_frame), 0};
      write_slot_.steps[1] = {control_request(plain_frame), kSettleMs};
      write_slot_.steps[2] = {status_request(), kSettleMs};
      write_slot_.priority = kPrioWrite;
      write_slot_.due_ms = now_ms;
      tries_ = 0;
      phase_ = Phase::WRITE;
      return;
    }
    case Phase::WRITE: {
      next_poll_ms_ = now_ms + kPollMs;
      have_deadline_ = true;
      tries_++;
      bool ok = false;
      if (n >= 3) {
        handle_status(r[2]);                       // bei Lesefehler bleibt st_ der Stand vor dem Schreiben: das Ziel ist dann nie erreicht
        ok = target_reached(st_, target_);
      }
      if (ok) {
        finish_sources(&active_src_, nullptr);
        finish_rs485(&active_rs485_, true);
        phase_ = Phase::IDLE;
      } else if (tries_ >= kWriteTries) {
        finish_sources(&active_src_, "not applied");
        finish_rs485(&active_rs485_, false);
        phase_ = Phase::IDLE;
      }
      return;  // sonst: derselbe Slot wird erneut gesendet
    }
  }
}

std::vector<std::string> DometicFridge::command_suffixes() const { return {kSufPower, kSufMode, kSufSetting}; }

void DometicFridge::on_command(const std::string &suffix, const std::string &payload) {
  Want w;
  bool valid = false;
  if (suffix == kSufPower) {
    bool on = false;
    valid = parse_onoff(payload, &on);
    w.has_power = true;
    w.power = on;
  } else if (suffix == kSufMode) {
    Mode m = Mode::PERFORMANCE;
    valid = parse_mode(payload, &m);
    w.has_mode = true;
    w.mode = m;
  } else if (suffix == kSufSetting) {
    uint8_t s = 0;
    valid = parse_step(payload, &s);
    w.has_step = true;
    w.step = s;
  } else {
    return;  // kein Befehl dieses Geräts
  }
  const std::string p = path(suffix);
  std::lock_guard<std::mutex> lock(mu_);
  if (!valid) {
    add_result("ERROR " + p + ": invalid value");
    return;
  }
  if (!online_) {
    add_result("ERROR " + p + ": offline");
    return;
  }
  pending_.merge(w);
  if (std::find(pending_src_.begin(), pending_src_.end(), p) == pending_src_.end())
    pending_src_.push_back(p);
}

void DometicFridge::collect(bool full, std::vector<MqttOut> *out) {
  std::lock_guard<std::mutex> lock(mu_);
  const std::string avail = online_ ? "online" : "offline";
  if (full || avail != last_avail_) {
    out->push_back({"availability", avail, true});
    last_avail_ = avail;
  }
  // Auch ohne je einen Status gelesen zu haben (Kühlschrank nicht erreichbar): "Online" = OFF und der Fehlertext müssen in HA sichtbar werden.
  {
    const std::string json = state_json(st_, online_);
    if (full || json != last_state_) {
      out->push_back({"state", json, true});
      last_state_ = json;
    }
  }
  while (!results_.empty()) {
    out->push_back({"command_result", results_.front(), false});
    results_.pop_front();
  }
}

uint8_t DometicFridge::rs485_write_state() const {
  std::lock_guard<std::mutex> lock(mu_);
  return wstate_;
}

uint8_t DometicFridge::rs485_read(uint8_t fn, uint16_t *value) {
  if (fn != kFnPower && fn != kFnMode && fn != kFnStep && fn != kFnStatus && fn != kFnError)
    return rs485_dev::UNKNOWN_FUNCTION;
  std::lock_guard<std::mutex> lock(mu_);
  if (!online_)  // keine veralteten Werte herausgeben (online_ ist erst nach einem gültigen Status wahr)
    return rs485_dev::OFFLINE;
  switch (fn) {
    case kFnPower: *value = st_.power_on ? 1 : 0; break;
    case kFnMode: *value = mode_to_rs485(st_.mode); break;
    case kFnStep: *value = st_.step; break;
    case kFnStatus: *value = status_word(st_); break;
    default: *value = st_.error_code; break;  // kFnError
  }
  return rs485_dev::OK;
}

uint8_t DometicFridge::rs485_write(uint8_t fn, uint8_t value) {
  Want w;
  switch (fn) {
    case kFnPower:
      if (value > 1)
        return rs485_dev::BAD_PARAM;
      w.has_power = true;
      w.power = value == 1;
      break;
    case kFnMode:
      w.has_mode = true;
      if (!rs485_to_mode(value, &w.mode))
        return rs485_dev::BAD_PARAM;
      break;
    case kFnStep:
      if (!step_valid(value))
        return rs485_dev::BAD_PARAM;
      w.has_step = true;
      w.step = value;
      break;
    case kFnStatus:
    case kFnError:
      return rs485_dev::BAD_PARAM;  // nur lesbar
    default:
      return rs485_dev::UNKNOWN_FUNCTION;
  }
  std::lock_guard<std::mutex> lock(mu_);
  if (!online_)
    return rs485_dev::OFFLINE;
  pending_.merge(w);
  pending_rs485_ = true;
  wstate_ = RS485_WS_RUNNING;  // sofort: der Client sieht nie das Ergebnis des vorigen Auftrags
  return rs485_dev::OK;
}

bool DometicFridge::online() const {
  std::lock_guard<std::mutex> lock(mu_);
  return online_;
}
bool DometicFridge::has_status() const {
  std::lock_guard<std::mutex> lock(mu_);
  return have_status_;
}
Status DometicFridge::status() const {
  std::lock_guard<std::mutex> lock(mu_);
  return st_;
}

namespace {
lin::MasterDevice *create() { return new DometicFridge(); }
MqttDevice *mqtt_of(lin::MasterDevice *d) { return static_cast<DometicFridge *>(d); }
Rs485Device *rs485_of(lin::MasterDevice *d) { return static_cast<DometicFridge *>(d); }
}  // namespace

const MasterDeviceDesc &dometic_rc10_desc() {
  static const MasterDeviceDesc d{DometicFridge::kId, DometicFridge::kName, DometicFridge::kVersion, DometicFridge::kProfile,
                                  DometicFridge::kFrameIds, &create, &dometic_rc10_discovery, &mqtt_of, DometicFridge::kRs485Id, &rs485_of};
  return d;
}

}  // namespace lin_bus_adapter
