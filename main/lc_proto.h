// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)
#pragma once
// Reines Protokoll der Truma LevelControl (ohne ESP-IDF). GATT ohne Pairing; eine Messung:
//   1. kUuidPassword lesen (5 Byte); RC4-Schlüssel = diese Byte XOR "TRUMA"
//   2. 0x03, etwa 0,4 s später 0x02 auf kUuidTrigger schreiben (neue Messung)
//   3. etwa 3 s später kUuidMeasure lesen und mit RC4 entschlüsseln
// Klartext: [0] Füllstand %, [1..2] Gas in 100 g (niederwertig zuerst), [3] Batterie %, [4] Temperatur °C, [6] Bit 6-7 Qualität 0..3
#include <cstddef>
#include <cstdint>

#include "bt_device.h"
#include "gas_proto.h"

namespace lin_bus_adapter {

// 22bfa6xx-6afe-4cc5-b3ff-3e140baedeb6, niederwertigstes Byte zuerst
constexpr BtUuid lc_uuid(uint8_t xx) { return {0xB6, 0xDE, 0xAE, 0x0B, 0x14, 0x3E, 0xFF, 0xB3, 0xC5, 0x4C, 0xFE, 0x6A, xx, 0xA6, 0xBF, 0x22}; }
constexpr BtUuid kLcUuidMeasure = lc_uuid(0x10), kLcUuidTrigger = lc_uuid(0x17), kLcUuidPassword = lc_uuid(0x19);
constexpr uint8_t kLcTriggerInit = 0x03, kLcTriggerGo = 0x02;

// RC4 (Ver- und Entschlüsseln sind dasselbe), an Ort und Stelle
void lc_rc4(const uint8_t *key, size_t key_len, uint8_t *data, size_t n);
// Schlüssel aus dem gelesenen Passwort; false = nicht genau 5 Byte
bool lc_key(const uint8_t *password, size_t n, uint8_t key[5]);
// Entschlüsselt (data wird nicht verändert) und dekodiert; false = zu kurz oder unplausibel (falscher Schlüssel, noch keine Messung)
bool lc_decode(const uint8_t key[5], const uint8_t *data, size_t n, GasReading *out);
// Werbepaket eines LevelControl? (16-Bit-Dienst 0x0A00, ältere Herstellerkennung 0x5000) – nur für den Hinweis bei "bt scan"
bool lc_advert(const std::vector<uint8_t> &adv);

}  // namespace lin_bus_adapter
