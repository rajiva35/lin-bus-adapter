// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// LIN-Break-Erzeugung über den UART (Methode "Baudrate absenken"):
//   Der Break wird als 0x00-Byte bei abgesenkter Baudrate gesendet. Start-Bit + 8 Datenbits sind 9 dominante
//   Bits, bei  break_baud = baud * 9 / break_bits  dauern sie genau break_bits Bitzeiten der LIN-Baudrate.
//   Das/die Stoppbit(s) des Bytes bilden den Delimiter.
// Keine Abhängigkeit zu anderen Teilen dieses Projekts (wiederverwendbar). Der UART-Treiber muss installiert sein.
#include <cstdint>

#include "esp_err.h"

namespace lin {

struct BreakConfig {
  int uart_num = 2;
  uint32_t baud = 9600;            // LIN-Baudrate
  float break_bits = 13.5f;        // dominante Break-Dauer in Bitzeiten der LIN-Baudrate (Spezifikation: >= 13)
  uint32_t delimiter_extra_us = 0; // zusätzliche High-Zeit nach dem Break (Busy-Wait)
  uint8_t stop_bits = 2;           // Stoppbits der UART-Konfiguration (bestimmen den Delimiter)
};

constexpr float kBreakBitsMin = 10.0f;  // Schutzgrenzen für den Debugger (Spezifikation: Master >= 13)
constexpr float kBreakBitsMax = 30.0f;  // Header darf insgesamt höchstens 1,4 x 34 Bit dauern

bool break_config_valid(const BreakConfig &c);
uint32_t break_baud(const BreakConfig &c);           // Baudrate für das Break-Trägerbyte (abgerundet: Break wird eher länger)
float break_dominant_us(const BreakConfig &c);       // theoretische Low-Dauer
float break_delimiter_us(const BreakConfig &c);      // theoretische High-Dauer nach dem Break
// Sendet den Break (blockierend). Danach ist die Baudrate wieder auf c.baud gestellt.
esp_err_t send_break(const BreakConfig &c);

}  // namespace lin
