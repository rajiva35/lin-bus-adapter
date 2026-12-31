// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

// Protocol after prebsit/dometic-fjx7-ha (https://github.com/prebsit/dometic-fjx7-ha), rewritten. That project: MIT License, Copyright (c) 2026 prebsit.

#pragma once
// Dometic FreshJet FJX / FJZ über BLE (DDM), reine Funktionen. Rahmen: <Befehl> <Parameter> 00 02 01 [Wert, 32 Bit, niederwertigstes Byte zuerst].
#include <array>
#include <cstddef>
#include <cstdint>

#include "bt_device.h"

namespace lin_bus_adapter {

constexpr uint8_t kFjReport = 0x10, kFjSet = 0x11, kFjSubscribe = 0x12;
constexpr size_t kFjSubscribeLen = 5, kFjValueLen = 9;

enum FjParam : uint8_t {
  FJ_POWER = 0x01,
  FJ_FAN = 0x02,        // 0 niedrig, 1 mittel, 2 hoch, 3 Turbo, 5 Auto
  FJ_MODE = 0x03,       // 0 Kühlen, 1 Heizen, 2 Lüften, 3 Auto, 4 Trocknen
  FJ_TARGET = 0x04,     // Milligrad
  FJ_LIGHT_IN = 0x05,
  FJ_FAN_PCT = 0x06,
  FJ_ROOM = 0x0A,       // Milligrad, mit Vorzeichen
  FJ_LIGHT_OUT = 0x0E,
  FJ_SLEEP = 0x1B,
  FJ_LIMIT = 0x2D,      // Strombegrenzung, nur FJZ: 0..3 = 4..7 A, 7 = unbegrenzt
};
constexpr std::array<uint8_t, 10> kFjParams = {FJ_POWER, FJ_FAN, FJ_MODE, FJ_TARGET, FJ_LIGHT_IN, FJ_FAN_PCT, FJ_ROOM, FJ_LIGHT_OUT, FJ_SLEEP, FJ_LIMIT};

// UUIDs, niederwertigstes Byte zuerst (537a04xx-0995-481f-926c-1604e23fd515)
constexpr BtUuid fj_uuid(uint8_t n) { return {0x15, 0xd5, 0x3f, 0xe2, 0x04, 0x16, 0x6c, 0x92, 0x1f, 0x48, 0x95, 0x09, n, 0x04, 0x7a, 0x53}; }
constexpr BtUuid kFjServiceUuid = fj_uuid(0x00), kFjWriteUuid = fj_uuid(0x01), kFjNotifyUuid = fj_uuid(0x02);

std::array<uint8_t, kFjSubscribeLen> fj_subscribe_frame(uint8_t param);
std::array<uint8_t, kFjValueLen> fj_value_frame(uint8_t cmd, uint8_t param, uint32_t value);  // cmd: kFjSet oder kFjReport
// Liest Meldung oder Befehl mit Wert; false = falscher Befehl oder zu kurz
bool fj_decode(uint8_t cmd, const uint8_t *data, size_t len, uint8_t *param, uint32_t *value);

}  // namespace lin_bus_adapter
