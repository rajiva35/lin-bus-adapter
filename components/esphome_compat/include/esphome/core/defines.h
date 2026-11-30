// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Kompatibilitäts-Defines. ESPHome erzeugt diese beim Build; hier stehen sie fest.
// (LinBusListener_esp_idf.cpp prüft USE_ESP32_FRAMEWORK_ESP_IDF schon in Zeile 1, daher
//  werden die Makros zusätzlich per CMake als Compile-Definition gesetzt.)
#ifndef USE_ESP32
#define USE_ESP32 1
#endif
#ifndef USE_ESP32_FRAMEWORK_ESP_IDF
#define USE_ESP32_FRAMEWORK_ESP_IDF 1
#endif
#ifndef USE_TIME
#define USE_TIME 1
#endif
#ifndef CUSTOM_ESPHOME_UART
#define CUSTOM_ESPHOME_UART 1
#endif
