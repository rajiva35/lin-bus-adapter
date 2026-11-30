// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
#include "lba_text.h"
// Klartext zum Trennungsgrund des WLAN (wifi_event_sta_disconnected_t.reason, Werte wie in esp_wifi_types.h).
// Ohne ESP-IDF-Abhängigkeit, damit es in den Host-Tests geprüft werden kann.

namespace lin_bus_adapter {

inline const char *wifi_disconnect_reason_text(int reason) {
  switch (reason) {
    case 2: return LBA_T_WR_AUTH_EXPIRE;
    case 3: return LBA_T_WR_DEAUTH;
    case 4: return LBA_T_WR_ASSOC_EXPIRE;
    case 8: return LBA_T_WR_DISASSOC;
    case 15: return LBA_T_WR_4WAY;
    case 16: return LBA_T_WR_GROUPKEY;
    case 200: return LBA_T_WR_BEACON;
    case 201: return LBA_T_WR_NO_AP;
    case 202: return LBA_T_WR_AUTH_FAIL;
    case 203: return LBA_T_WR_ASSOC_FAIL;
    case 204: return LBA_T_WR_HANDSHAKE;
    case 205: return LBA_T_WR_CONN_FAIL;
    default: return LBA_T_RST_UNKNOWN;
  }
}

}  // namespace lin_bus_adapter
