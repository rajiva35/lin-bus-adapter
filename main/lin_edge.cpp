// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "lin_edge.h"

namespace lin_bus_adapter {

void LinEdgeDecoder::configure(uint32_t baud) {
  if (baud == 0)
    baud = 9600;
  bit_fp_ = (uint32_t) (((uint64_t) 1000000 << 8) / baud);
  break_us_ = at(20);  // 10 Bitzeiten
  rx_ = false;
  line_high_ = true;
  n_ = 0;
}

bool LinEdgeDecoder::level_at(uint32_t off) const {
  bool lvl = false;  // nach der fallenden Flanke des Startbits
  for (int i = 0; i < n_; i++) {
    if (edges_[i].off > off)
      break;
    lvl = edges_[i].level;
  }
  return lvl;
}

void LinEdgeDecoder::start(uint32_t t_us) {
  rx_ = true;
  ts_ = t_us;
  n_ = 0;
}

// Das Byte, dessen Startbit bei ts_ lag, ist zu Ende (alle Abtastpunkte bis zur Mitte des Stoppbits sind bekannt).
void LinEdgeDecoder::resolve() {
  rx_ = false;
  if (level_at(at(1))) {  // Startbit in seiner Mitte nicht mehr Low: Störimpuls
    stats_.glitches++;
    return;
  }
  uint8_t b = 0;
  for (uint32_t k = 0; k < 8; k++)
    if (level_at(at(2 * (k + 1) + 1)))
      b |= (uint8_t) (1u << k);
  if (!level_at(at(19))) {  // Stoppbit nicht High
    stats_.framing_errors++;
    return;
  }
  stats_.bytes++;
  if (sink_)
    sink_(b, ts_ + at(20));
}

void LinEdgeDecoder::on_edge(bool level, uint32_t t_us) {
  if (level == line_high_) {  // gleicher Pegel wie zuletzt: eine Flanke ging verloren oder es war Rauschen
    stats_.repeated_edges++;
    return;
  }
  line_high_ = level;
  if (!rx_) {
    if (!level)
      start(t_us);  // fallende Flanke bei Ruhe: möglicher Beginn eines Bytes oder Breaks
    return;
  }
  const uint32_t d = t_us - ts_;
  if (level && n_ == 0 && d >= break_us_) {  // durchgehend Low über mindestens 10 Bitzeiten: Break (ein Byte 0x00 hat nur 9)
    stats_.breaks++;
    rx_ = false;
    if (sink_)
      sink_(0x00, ts_);
    return;
  }
  if (d > at(19)) {  // diese Flanke liegt hinter der Mitte des Stoppbits: das Byte davor ist vollständig
    resolve();
    if (!level)
      start(t_us);
    return;
  }
  if (n_ >= kMaxEdges) {  // mehr Flanken als in ein Byte passen: Störung
    stats_.glitches++;
    rx_ = false;
    return;
  }
  edges_[n_++] = Edge{d, level};
}

void LinEdgeDecoder::tick(uint32_t now_us) {
  if (rx_ && line_high_ && (uint32_t) (now_us - ts_) > at(21))  // Leitung ruhig High, das Byte (samt Stoppbit) ist vorbei
    resolve();
  // Low über das Byte hinaus: ein Break läuft, er wird mit der steigenden Flanke gemeldet
}

}  // namespace lin_bus_adapter
