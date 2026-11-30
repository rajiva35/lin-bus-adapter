// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Auslösen und Abbrechen eines OTA-Updates aus Konsole (USB) und MQTT. Die Vorbedingungen (WLAN, läuft schon ein Update) und die
// Texte stehen nur hier; RS485 (#:CO>#) hat dieselben Prüfungen mit eigenen Fehlercodes in rs485_commands.cpp.
// Der Updater selbst ist Pull über WLAN (ota_update.h): es gibt bewusst keinen Weg, ein Image von Hand aufzuspielen.
#include <cstdint>
#include <functional>
#include <string>

#include "ota_update.h"

namespace lin_bus_adapter {

enum class OtaTrigger : uint8_t { STARTED, WIFI_OFF, NOT_CONNECTED, BUSY, FAILED };
enum class OtaCancel : uint8_t { CANCELLED, NOTHING_RUNNING, TOO_LATE };

struct OtaControlOps {
  std::function<uint8_t()> wifi_state;  // 0 aus, 1 an (nicht verbunden), 2 an und verbunden
  std::function<bool()> busy;           // ein Update läuft
  std::function<bool()> start;          // Update starten (Quelle wie bei RS485); true = angenommen
  std::function<bool()> cancel;         // false = zu spät
};

OtaTrigger ota_trigger_start(const OtaControlOps &ops);
OtaCancel ota_trigger_cancel(const OtaControlOps &ops);
const char *ota_trigger_text(OtaTrigger r);  // Klartext in der Firmware-Sprache
const char *ota_cancel_text(OtaCancel r);

// Für MQTT (info/ota, info/ota_progress): feste englische Zustandswörter wie "online"/"offline", keine Übersetzung.
std::string ota_state_word(OtaState s);
// Fortschritt 0..100 in 5-%-Stufen (100 erst bei vollständigem Download, also auch in FINISHING und REBOOTING), 0 wenn die Gesamtgröße unbekannt ist.
int ota_progress_percent(const OtaStatus &s);

}  // namespace lin_bus_adapter
