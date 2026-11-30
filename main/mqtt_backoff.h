// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Wartezeit und Klartext bei abgelehnter MQTT-Anmeldung (CONNACK mit Rückgabecode). Ohne ESP-IDF-Abhängigkeit (Host-Test).
#include <cstdint>
#include "lba_text.h"

namespace lin_bus_adapter {

// Rückgabecodes des Brokers (MQTT 3.1.1): 1 Protokollversion, 2 Client-ID, 3 Server nicht verfügbar, 4 Benutzer/Passwort, 5 nicht autorisiert.
// Bei 1, 2, 4 und 5 hilft ein Wiederholen im 5-Sekunden-Takt nicht (die Daten müssen geändert werden), bei 3 ist der Broker nur
// vorübergehend nicht bereit und der normale schnelle Versuch bleibt.
inline bool mqtt_refusal_needs_backoff(int code) { return code == 1 || code == 2 || code == 4 || code == 5; }

inline const char *mqtt_refused_text(int code) {
  switch (code) {
    case 1: return LBA_T_MQTT_RC_1;
    case 2: return LBA_T_MQTT_RC_2;
    case 3: return LBA_T_MQTT_RC_3;
    case 4: return LBA_T_MQTT_RC_4;
    case 5: return LBA_T_MQTT_RC_5;
    default: return LBA_T_RST_UNKNOWN;
  }
}

// Wartezeit nach dem n-ten abgelehnten Versuch in Folge (n = 1, 2, ...): 60 s, 120 s, 240 s, 480 s, dann 900 s (15 min).
inline uint32_t mqtt_refused_backoff_s(int attempt) {
  uint32_t s = 60;
  for (int i = 1; i < attempt && s < 900; i++)
    s *= 2;
  return s > 900 ? 900 : s;
}

}  // namespace lin_bus_adapter
