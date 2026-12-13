// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "truma_rs485.h"

namespace lin_bus_adapter {

namespace truma_rs485 {

bool is_aircon_fn(uint8_t fn) { return fn >= FN_AC_MODE && fn <= FN_AC_LIGHT; }

bool is_timer_fn(uint8_t fn) { return fn == FN_TIMER_START || fn == FN_TIMER_STOP || (fn >= FN_TIMER_ROOM && fn <= FN_TIMER_ACTIVE); }

bool is_known_fn(uint8_t fn) {
  return (fn >= FN_ROOM_TARGET && fn <= FN_POWER) || (fn >= FN_AC_MODE && fn <= FN_AC_LIGHT) || is_timer_fn(fn);
}

bool is_writable_fn(uint8_t fn) {
  switch (fn) {
    case FN_ROOM_TARGET:
    case FN_FAN:
    case FN_WATER:
    case FN_MIX:
    case FN_AC_MODE:
    case FN_AC_VENT:
    case FN_AC_TARGET:
    case FN_AC_LIGHT:
    case FN_TIMER_START:
    case FN_TIMER_STOP:
    case FN_TIMER_ROOM:
    case FN_TIMER_FAN:
    case FN_TIMER_WATER:
    case FN_TIMER_MIX:
    case FN_TIMER_ACTIVE: return true;
    default: return false;
  }
}

bool value_valid(uint8_t fn, uint8_t v) {
  switch (fn) {
    case FN_ROOM_TARGET: return v == 0 || (v >= 5 && v <= 30);
    case FN_FAN:
    case FN_WATER: return v <= 3;
    case FN_MIX:
    case FN_AC_MODE:
    case FN_AC_VENT: return v <= 4;
    case FN_AC_TARGET: return v == 0 || (v >= 16 && v <= 31);
    case FN_AC_LIGHT: return v <= 5;
    case FN_TIMER_ROOM: return v == 0 || (v >= 5 && v <= 30);
    case FN_TIMER_FAN: return v >= 1 && v <= 3;
    case FN_TIMER_WATER: return v <= 3;
    case FN_TIMER_MIX: return v <= 4;
    case FN_TIMER_ACTIVE: return v <= 1;
    default: return false;
  }
}

bool value_valid16(uint8_t fn, uint16_t v) {
  switch (fn) {
    case FN_TIMER_START:
    case FN_TIMER_STOP: return v <= 1439;  // 23:59
    default: return false;
  }
}

}  // namespace truma_rs485

using namespace truma_rs485;

void TrumaRs485::set_online(bool online) {
  std::lock_guard<std::mutex> l(mu_);
  if (!online) {  // keine veralteten Werte: der nächste Statusframe nach der Verbindung füllt sie wieder
    heater_valid_ = false;
    ac_valid_ = false;
    timer_valid_ = false;
  }
  online_ = online;
}

void TrumaRs485::set_bus_fault(bool fault) {
  std::lock_guard<std::mutex> l(mu_);
  fault_ = fault;
}

void TrumaRs485::set_aircon_present(bool present) {
  std::lock_guard<std::mutex> l(mu_);
  ac_present_ = present;
}

void TrumaRs485::set_heater(const Heater &h) {
  std::lock_guard<std::mutex> l(mu_);
  heater_ = h;
  heater_valid_ = true;
}

void TrumaRs485::set_aircon(const Aircon &a) {
  std::lock_guard<std::mutex> l(mu_);
  ac_ = a;
  ac_valid_ = true;
}

void TrumaRs485::set_timer(const Timer &t) {
  std::lock_guard<std::mutex> l(mu_);
  timer_ = t;
  timer_valid_ = true;
}

bool TrumaRs485::rs485_online() const {
  std::lock_guard<std::mutex> l(mu_);
  return online_;
}

bool TrumaRs485::rs485_bus_fault() const {
  std::lock_guard<std::mutex> l(mu_);
  return fault_;
}

uint8_t TrumaRs485::rs485_write_state() const {
  std::lock_guard<std::mutex> l(mu_);
  return write_state_;
}

uint8_t TrumaRs485::rs485_read(uint8_t fn, uint16_t *value) {
  if (!is_known_fn(fn))
    return rs485_dev::UNKNOWN_FUNCTION;
  std::lock_guard<std::mutex> l(mu_);
  if (!online_)
    return rs485_dev::OFFLINE;
  if (is_aircon_fn(fn)) {
    if (!ac_present_)
      return rs485_dev::UNKNOWN_FUNCTION;  // keine Klimaanlage gemeldet
    if (!ac_valid_)
      return rs485_dev::OFFLINE;
  } else if (is_timer_fn(fn)) {
    if (!timer_valid_)
      return rs485_dev::OFFLINE;  // Timer-Status noch nicht empfangen
  } else if (!heater_valid_) {
    return rs485_dev::OFFLINE;
  }
  uint16_t v = 0;
  switch (fn) {
    case FN_ROOM_TARGET: v = heater_.room_target; break;
    case FN_FAN: v = heater_.fan; break;
    case FN_WATER: v = heater_.water; break;
    case FN_MIX: v = heater_.mix; break;
    case FN_STATUS:
      v = static_cast<uint16_t>((heater_.room_active ? BIT_ROOM_ACTIVE : 0) | (heater_.water_active ? BIT_WATER_ACTIVE : 0) |
                                (heater_.has_error ? BIT_ERROR : 0) | (ac_present_ ? BIT_AIRCON : 0));
      break;
    case FN_ERROR: v = heater_.error_code; break;
    case FN_ROOM_TEMP: v = heater_.room_temp; break;
    case FN_WATER_TEMP: v = heater_.water_temp; break;
    case FN_POWER: v = heater_.power_w; break;
    case FN_AC_MODE: v = ac_.mode; break;
    case FN_AC_VENT: v = ac_.vent; break;
    case FN_AC_TARGET: v = ac_.target; break;
    case FN_AC_TEMP: v = ac_.temp; break;
    case FN_AC_LIGHT: v = ac_.light; break;
    case FN_TIMER_START: v = timer_.start; break;
    case FN_TIMER_STOP: v = timer_.stop; break;
    case FN_TIMER_ROOM: v = timer_.room; break;
    case FN_TIMER_FAN: v = timer_.fan; break;
    case FN_TIMER_WATER: v = timer_.water; break;
    case FN_TIMER_MIX: v = timer_.mix; break;
    case FN_TIMER_ACTIVE: v = timer_.active ? 1 : 0; break;
    default: return rs485_dev::UNKNOWN_FUNCTION;
  }
  *value = v;
  return rs485_dev::OK;
}

uint8_t TrumaRs485::rs485_write(uint8_t fn, uint8_t value) {
  if (!is_known_fn(fn) || rs485_fn_is_wide(fn))  // breite Funktionen laufen über rs485_write16
    return rs485_dev::UNKNOWN_FUNCTION;
  if (!is_writable_fn(fn) || !value_valid(fn, value))
    return rs485_dev::BAD_PARAM;
  return queue_(fn, value);
}

uint8_t TrumaRs485::rs485_write16(uint8_t fn, uint16_t value) {
  if (!rs485_fn_is_wide(fn) || !is_known_fn(fn))
    return rs485_dev::UNKNOWN_FUNCTION;
  if (!value_valid16(fn, value))
    return rs485_dev::BAD_PARAM;
  return queue_(fn, value);
}

uint8_t TrumaRs485::queue_(uint8_t fn, uint16_t value) {
  std::lock_guard<std::mutex> l(mu_);
  if (!online_)
    return rs485_dev::OFFLINE;
  if (is_aircon_fn(fn) && !ac_present_)
    return rs485_dev::UNKNOWN_FUNCTION;
  if (is_timer_fn(fn) && !timer_valid_)
    return rs485_dev::OFFLINE;  // der Timer-Status fehlt noch (wie MQTT: "timer status not received yet")
  if (write_state_ != RS485_WS_RUNNING)  // neuer Auftrag: das Ergebnis des vorigen zählt nicht mehr
    batch_failed_ = false;
  bool merged = false;
  for (Req &r : q_)
    if (r.fn == fn) {
      r.value = value;
      merged = true;
    }
  if (!merged)
    q_.push_back({fn, value});
  write_state_ = RS485_WS_RUNNING;
  return rs485_dev::OK;
}

void TrumaRs485::process(const ApplyFn &apply) {
  std::vector<Req> work;
  {
    std::lock_guard<std::mutex> l(mu_);
    if (q_.empty())
      return;
    work.swap(q_);
  }
  bool failed = false;
  for (const Req &r : work)
    if (!apply(r.fn, r.value))
      failed = true;
  std::lock_guard<std::mutex> l(mu_);
  batch_failed_ = batch_failed_ || failed;
  if (q_.empty())  // kam währenddessen ein neuer Wunsch, bleibt der Auftrag offen (RUNNING)
    write_state_ = batch_failed_ ? RS485_WS_FAILED : RS485_WS_OK;
}

}  // namespace lin_bus_adapter
