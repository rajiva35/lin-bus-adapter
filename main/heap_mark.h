// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

// Heap-Marken für die Fehlersuche bei knappem Speicher: eine Debug-Zeile mit freiem Heap, Minimum seit dem Start und größtem freien Block. Sie steht
// an den Stellen, an denen der Verbrauch sprunghaft steigt (Bluetooth starten, WLAN verbunden, MQTT verbunden), damit ein Log zeigt, was jeder Schritt
// kostet. Wichtig: fmt darf im Makro NICHT eingeklammert werden: ESP_LOGx setzt das Format per Textverkettung an andere Literale (LOG_FORMAT), eine
// geklammerte Zeichenkette ist kein Literal mehr (Fehler "expression cannot be used as a function"). Nur auf dem Gerät (ESP-IDF), nicht im Host-Test. fmt ist einer der Heap-Texte der Textdateien (drei Platzhalter %u).
#pragma once

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"

#define LBA_HEAP_MARK(tag, fmt)                                                                                                 \
  ESP_LOGD(tag, fmt, (unsigned) esp_get_free_heap_size(), (unsigned) esp_get_minimum_free_heap_size(),                      \
           (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT))

// Wie LBA_HEAP_MARK, mit Schrittzähler (fmt: zwei %u für Schritt und Anzahl, danach die drei Heap-Werte).
#define LBA_HEAP_MARK_STEP(tag, fmt, step, steps)                                                                                \
  ESP_LOGD(tag, fmt, (unsigned) (step), (unsigned) (steps), (unsigned) esp_get_free_heap_size(),                            \
           (unsigned) esp_get_minimum_free_heap_size(), (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT))
