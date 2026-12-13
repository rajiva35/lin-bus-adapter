// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "rs485_commands.h"

namespace lin_bus_adapter {

namespace {

static_assert(static_cast<int>(OtaState::IDLE) == 0 && static_cast<int>(OtaState::RECEIVING) == 1 &&
                  static_cast<int>(OtaState::FINISHING) == 2 && static_cast<int>(OtaState::REBOOTING) == 3 &&
                  static_cast<int>(OtaState::FAILED) == 4,
              "OtaState-Werte sind Teil des RS485-Protokolls");

static_assert(rs485_dev::BAD_PARAM == RS485_R_BAD_PARAM && rs485_dev::UNKNOWN_FUNCTION == RS485_R_FUNC_UNKNOWN &&
                  rs485_dev::OFFLINE == RS485_R_DEVICE_OFFLINE,
              "rs485_dev-Ergebnisse sind die Fehlergründe des Protokolls");

bool fail(std::vector<uint8_t> &r, uint8_t reason) {
  r = {reason, RS485_ERR};
  return true;
}

// Fehler eines CO-Befehls: gleiche Länge wie der Erfolg (3 Byte), damit der Master immer 3 Byte liest und das letzte Byte entscheidet.
bool fail_co(std::vector<uint8_t> &r, uint8_t reason) {
  r = {reason, RS485_FILL, RS485_ERR};
  return true;
}

bool ok(std::vector<uint8_t> &r) {
  r = {RS485_OK};
  return true;
}

// Fehler des CP-Status: gleiche Länge wie der Erfolg (4 Byte).
bool fail_cp_status(std::vector<uint8_t> &r, uint8_t reason) {
  r = {reason, RS485_FILL, RS485_FILL, RS485_ERR};
  return true;
}

// Fehler eines CM- oder CS-Befehls: <Grund> <Master> <Funktion> 0x00 0x1B, gleiche Länge wie der Erfolg (5 Byte). Master und Funktion sind das Echo der Anfrage.
bool fail_cm(std::vector<uint8_t> &r, uint8_t reason, uint8_t master, uint8_t fn) {
  r = {reason, master, fn, RS485_FILL, RS485_ERR};
  return true;
}

uint8_t pin_reason(PinResult p) {
  switch (p) {
    case PinResult::OK: return 0;
    case PinResult::NOT_AVAILABLE: return RS485_R_PIN_UNAVAILABLE;
    case PinResult::PROTECTED: return RS485_R_PIN_PROTECTED;
    case PinResult::NOT_SUPPORTED: return RS485_R_PIN_NOT_SUPPORTED;
    default: return RS485_R_INTERNAL;
  }
}

// Ein Wert ist bei diesen Befehlen nie erlaubt (Wert 0 = keiner, auch "#:CW>0#" ist ok).
bool no_value(const Rs485Command &c) { return c.value == 0; }

// Status-Antwort: <Status> <Prozent> 0x0D. Direkt nach dem Start zeigt der Zustand noch den letzten Lauf (IDLE/FAILED), obwohl der
// Updater schon belegt ist: dann gilt RECEIVING ohne Fortschritt.
bool ota_reply(std::vector<uint8_t> &r, const Rs485OtaInfo &i) {
  OtaState st = i.status.state;
  size_t done = i.status.bytes_done, total = i.status.bytes_total;
  if (i.busy && (st == OtaState::IDLE || st == OtaState::FAILED)) {
    st = OtaState::RECEIVING;
    done = total = 0;
  }
  r = {static_cast<uint8_t>(st), rs485_ota_percent(done, total), RS485_OK};
  return true;
}

// Gemeinsamer Rumpf von CM (Master-Geräte) und CS (Slave-Geräte): Zahl = Adresse * 65536 + Funktion * 256 + Wert-Byte; Funktionen ab 0xC0 sind breit (rs485_device.h).
bool device_command(const Rs485Command &c, std::vector<uint8_t> &r, const std::function<Rs485Device *(uint8_t)> &find,
                    const std::function<uint16_t()> &mask_fn) {
  if (c.minus || c.value < 0)
    return fail_cm(r, RS485_R_BAD_PARAM, 0, 0);
  const uint32_t v = static_cast<uint32_t>(c.value);  // höchstens 999999 = 0x0F423F: Adresse 0..15
  const uint8_t m = static_cast<uint8_t>(v >> 16), fn = static_cast<uint8_t>(v >> 8), x = static_cast<uint8_t>(v);
  if (c.flag == Rs485Flag::LESS)  // reserviert
    return fail_cm(r, RS485_R_BAD_PARAM, m, fn);
  const bool write = c.flag == Rs485Flag::GREATER;
  if (m == 0) {  // Adapter: Funktion 0 = Bitmaske der aktiven Geräte, nur lesen
    if (write || x != 0)
      return fail_cm(r, RS485_R_BAD_PARAM, m, fn);
    if (fn != 0)
      return fail_cm(r, RS485_R_FUNC_UNKNOWN, m, fn);
    const uint16_t mask = mask_fn ? static_cast<uint16_t>(mask_fn() & ~(1u << kRs485AddrReserved)) : 0;
    r = {0, 0, static_cast<uint8_t>(mask >> 8), static_cast<uint8_t>(mask), RS485_OK};
    return true;
  }
  // Adresse 13 gibt es nie: Eine Erfolgsantwort mit Daten begänne mit 0x0D (= RS485_OK), und der Master läse sie als "Erfolg ohne Daten".
  Rs485Device *dev = (m == kRs485AddrReserved || !find) ? nullptr : find(m);
  if (dev == nullptr)
    return fail_cm(r, RS485_R_MASTER_UNKNOWN, m, fn);
  if (write) {
    uint8_t res;
    if (rs485_fn_is_wide(fn))  // breite Funktion: 3 Bit Nummer + 11 Bit Wert im Funktions- und Wert-Byte
      res = dev->rs485_write16(rs485_wide_id(fn), rs485_wide_value(fn, x));
    else if (fn >= kRs485FnDeviceFirst)
      res = dev->rs485_write(fn, x);
    else if (fn >= kRs485FnOnline && fn <= kRs485FnWriteState)
      res = rs485_dev::BAD_PARAM;  // Meta nur lesbar
    else
      res = rs485_dev::UNKNOWN_FUNCTION;
    return res == rs485_dev::OK ? ok(r) : fail_cm(r, res, m, fn);
  }
  // Beim Lesen gibt es keinen Wert: Wert-Byte 0, bei breiten Funktionen auch die oberen 3 Bit im Funktions-Byte (fn ist dann die Funktionskennung).
  if (x != 0 || (rs485_fn_is_wide(fn) && rs485_wide_id(fn) != fn))
    return fail_cm(r, RS485_R_BAD_PARAM, m, fn);
  uint16_t val = 0;
  uint8_t res = rs485_dev::OK;
  switch (fn) {
    case kRs485FnOnline: val = dev->rs485_online() ? 1 : 0; break;
    case kRs485FnBusFault: val = dev->rs485_bus_fault() ? 1 : 0; break;
    case kRs485FnWriteState: val = dev->rs485_write_state(); break;
    default: res = fn >= kRs485FnDeviceFirst ? dev->rs485_read(fn, &val) : rs485_dev::UNKNOWN_FUNCTION; break;
  }
  if (res != rs485_dev::OK)
    return fail_cm(r, res, m, fn);
  r = {m, fn, static_cast<uint8_t>(val >> 8), static_cast<uint8_t>(val), RS485_OK};
  return true;
}

}  // namespace

uint8_t rs485_ota_percent(size_t done, size_t total) {
  if (total == 0)
    return 0xFF;
  if (done >= total)
    return 100;
  return static_cast<uint8_t>((static_cast<unsigned long long>(done) * 100ULL) / total);
}

void register_rs485_commands(Rs485Dispatcher &d, Rs485Env env) {
  // ---- CW: WLAN ----
  d.add("CW", [env](const Rs485Command &c, std::vector<uint8_t> &r) {
    if (!no_value(c))
      return fail(r, RS485_R_BAD_PARAM);
    switch (c.flag) {
      case Rs485Flag::NONE:
        r = {env.wifi_state(), RS485_OK};
        return true;
      case Rs485Flag::GREATER:
      case Rs485Flag::LESS: {
        const uint8_t reason = env.wifi_set(c.flag == Rs485Flag::GREATER);
        return reason == 0 ? ok(r) : fail(r, reason);
      }
    }
    return fail(r, RS485_R_BAD_PARAM);
  });

  // ---- Ct: Uhr ----
  d.add("Ct", [env](const Rs485Command &c, std::vector<uint8_t> &r) {
    if (!env.clock_mode || !env.clock_mode_set || !env.clock_write)
      return fail(r, RS485_R_NOT_AVAILABLE);
    switch (c.flag) {
      case Rs485Flag::NONE: {
        if (c.value != 0)
          return fail(r, RS485_R_BAD_PARAM);
        const uint8_t m = env.clock_mode();
        return m > 1 ? fail(r, RS485_R_NOT_AVAILABLE) : (r = {m, RS485_OK}, true);
      }
      case Rs485Flag::LESS: {
        if (c.value != 0 && c.value != 1)
          return fail(r, RS485_R_BAD_PARAM);
        const uint8_t reason = env.clock_mode_set(c.value == 1);
        return reason == 0 ? ok(r) : fail(r, reason);
      }
      case Rs485Flag::GREATER: {
        if (c.value < 0 || c.value > 235959 || c.value / 100 % 100 > 59 || c.value % 100 > 59 || c.value / 10000 > 23)
          return fail(r, RS485_R_BAD_PARAM);
        const uint8_t reason = env.clock_write(c.value);
        return reason == 0 ? ok(r) : fail(r, reason);
      }
    }
    return fail(r, RS485_R_BAD_PARAM);
  });

  // ---- CL: Busfehler abfragen (nur lesen, beide Rollen) ----
  d.add("CL", [env](const Rs485Command &c, std::vector<uint8_t> &r) {
    if (!env.bus_fault)
      return fail(r, RS485_R_NOT_AVAILABLE);
    if (c.flag != Rs485Flag::NONE || c.value != 0 || c.minus)  // nur #:CL#
      return fail(r, RS485_R_BAD_PARAM);
    const uint8_t f = env.bus_fault();
    return f > 1 ? fail(r, RS485_R_NOT_AVAILABLE) : (r = {f, RS485_OK}, true);
  });

  // ---- CR: Neustart ----
  d.add("CR", [env](const Rs485Command &c, std::vector<uint8_t> &r) {
    if (!env.reboot)
      return fail(r, RS485_R_NOT_AVAILABLE);
    if (c.flag != Rs485Flag::GREATER || c.value != 0 || c.minus)  // nur #:CR># (ein verirrtes #:CR# startet nichts neu)
      return fail(r, RS485_R_BAD_PARAM);
    if (env.ota_info && env.ota_info().busy)
      return fail(r, RS485_R_OTA_BUSY);
    env.reboot();
    return ok(r);
  });

  // ---- CM: Master-Geräte, CS: Slave-Geräte (gleicher Aufbau, getrennte Adressräume) ----
  d.add("CM", [env](const Rs485Command &c, std::vector<uint8_t> &r) { return device_command(c, r, env.master_find, env.master_mask); });
  d.add("CS", [env](const Rs485Command &c, std::vector<uint8_t> &r) { return device_command(c, r, env.slave_find, env.slave_mask); });

  // ---- CP: Pin-Debugger (nichts wird gespeichert) ----
  d.add("CP", [env](const Rs485Command &c, std::vector<uint8_t> &r) {
    const bool status = c.flag == Rs485Flag::LESS && c.minus;
    if (env.pins == nullptr)
      return status ? fail_cp_status(r, RS485_R_NOT_AVAILABLE) : fail(r, RS485_R_NOT_AVAILABLE);
    const int32_t pin32 = c.value < 0 ? -c.value : c.value;
    const int pin = pin32 > 99 ? 99 : static_cast<int>(pin32);  // alles über 39 ist "nicht vorhanden"
    PinResult res;
    if (status) {
      PinInfo i;
      res = env.pins->status(pin, &i);
      if (res != PinResult::OK)
        return fail_cp_status(r, pin_reason(res));
      r = {static_cast<uint8_t>(i.mode), static_cast<uint8_t>(i.level ? 1 : 0), static_cast<uint8_t>(i.pull_known ? i.pull : PinPull::NONE),
           RS485_OK};
      return true;
    }
    switch (c.flag) {
      case Rs485Flag::GREATER: res = c.minus ? env.pins->set_low_pulldown(pin) : env.pins->to_output(pin); break;
      case Rs485Flag::LESS: res = env.pins->to_input(pin); break;
      default: res = c.minus ? env.pins->set_low(pin) : env.pins->set_high(pin); break;
    }
    return res == PinResult::OK ? ok(r) : fail(r, pin_reason(res));
  });

  // ---- CO: OTA-Update ----
  d.add("CO", [env](const Rs485Command &c, std::vector<uint8_t> &r) {
    if (!no_value(c))
      return fail_co(r, RS485_R_BAD_PARAM);
    switch (c.flag) {
      case Rs485Flag::NONE:
        return ota_reply(r, env.ota_info());
      case Rs485Flag::GREATER: {
        const uint8_t ws = env.wifi_state();
        if (ws == 0)
          return fail_co(r, RS485_R_WIFI_OFF);
        if (ws == 1)
          return fail_co(r, RS485_R_WIFI_NOT_CONNECTED);
        if (env.ota_info().busy)
          return fail_co(r, RS485_R_OTA_BUSY);
        if (!env.ota_start())
          return fail_co(r, RS485_R_INTERNAL);
        return ota_reply(r, env.ota_info());
      }
      case Rs485Flag::LESS: {
        if (env.ota_info().busy && !env.ota_cancel())
          return fail_co(r, RS485_R_OTA_TOO_LATE);
        return ota_reply(r, env.ota_info());
      }
    }
    return fail_co(r, RS485_R_BAD_PARAM);
  });
}

}  // namespace lin_bus_adapter
