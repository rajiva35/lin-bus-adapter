// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Löst bei einem privaten GitHub-Repository die Download-URL des Firmware-Assets auf (Ablauf: github_asset.h).
// Blockiert (zwei kurze HTTPS-Anfragen, jeweils höchstens LBA_OTA_HTTP_TIMEOUT_MS); nur aus dem OTA-Task aufrufen, nicht aus Event-/Loop-Tasks.
#include <string>

namespace lin_bus_adapter {

// token, repo ("owner/name") und asset_name müssen vorher mit choose_ota_source() geprüft sein.
// true  -> *final_url ist die vorsignierte Download-URL (https, ohne Authorization nutzbar, nur kurz gültig: sofort herunterladen)
// false -> *error nennt den Grund (nie das Token)
bool github_resolve_asset_url(const std::string &token, const std::string &repo, const std::string &asset_name, std::string *final_url,
                              std::string *error);

}  // namespace lin_bus_adapter
