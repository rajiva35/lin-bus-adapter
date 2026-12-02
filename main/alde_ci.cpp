// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "alde_ci.h"

#include <algorithm>
#include <cstring>

namespace lin_bus_adapter {

using namespace alde;

namespace {
constexpr const char *kSufPanel = "panel/set";
constexpr const char *kSufSetpoint = "setpoint/set";
constexpr const char *kSufGas = "gas/set";
constexpr const char *kSufElectric = "electric/set";
constexpr const char *kSufWater = "water/set";
constexpr const char *kSufSetpoint2 = "setpoint2/set";
constexpr const char *kSufAcAuto = "ac_auto/set";
}  // namespace

AldeCi::AldeCi(Variant v, const char *id) : variant_(v), caps_(caps(v)), id_(id) {}

lin::Request AldeCi::status_request() {
  lin::Request r;
  r.id = kIdInfo;
  r.type = lin::ReqType::SUBSCRIBE;
  r.checksum = lin::Checksum::ENHANCED;
  r.len = kFrameLen;
  return r;
}

lin::Request AldeCi::control_request(const uint8_t data[8]) {
  lin::Request r;
  r.id = kIdControl;
  r.type = lin::ReqType::PUBLISH;
  r.checksum = lin::Checksum::ENHANCED;
  r.len = kFrameLen;
  memcpy(r.data, data, kFrameLen);
  return r;
}

lin::Request AldeCi::diag_request() const {
  lin::Request r;
  r.id = kIdDiag;
  r.type = lin::ReqType::PUBLISH;
  r.checksum = lin::Checksum::ENHANCED;  // wie das 3030-Referenzskript (nicht die klassische Prüfsumme der LIN-Diagnose)
  r.len = kFrameLen;
  build_diag(caps_, r.data);
  return r;
}

lin::Slot AldeCi::poll_slot(uint8_t prio, uint32_t due_ms) const {
  if (online_)
    return lin::Slot::single(status_request(), prio, due_ms);
  lin::Slot s;
  s.count = 2;
  s.steps[0] = {diag_request(), 0};
  s.steps[1] = {status_request(), kDiagSettleMs};
  s.priority = prio;
  s.due_ms = due_ms;
  return s;
}

void AldeCi::add_result(const std::string &line) {
  if (results_.size() >= kMaxResults)
    results_.pop_front();
  results_.push_back(line);
}

void AldeCi::finish_sources(std::vector<std::string> *src, const char *error) {
  for (const std::string &p : *src)
    add_result(error == nullptr ? "OK " + p : "ERROR " + p + ": " + error);
  src->clear();
}

void AldeCi::finish_rs485(bool *flag, bool ok) {
  if (!*flag)
    return;
  *flag = false;
  if (!pending_rs485_)  // ein neuerer RS485-Wunsch ist vorgemerkt: der Status bleibt "läuft"
    wstate_ = ok ? RS485_WS_OK : RS485_WS_FAILED;
}

void AldeCi::finish_all(const char *error) {
  finish_sources(&active_src_, error);
  finish_rs485(&active_rs485_, error == nullptr);
  phase_ = Phase::IDLE;
}

void AldeCi::handle_status(const lin::Result &r) {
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

bool AldeCi::next(uint32_t now_ms, lin::Slot *out) {
  std::lock_guard<std::mutex> lock(mu_);
  if (phase_ == Phase::WRITE) {
    *out = write_slot_;
    return true;
  }
  if (phase_ == Phase::VERIFY) {
    if ((int32_t) (now_ms - verify_due_ms_) < 0)
      return false;  // kSettleMs noch nicht um: der Bus bleibt für andere Geräte frei
    *out = lin::Slot::single(status_request(), kPrioWrite, verify_due_ms_);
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
    *out = poll_slot(kPrioStatus, have_deadline_ ? next_poll_ms_ : now_ms);
    return true;
  }
  return false;
}

void AldeCi::on_done(const lin::Slot &, const lin::Result *r, size_t n, uint32_t now_ms) {
  std::lock_guard<std::mutex> lock(mu_);
  if (n == 0)
    return;
  switch (phase_) {
    case Phase::IDLE:
      handle_status(r[n - 1]);  // bei Anmeldeframe + Status ist der Status der letzte Schritt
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
        finish_all("no status");
        return;
      }
      target_ = make_target(st_, active_, caps_);
      if (target_reached(st_, target_, caps_)) {  // schon so: nichts schreiben
        finish_all(nullptr);
        return;
      }
      uint8_t frame[8];
      build_control(st_, target_, frame);
      write_slot_ = lin::Slot::single(control_request(frame), kPrioWrite, now_ms);
      tries_ = 0;
      phase_ = Phase::WRITE;
      return;
    }
    case Phase::WRITE:
      tries_++;
      next_poll_ms_ = now_ms + kPollMs;
      have_deadline_ = true;
      if (r[0].status != lin::Status::OK) {  // Steuerframe nicht gesendet (Echo/UART): erneut, bis die Versuche aufgebraucht sind
        if (tries_ >= kWriteTries)
          finish_all("bus error");
        return;
      }
      verify_due_ms_ = now_ms + kSettleMs;
      phase_ = Phase::VERIFY;
      return;
    case Phase::VERIFY: {
      next_poll_ms_ = now_ms + kPollMs;
      have_deadline_ = true;
      handle_status(r[0]);  // bei Lesefehler bleibt st_ der Stand vor dem Schreiben: das Ziel ist dann nie erreicht
      const bool ok = r[0].status == lin::Status::OK && target_reached(st_, target_, caps_);
      if (ok)
        finish_all(nullptr);
      else if (tries_ >= kWriteTries)
        finish_all("not applied");
      else
        phase_ = Phase::WRITE;  // derselbe Frame noch einmal
      return;
    }
  }
}

