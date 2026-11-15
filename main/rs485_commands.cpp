#include "rs485_commands.h"

namespace lin_bus_adapter {

namespace {

static_assert(static_cast<int>(OtaState::IDLE) == 0 && static_cast<int>(OtaState::RECEIVING) == 1 &&
                  static_cast<int>(OtaState::FINISHING) == 2 && static_cast<int>(OtaState::REBOOTING) == 3 &&
                  static_cast<int>(OtaState::FAILED) == 4,
              "OtaState-Werte sind Teil des RS485-Protokolls");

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

// Ein Wert ist bei diesen Befehlen nie erlaubt (Wert 0 = keiner, auch "#:CW>0#" ist ok).
bool no_value(const Rs485Command &c) { return c.value == 0; }

// Status-Antwort: <Status> <Prozent> 0x13. Direkt nach dem Start zeigt der Zustand noch den letzten Lauf (IDLE/FAILED), obwohl der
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
