// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "ota_control.h"

#include "lba_text.h"

namespace lin_bus_adapter {

OtaTrigger ota_trigger_start(const OtaControlOps &ops) {
  const uint8_t ws = ops.wifi_state ? ops.wifi_state() : 0;
  if (ws == 0)
    return OtaTrigger::WIFI_OFF;
  if (ws == 1)
    return OtaTrigger::NOT_CONNECTED;
  if (ops.busy && ops.busy())
    return OtaTrigger::BUSY;
  return (ops.start && ops.start()) ? OtaTrigger::STARTED : OtaTrigger::FAILED;
}

OtaCancel ota_trigger_cancel(const OtaControlOps &ops) {
  if (!ops.busy || !ops.busy())
    return OtaCancel::NOTHING_RUNNING;
  return (ops.cancel && ops.cancel()) ? OtaCancel::CANCELLED : OtaCancel::TOO_LATE;
}

const char *ota_trigger_text(OtaTrigger r) {
  switch (r) {
    case OtaTrigger::STARTED: return LBA_T_OTAC_STARTED;
    case OtaTrigger::WIFI_OFF: return LBA_T_OTAC_WIFI_OFF;
    case OtaTrigger::NOT_CONNECTED: return LBA_T_OTAC_NOT_CONNECTED;
    case OtaTrigger::BUSY: return LBA_T_OTAC_BUSY;
    case OtaTrigger::FAILED: return LBA_T_OTAC_START_FAILED;
  }
  return "";
}

const char *ota_cancel_text(OtaCancel r) {
  switch (r) {
    case OtaCancel::CANCELLED: return LBA_T_OTAC_CANCELLED;
    case OtaCancel::NOTHING_RUNNING: return LBA_T_OTAC_NOTHING;
    case OtaCancel::TOO_LATE: return LBA_T_OTAC_TOO_LATE;
  }
  return "";
}

std::string ota_state_word(OtaState s) {
  switch (s) {
    case OtaState::IDLE: return "idle";
    case OtaState::RECEIVING: return "receiving";
    case OtaState::FINISHING: return "finishing";
    case OtaState::REBOOTING: return "rebooting";
    case OtaState::FAILED: return "failed";
  }
  return "unknown";
}

int ota_progress_percent(const OtaStatus &s) {
  if (s.state == OtaState::FINISHING || s.state == OtaState::REBOOTING)
    return 100;  // Download ist vollständig, es wird nur noch geprüft und neu gestartet
  if (s.bytes_total == 0)
    return 0;
  if (s.bytes_done >= s.bytes_total)
    return 100;
  return static_cast<int>(s.bytes_done * 100ull / s.bytes_total) / 5 * 5;
}

}  // namespace lin_bus_adapter
