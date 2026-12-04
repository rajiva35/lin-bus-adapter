// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Flanken -> Bytes: macht aus den Pegelwechseln einer einzelnen Leitung (GPIO-Eingang am internen Alde-Bus) wieder UART-Bytes mit Zeitstempeln, so wie sie ein
// UART-Lese-Task liefern würde (8 Datenbits, LSB zuerst, ein Startbit, Stoppbit(s) hoch, keine Parität). Das Break (Low über mindestens 10 Bitzeiten; ein Byte
// 0x00 hat nur 9) wird als Byte 0x00 mit dem Zeitstempel seines Beginns gemeldet, das ist, was der Parser des Observers als Anfang eines Frames erwartet.
// Reine Logik ohne ESP-IDF (host-testbar). Der ESP-Teil (Interrupt, Ring, Task) steht in lin_edge_port.*.
//
// Abtastung: Jede Bitmitte wird aus den Flankenzeiten rekonstruiert (Pegel zum Zeitpunkt T = Pegel nach der letzten Flanke vor T), nicht aus einem festen
// Raster. Ein Byte gilt, wenn das Startbit in seiner Mitte noch Low und das (erste) Stoppbit in seiner Mitte High ist; sonst wird es verworfen (Glitch bzw.
// Rahmenfehler) und beim nächsten Startbit neu aufgesetzt. Zeitstempel eines Bytes = Ende seines ersten Stoppbits (wie beim UART).
// Nur eine Leitung wird beobachtet, es wird nichts gesendet.
#include <cstdint>
#include <functional>

namespace lin_bus_adapter {

class LinEdgeDecoder {
 public:
  using ByteFn = std::function<void(uint8_t byte, uint32_t t_us)>;
  struct Stats {
    uint32_t bytes = 0;           // gültige Bytes (ohne Break)
    uint32_t breaks = 0;          // erkannte Breaks
    uint32_t framing_errors = 0;  // Stoppbit nicht High
    uint32_t glitches = 0;        // Startbit nicht bis zur Mitte Low, oder zu viele Flanken für ein Byte
    uint32_t repeated_edges = 0;  // zwei Flanken mit demselben Pegel hintereinander (verlorene Flanke, Störung)
  };

  void configure(uint32_t baud);  // setzt den Zustand zurück (Statistik bleibt)
  void set_byte_sink(ByteFn f) { sink_ = std::move(f); }

  // Eine Flanke: level = Pegel NACH der Flanke (true = High = rezessiv), t_us = Zeitpunkt in µs (darf überlaufen).
  void on_edge(bool level, uint32_t t_us);
  // Regelmäßig aufrufen (z. B. alle 5 ms), damit das letzte Byte ohne weitere Flanke gemeldet wird.
  void tick(uint32_t now_us);

  const Stats &stats() const { return stats_; }
  uint32_t bit_us() const { return (uint32_t) (bit_fp_ >> 8); }

 private:
  static constexpr int kMaxEdges = 16;
  struct Edge {
    uint32_t off;  // Abstand zum Startbit in µs
    bool level;
  };

  uint32_t at(uint32_t halfbits) const { return (uint32_t) ((uint64_t) halfbits * bit_fp_ / 512); }  // Abstand in µs nach "halfbits" halben Bitzeiten
  bool level_at(uint32_t off) const;
  void start(uint32_t t_us);
  void resolve();

  uint32_t bit_fp_ = (uint32_t) (((uint64_t) 1000000 << 8) / 9600);  // Bitzeit in 1/256 µs
  uint32_t break_us_ = 0;
  bool rx_ = false;          // ein Startbit läuft
  bool line_high_ = true;    // Pegel nach der letzten Flanke
  uint32_t ts_ = 0;          // Zeit des Startbits
  Edge edges_[kMaxEdges];
  int n_ = 0;
  Stats stats_;
  ByteFn sink_;

 public:
  LinEdgeDecoder() { configure(9600); }
};

}  // namespace lin_bus_adapter
