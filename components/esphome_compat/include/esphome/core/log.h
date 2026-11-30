// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// ESPHome-Logging-Schnittstelle auf ESP-IDF esp_log abgebildet.
#include <cinttypes>
#include <cstdint>
#include <string>
#include "esphome/core/defines.h"
#include "esp_log.h"
#include "sdkconfig.h"

#define ESPHOME_LOG_LEVEL_NONE 0
#define ESPHOME_LOG_LEVEL_ERROR 1
#define ESPHOME_LOG_LEVEL_WARN 2
#define ESPHOME_LOG_LEVEL_INFO 3
#define ESPHOME_LOG_LEVEL_CONFIG 4
#define ESPHOME_LOG_LEVEL_DEBUG 5
#define ESPHOME_LOG_LEVEL_VERBOSE 6
#define ESPHOME_LOG_LEVEL_VERY_VERBOSE 7

#ifndef ESPHOME_LOG_LEVEL
#ifdef CONFIG_LBA_LIN_CORE_LOG_LEVEL
#define ESPHOME_LOG_LEVEL CONFIG_LBA_LIN_CORE_LOG_LEVEL
#else
#define ESPHOME_LOG_LEVEL ESPHOME_LOG_LEVEL_DEBUG
#endif
#endif

#if ESPHOME_LOG_LEVEL >= ESPHOME_LOG_LEVEL_CONFIG
#define ESPHOME_LOG_HAS_CONFIG
#endif
#if ESPHOME_LOG_LEVEL >= ESPHOME_LOG_LEVEL_VERBOSE
#define ESPHOME_LOG_HAS_VERBOSE
#endif

// ESPHome übersetzt VERBOSE/VERY_VERBOSE-Logs unterhalb des konfigurierten Levels komplett weg
// (Argumente werden nicht kompiliert). Der LIN-Kern verlässt sich darauf: manche Felder
// (z.B. QUEUE_LOG_MSG::message_source_know) existieren nur ab VERBOSE.
#undef ESP_LOGV
#undef ESP_LOGVV
#if ESPHOME_LOG_LEVEL >= ESPHOME_LOG_LEVEL_VERBOSE
#define ESP_LOGV(tag, ...) ESP_LOG_LEVEL_LOCAL(ESP_LOG_VERBOSE, tag, __VA_ARGS__)
#else
#define ESP_LOGV(tag, ...) do { } while (0)
#endif
#if ESPHOME_LOG_LEVEL >= ESPHOME_LOG_LEVEL_VERY_VERBOSE
#define ESP_LOGVV(tag, ...) ESP_LOG_LEVEL_LOCAL(ESP_LOG_VERBOSE, tag, __VA_ARGS__)
#else
#define ESP_LOGVV(tag, ...) do { } while (0)
#endif
#define ESP_LOGCONFIG(tag, ...) ESP_LOGI(tag, __VA_ARGS__)

namespace esphome {
struct LogString;
}
#define LOG_STR(s) (reinterpret_cast<const esphome::LogString *>(s))
#define LOG_STR_ARG(s) (reinterpret_cast<const char *>(s))
#define YESNO(b) ((b) ? "YES" : "NO")

#define LOG_PIN(prefix, pin) \
  do { \
    if ((pin) != nullptr) \
      ESP_LOGCONFIG(TAG, "%sGPIO%d", prefix, (int) (pin)->get_pin()); \
  } while (0)
#define LOG_UPDATE_INTERVAL(component) \
  ESP_LOGCONFIG(TAG, "  Update Interval: %" PRIu32 " ms", (uint32_t) (component)->get_update_interval())
