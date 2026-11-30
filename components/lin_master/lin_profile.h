// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// LIN-Profil eines Geräts: die Leitungsparameter, die ein Gerät fest vorgibt (im Quelltext des Geräts, zur Laufzeit nicht änderbar),
// und die Menge der Frame-IDs, die es benutzt. Mehrere Geräte dürfen an einem Bus laufen, wenn ihre Leitung übereinstimmt und sich ihre
// IDs nicht überschneiden. Reine Logik, keine Abhängigkeit zu anderen Teilen dieses Projekts.
#include <cstdint>
#include <initializer_list>

#include "lin_master.h"

namespace lin {

struct LinProfile {
  uint32_t baud = 19200;
  uint8_t stop_bits = 1;
  Checksum checksum = Checksum::ENHANCED;  // Standard-Prüfsumme des Masters für dieses Gerät (nicht AUTO)
  uint16_t break_bits_x10 = 135;           // Break in Zehntel-Bitzeiten (135 = 13,5 Bit), ganzzahlig: sicherer Vergleich
  uint32_t delimiter_extra_us = 0;
};

// Gleiche Leitung = Baudrate, Stoppbits, Prüfsumme, Break und Delimiter stimmen überein.
constexpr bool same_line(const LinProfile &a, const LinProfile &b) {
  return a.baud == b.baud && a.stop_bits == b.stop_bits && a.checksum == b.checksum && a.break_bits_x10 == b.break_bits_x10 &&
         a.delimiter_extra_us == b.delimiter_extra_us;
}

// Frame-IDs 0..63 als Bitmaske (Bit n = ID n). Die Diagnose-IDs 60..63 benutzen alle Geräte und zählen nicht für Konflikte.
constexpr uint64_t kDiagIdMask = 0xF000000000000000ull;
constexpr uint64_t id_bit(uint8_t id) { return id < 64 ? (1ull << id) : 0ull; }
constexpr uint64_t id_range(uint8_t first, uint8_t last) {  // first..last einschließlich
  uint64_t m = 0;
  for (unsigned i = first; i <= last && i < 64; i++)
    m |= 1ull << i;
  return m;
}
constexpr uint64_t ids(std::initializer_list<uint8_t> list) {
  uint64_t m = 0;
  for (uint8_t i : list)
    m |= id_bit(i);
  return m;
}
constexpr uint64_t id_overlap(uint64_t a, uint64_t b) { return a & b & ~kDiagIdMask; }

// Schreibt die Leitungsparameter des Profils in die MasterConfig (Pins/UART-Nummer, Echo, Antwortfaktor, Frame-Abstand bleiben).
inline void apply_profile(const LinProfile &p, MasterConfig &mc) {
  mc.baud = p.baud;
  mc.stop_bits = p.stop_bits;
  mc.default_checksum = p.checksum;
  mc.brk.baud = p.baud;
  mc.brk.stop_bits = p.stop_bits;
  mc.brk.break_bits = static_cast<float>(p.break_bits_x10) / 10.0f;
  mc.brk.delimiter_extra_us = p.delimiter_extra_us;
}

}  // namespace lin
