// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "thetford_fridge.h"

#include <algorithm>
#include <cstring>

namespace lin_bus_adapter {

using namespace thetford;

namespace {
constexpr const char *kSufPower = "power/set";
constexpr const char *kSufNight = "night/set";
constexpr const char *kSufFridge = "fridge_level/set";
constexpr const char *kSufFreezer = "freezer_level/set";
constexpr const char *kSufMode = "mode/set";
constexpr const char *kSufDoor = "door_heater/set";
}  // namespace

ThetfordFridge::ThetfordFridge(Variant v, const char *id) : variant_(v), caps_(caps(v)), id_(id) {}

lin::Request ThetfordFridge::status_request() const {
  lin::Request r;
  r.id = kIdStatus;
  r.type = lin::ReqType::SUBSCRIBE;
  r.checksum = cs_;
  r.len = kFrameLen;
  return r;
}

lin::Request ThetfordFridge::control_request(const uint8_t data[8]) const {
  lin::Request r;
  r.id = kIdControl;
  r.type = lin::ReqType::PUBLISH;
  r.checksum = cs_;
  r.len = kFrameLen;
  memcpy(r.data, data, kFrameLen);
  return r;
}

lin::Request ThetfordFridge::wake_request() {
  lin::Request r;
  r.id = kIdWake;
  r.type = lin::ReqType::HEADER_ONLY;
  return r;
}

lin::Slot ThetfordFridge::poll_slot(uint8_t prio, uint32_t due_ms) const {
  if (online_)
    return lin::Slot::single(status_request(), prio, due_ms);
  lin::Slot s;
  s.count = 2;
  s.steps[0] = {wake_request(), 0};
  s.steps[1] = {status_request(), kWakeMs};
  s.priority = prio;
  s.due_ms = due_ms;
  return s;
}

void ThetfordFridge::add_result(const std::string &line) {
  if (results_.size() >= kMaxResults)
    results_.pop_front();
  results_.push_back(line);
}

void ThetfordFridge::finish_sources(std::vector<std::string> *src, const char *error) {
  for (const std::string &p : *src)
    add_result(error == nullptr ? "OK " + p : "ERROR " + p + ": " + error);
  src->clear();
}

void ThetfordFridge::finish_rs485(bool *flag, bool ok) {
  if (!*flag)
    return;
  *flag = false;
  if (!pending_rs485_)  // ein neuerer RS485-Wunsch ist vorgemerkt: der Status bleibt "läuft"
    wstate_ = ok ? RS485_WS_OK : RS485_WS_FAILED;
}

void ThetfordFridge::finish_all(const char *error) {
  finish_sources(&active_src_, error);
  finish_rs485(&active_rs485_, error == nullptr);
  phase_ = Phase::IDLE;
}

bool ThetfordFridge::handle_status(const lin::Result &r) {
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

bool ThetfordFridge::next(uint32_t now_ms, lin::Slot *out) {
  std::lock_guard<std::mutex> lock(mu_);
  if (phase_ == Phase::WRITE) {
    *out = write_slot_;
    return true;
  }
  if (phase_ == Phase::VERIFY) {
    if ((int32_t) (now_ms - verify_due_ms_) < 0)
      return false;  // kVerifyMs noch nicht um: der Bus bleibt für andere Geräte frei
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

void ThetfordFridge::on_done(const lin::Slot &, const lin::Result *r, size_t n, uint32_t now_ms) {
  std::lock_guard<std::mutex> lock(mu_);
  if (n == 0)
    return;
  switch (phase_) {
    case Phase::IDLE: {
      const bool flipped = handle_status(r[n - 1]);  // bei Weckheader + Status ist der Status der letzte Schritt
      next_poll_ms_ = now_ms + ((flipped && cs_flips_ <= 2) ? kRetryMs : kPollMs);
      have_deadline_ = true;
      return;
    }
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
      if (target_reached(st_, target_)) {  // schon so: nichts schreiben
        finish_all(nullptr);
        return;
      }
      uint8_t frame[8];
      build_control(target_, frame);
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
      verify_due_ms_ = now_ms + kVerifyMs;
      phase_ = Phase::VERIFY;
      return;
    case Phase::VERIFY: {
      next_poll_ms_ = now_ms + kPollMs;
      have_deadline_ = true;
      handle_status(r[0]);  // bei Lesefehler bleibt st_ der Stand vor dem Schreiben: das Ziel ist dann nie erreicht
      const bool ok = r[0].status == lin::Status::OK && target_reached(st_, target_);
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

bool ThetfordFridge::night_needs_power(const Want &w) const {
  if (!(w.has_night && w.night))
    return false;
  Want m = pending_;
  m.merge(w);
  const bool on = m.has_power ? m.power : (m.has_mode ? true : st_.power_on);
  return !on;
}

std::vector<std::string> ThetfordFridge::command_suffixes() const {
  std::vector<std::string> v = {kSufPower, kSufNight, kSufFridge, kSufFreezer};
  if (caps_.mode_select)
    v.push_back(kSufMode);
  if (caps_.door_heater)
    v.push_back(kSufDoor);
  return v;
}

void ThetfordFridge::on_command(const std::string &suffix, const std::string &payload) {
  Want w;
  bool valid = false;
  if (suffix == kSufPower) {
    bool on = false;
    valid = parse_onoff(payload, &on);
    w.has_power = true;
    w.power = on;
  } else if (suffix == kSufNight) {
    bool on = false;
    valid = parse_onoff(payload, &on);
    w.has_night = true;
    w.night = on;
  } else if (suffix == kSufFridge) {
    uint8_t l = 0;
    valid = parse_level(payload, &l);
    w.has_fridge = true;
    w.fridge = l;
  } else if (suffix == kSufFreezer) {
    uint8_t l = 0;
    valid = parse_level(payload, &l);
    w.has_freezer = true;
    w.freezer = l;
  } else if (suffix == kSufMode && caps_.mode_select) {
    Mode m = Mode::AUTO;
    valid = parse_mode(payload, &m);
    if (m == Mode::OFF) {  // "off" ist Ausschalten
      w.has_power = true;
      w.power = false;
    } else {
      w.has_mode = true;
      w.mode = m;
    }
  } else if (suffix == kSufDoor && caps_.door_heater) {
    bool on = false;
    valid = parse_onoff(payload, &on);
    w.has_door = true;
    w.door = on;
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
  if (night_needs_power(w)) {
    add_result("ERROR " + p + ": fridge is off");
    return;
  }
  pending_.merge(w);
  if (std::find(pending_src_.begin(), pending_src_.end(), p) == pending_src_.end())
    pending_src_.push_back(p);
}

void ThetfordFridge::collect(bool full, std::vector<MqttOut> *out) {
  std::lock_guard<std::mutex> lock(mu_);
  const std::string avail = online_ ? "online" : "offline";
  if (full || avail != last_avail_) {
    out->push_back({"availability", avail, true});
    last_avail_ = avail;
  }
  // Auch ohne je einen Status gelesen zu haben (Kühlschrank nicht erreichbar): "Online" = OFF und der Fehlertext müssen in HA sichtbar werden.
  {
    const std::string json = state_json(variant_, st_, online_);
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

uint8_t ThetfordFridge::rs485_write_state() const {
  std::lock_guard<std::mutex> lock(mu_);
  return wstate_;
}

uint8_t ThetfordFridge::rs485_read(uint8_t fn, uint16_t *value) {
  const bool known = fn == kFnPower || fn == kFnNight || fn == kFnFridge || fn == kFnFreezer || fn == kFnStatus || fn == kFnError || fn == kFnVoltage ||
                     (caps_.mode_select && fn == kFnMode) || (caps_.door_heater && fn == kFnDoor) || (caps_.ac_voltage && fn == kFnAcVolt);
  if (!known)
    return rs485_dev::UNKNOWN_FUNCTION;
  std::lock_guard<std::mutex> lock(mu_);
  if (!online_)  // keine veralteten Werte herausgeben (online_ ist erst nach einem gültigen Status wahr)
    return rs485_dev::OFFLINE;
  switch (fn) {
    case kFnPower: *value = st_.power_on ? 1 : 0; break;
    case kFnNight: *value = st_.night ? 1 : 0; break;
    case kFnFridge: *value = st_.fridge_level; break;
    case kFnFreezer: *value = st_.freezer_level; break;
    case kFnStatus: *value = status_word(st_, caps_); break;
    case kFnError: *value = st_.error_code; break;
    case kFnVoltage: *value = st_.dc_volt_x10; break;
    case kFnMode: *value = mode_to_rs485(st_.mode); break;
    case kFnDoor: *value = st_.door_heater ? 1 : 0; break;
    default: *value = st_.ac_volt; break;  // kFnAcVolt
  }
  return rs485_dev::OK;
}

uint8_t ThetfordFridge::rs485_write(uint8_t fn, uint8_t value) {
  Want w;
  switch (fn) {
    case kFnPower:
      if (value > 1) return rs485_dev::BAD_PARAM;
      w.has_power = true;
      w.power = value == 1;
      break;
    case kFnNight:
      if (value > 1) return rs485_dev::BAD_PARAM;
      w.has_night = true;
      w.night = value == 1;
      break;
    case kFnFridge:
      if (!level_valid(value)) return rs485_dev::BAD_PARAM;
      w.has_fridge = true;
      w.fridge = value;
      break;
    case kFnFreezer:
      if (!level_valid(value)) return rs485_dev::BAD_PARAM;
      w.has_freezer = true;
      w.freezer = value;
      break;
    case kFnMode: {
      if (!caps_.mode_select) return rs485_dev::UNKNOWN_FUNCTION;
      Mode m = Mode::OFF;
      if (!rs485_to_mode(value, &m)) return rs485_dev::BAD_PARAM;
      if (m == Mode::OFF) {
        w.has_power = true;
        w.power = false;
      } else {
        w.has_mode = true;
        w.mode = m;
      }
      break;
    }
    case kFnDoor:
      if (!caps_.door_heater) return rs485_dev::UNKNOWN_FUNCTION;
      if (value > 1) return rs485_dev::BAD_PARAM;
      w.has_door = true;
      w.door = value == 1;
      break;
    case kFnStatus:
    case kFnError:
    case kFnVoltage:
      return rs485_dev::BAD_PARAM;  // nur lesbar
    case kFnAcVolt:
      return caps_.ac_voltage ? rs485_dev::BAD_PARAM : rs485_dev::UNKNOWN_FUNCTION;  // nur lesbar (N4000)
    default:
      return rs485_dev::UNKNOWN_FUNCTION;
  }
  std::lock_guard<std::mutex> lock(mu_);
  if (!online_)
    return rs485_dev::OFFLINE;
  if (night_needs_power(w))
    return rs485_dev::BAD_PARAM;
  pending_.merge(w);
  pending_rs485_ = true;
  wstate_ = RS485_WS_RUNNING;  // sofort: der Client sieht nie das Ergebnis des vorigen Auftrags
  return rs485_dev::OK;
}

bool ThetfordFridge::online() const {
  std::lock_guard<std::mutex> lock(mu_);
  return online_;
}
bool ThetfordFridge::has_status() const {
  std::lock_guard<std::mutex> lock(mu_);
  return have_status_;
}
Status ThetfordFridge::status() const {
  std::lock_guard<std::mutex> lock(mu_);
  return st_;
}
bool ThetfordFridge::checksum_enhanced() const {
  std::lock_guard<std::mutex> lock(mu_);
  return cs_ == lin::Checksum::ENHANCED;
}

namespace {
lin::MasterDevice *create_t2000() { return new ThetfordFridge(Variant::T2000, ThetfordFridge::kIdT2000); }
lin::MasterDevice *create_n4000() { return new ThetfordFridge(Variant::N4000, ThetfordFridge::kIdN4000); }
MqttDevice *mqtt_of(lin::MasterDevice *d) { return static_cast<ThetfordFridge *>(d); }
Rs485Device *rs485_of(lin::MasterDevice *d) { return static_cast<ThetfordFridge *>(d); }
}  // namespace

const MasterDeviceDesc &thetford_t2000_desc() {
  static const MasterDeviceDesc d{ThetfordFridge::kIdT2000, ThetfordFridge::kNameT2000, ThetfordFridge::kVersion, ThetfordFridge::kProfile,
                                  ThetfordFridge::kFrameIds, &create_t2000, &thetford_t2000_discovery, &mqtt_of, ThetfordFridge::kRs485IdT2000, &rs485_of};
  return d;
}

const MasterDeviceDesc &thetford_n4000_desc() {
  static const MasterDeviceDesc d{ThetfordFridge::kIdN4000, ThetfordFridge::kNameN4000, ThetfordFridge::kVersion, ThetfordFridge::kProfile,
                                  ThetfordFridge::kFrameIds, &create_n4000, &thetford_n4000_discovery, &mqtt_of, ThetfordFridge::kRs485IdN4000, &rs485_of};
  return d;
}

}  // namespace lin_bus_adapter