std::vector<std::string> AldeCi::command_suffixes() const {
  std::vector<std::string> v = {kSufPanel, kSufSetpoint, kSufGas, kSufElectric, kSufWater};
  if (caps_.zone2)
    v.push_back(kSufSetpoint2);
  if (caps_.ac_auto)
    v.push_back(kSufAcAuto);
  return v;
}

void AldeCi::on_command(const std::string &suffix, const std::string &payload) {
  Want w;
  bool valid = false;
  if (suffix == kSufPanel) {
    bool on = false;
    valid = parse_onoff(payload, &on);
    w.has_panel = true;
    w.panel = on;
  } else if (suffix == kSufSetpoint) {
    int16_t x = 0;
    valid = parse_setpoint(payload, &x);
    w.has_set1 = true;
    w.set1_x10 = x;
  } else if (suffix == kSufGas) {
    bool on = false;
    valid = parse_onoff(payload, &on);
    w.has_gas = true;
    w.gas = on;
  } else if (suffix == kSufElectric) {
    uint8_t kw = 0;
    valid = parse_kw(payload, &kw);
    w.has_kw = true;
    w.kw = kw;
  } else if (suffix == kSufWater) {
    Water m = Water::OFF;
    valid = parse_water(payload, &m);
    w.has_water = true;
    w.water = m;
  } else if (suffix == kSufSetpoint2 && caps_.zone2) {
    int16_t x = 0;
    valid = parse_setpoint(payload, &x);
    w.has_set2 = true;
    w.set2_x10 = x;
  } else if (suffix == kSufAcAuto && caps_.ac_auto) {
    bool on = false;
    valid = parse_onoff(payload, &on);
    w.has_ac_auto = true;
    w.ac_auto = on;
  } else {
    return;  // kein Befehl dieses Geräts
  }
  const std::string p = path(suffix);
  std::lock_guard<std::mutex> lock(mu_);
  if (!valid) {
    add_result("ERROR " + p + ": invalid value");
    return;
  }
  if (!w.restrict_to(caps_)) {
    add_result("ERROR " + p + ": not supported");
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

void AldeCi::collect(bool full, std::vector<MqttOut> *out) {
  std::lock_guard<std::mutex> lock(mu_);
  const std::string avail = online_ ? "online" : "offline";
  if (full || avail != last_avail_) {
    out->push_back({"availability", avail, true});
    last_avail_ = avail;
  }
  {
    const std::string json = state_json(st_, online_, caps_);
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

uint8_t AldeCi::rs485_write_state() const {
  std::lock_guard<std::mutex> lock(mu_);
  return wstate_;
}

uint8_t AldeCi::rs485_read(uint8_t fn, uint16_t *value) {
  const bool known = fn == kFnPanel || fn == kFnSetpoint || fn == kFnGas || fn == kFnPower || fn == kFnWater || fn == kFnStatus ||
                     (caps_.zone2 && fn == kFnSetpoint2) || (caps_.ac_auto && fn == kFnAcAuto);
  if (!known)
    return rs485_dev::UNKNOWN_FUNCTION;
  std::lock_guard<std::mutex> lock(mu_);
  if (!online_)
    return rs485_dev::OFFLINE;
  Status s = st_;
  if (s.water == Water::AUTO && !caps_.water_auto)
    s.water = Water::NORMAL;
  auto sp = [](const Temp &t) -> uint16_t { return t.valid() ? (uint16_t) ((t.x10 - 50) / 5) : (uint16_t) 0xFFFF; };
  switch (fn) {
    case kFnPanel: *value = s.panel_on ? 1 : 0; break;
    case kFnSetpoint: *value = sp(s.zone1_set); break;
    case kFnGas: *value = s.gas_on ? 1 : 0; break;
    case kFnPower: *value = s.electric_kw; break;
    case kFnWater: *value = (uint16_t) s.water; break;
    case kFnSetpoint2: *value = sp(s.zone2_set); break;
    case kFnAcAuto: *value = s.ac_auto ? 1 : 0; break;
    default: *value = status_word(s); break;  // kFnStatus
  }
  return rs485_dev::OK;
}

uint8_t AldeCi::rs485_write(uint8_t fn, uint8_t value) {
  Want w;
  switch (fn) {
    case kFnPanel:
      if (value > 1) return rs485_dev::BAD_PARAM;
      w.has_panel = true;
      w.panel = value == 1;
      break;
    case kFnSetpoint:
      if (value > 50) return rs485_dev::BAD_PARAM;
      w.has_set1 = true;
      w.set1_x10 = (int16_t) (50 + value * 5);
      break;
    case kFnGas:
      if (value > 1) return rs485_dev::BAD_PARAM;
      w.has_gas = true;
      w.gas = value == 1;
      break;
    case kFnPower:
      if (value > 3) return rs485_dev::BAD_PARAM;
      w.has_kw = true;
      w.kw = value;
      break;
    case kFnWater:
      if (value > 3) return rs485_dev::BAD_PARAM;
      w.has_water = true;
      w.water = (Water) value;
      if (!w.restrict_to(caps_)) return rs485_dev::BAD_PARAM;  // Auto gibt es nur bei der 3020
      break;
    case kFnStatus:
      return rs485_dev::BAD_PARAM;  // nur lesbar
    case kFnSetpoint2:
      if (!caps_.zone2) return rs485_dev::UNKNOWN_FUNCTION;
      if (value > 50) return rs485_dev::BAD_PARAM;
      w.has_set2 = true;
      w.set2_x10 = (int16_t) (50 + value * 5);
      break;
    case kFnAcAuto:
      if (!caps_.ac_auto) return rs485_dev::UNKNOWN_FUNCTION;
      if (value > 1) return rs485_dev::BAD_PARAM;
      w.has_ac_auto = true;
      w.ac_auto = value == 1;
      break;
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

bool AldeCi::online() const {
  std::lock_guard<std::mutex> lock(mu_);
  return online_;
}
bool AldeCi::has_status() const {
  std::lock_guard<std::mutex> lock(mu_);
  return have_status_;
}
Status AldeCi::status() const {
  std::lock_guard<std::mutex> lock(mu_);
  return st_;
}

namespace {
lin::MasterDevice *create3020() { return new AldeCi(Variant::A3020, AldeCi::kId3020); }
lin::MasterDevice *create3030p() { return new AldeCi(Variant::A3030P, AldeCi::kId3030P); }
MqttDevice *mqtt_of(lin::MasterDevice *d) { return static_cast<AldeCi *>(d); }
Rs485Device *rs485_of(lin::MasterDevice *d) { return static_cast<AldeCi *>(d); }
}  // namespace

const MasterDeviceDesc &alde_3020_desc() {
  static const MasterDeviceDesc d{AldeCi::kId3020, AldeCi::kName3020, AldeCi::kVersion, AldeCi::kProfile, AldeCi::kFrameIds, &create3020,
                                  &alde_3020_discovery, &mqtt_of, AldeCi::kRs485Id3020, &rs485_of};
  return d;
}

const MasterDeviceDesc &alde_3030p_desc() {
  static const MasterDeviceDesc d{AldeCi::kId3030P, AldeCi::kName3030P, AldeCi::kVersion, AldeCi::kProfile, AldeCi::kFrameIds, &create3030p,
                                  &alde_3030p_discovery, &mqtt_of, AldeCi::kRs485Id3030P, &rs485_of};
  return d;
}

}  // namespace lin_bus_adapter
