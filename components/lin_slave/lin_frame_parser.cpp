// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "lin_frame_parser.h"

#include <atomic>
#include <cstdio>
#include <cstring>

namespace lin {

uint8_t lin_parity_pid(uint8_t id) {
  id &= 0x3F;
  const uint8_t b0 = id & 1, b1 = (id >> 1) & 1, b2 = (id >> 2) & 1, b3 = (id >> 3) & 1, b4 = (id >> 4) & 1, b5 = (id >> 5) & 1;
  const uint8_t p0 = b0 ^ b1 ^ b2 ^ b4;
  const uint8_t p1 = (uint8_t) (~(b1 ^ b3 ^ b4 ^ b5) & 1);
  return (uint8_t) (id | (p0 << 6) | (p1 << 7));
}

bool lin_pid_valid(uint8_t pid) { return lin_parity_pid(pid & 0x3F) == pid; }

uint8_t lin_checksum(const uint8_t *data, size_t len, uint8_t init) {
  unsigned sum = init;
  for (size_t i = 0; i < len; i++) {
    sum += data[i];
    if (sum > 0xFF)
      sum -= 0xFF;
  }
  return (uint8_t) ~sum;
}

const char *frame_checksum_name(FrameChecksum c) {
  switch (c) {
    case FrameChecksum::CLASSIC: return "classic";
    case FrameChecksum::ENHANCED: return "enhanced";
    case FrameChecksum::ENHANCED_NP: return "enhanced-np";
  }
  return "?";
}

bool parse_frame_checksum(const std::string &s, FrameChecksum *out) {
  if (s == "classic") { *out = FrameChecksum::CLASSIC; return true; }
  if (s == "enhanced") { *out = FrameChecksum::ENHANCED; return true; }
  if (s == "enhanced-np") { *out = FrameChecksum::ENHANCED_NP; return true; }
  return false;
}

uint32_t lin_byte_time_us(uint32_t baud, uint8_t stop_bits) {
  if (baud == 0)
    return 1146;
  return (uint32_t) (((uint64_t) (9 + stop_bits) * 1000000ull + baud / 2) / baud);
}

static std::string hex_dotted(const uint8_t *d, size_t n) {
  std::string s;
  char b[4];
  for (size_t i = 0; i < n; i++) {
    snprintf(b, sizeof(b), "%02X", d[i]);
    if (i != 0)
      s += '.';
    s += b;
  }
  return s;
}

std::string format_frame_line(const ObservedFrame &f) {
  char head[24];
  snprintf(head, sizeof(head), "PID %02X      ", f.id);
  std::string s = head;
  switch (f.status) {
    case FrameStatus::NO_ANSWER:
      return s + "order no answer";
    case FrameStatus::PARTIAL:
      return s + hex_dotted(f.data, f.len) + " partial data received";
    case FrameStatus::VALID:
    case FrameStatus::BAD_CHECKSUM:
      s += hex_dotted(f.data, f.len);
      if (f.source == FrameSource::MASTER)
        s += " - MASTER";
      else if (f.source == FrameSource::SLAVE)
        s += " - SLAVE";
      if (f.status == FrameStatus::BAD_CHECKSUM)
        s += " INVALID";
      return s;
  }
  return s;
}

// ---------------------------------------------------------------- FrameParser
void FrameParser::configure(FrameChecksum cs, uint32_t baud, uint8_t stop_bits) {
  cs_ = cs;
  byte_us_ = lin_byte_time_us(baud, stop_bits);
  gap_us_ = byte_us_ + byte_us_ / 2;  // 1,5 Bytezeiten
  idle_us_ = byte_us_ * 5;
  reset();
}

void FrameParser::reset() {
  for (auto &h : h_)
    h = Hist();
  in_frame_ = false;
  n_ = 0;
  n_before_zero_ = 0;
  stats_ = ParserStats();
}

bool FrameParser::check_crc(const uint8_t *d, size_t dl, uint8_t crc, bool *slave_variant) const {
  *slave_variant = false;
  const uint8_t id = pid_ & 0x3F;
  if (id == 0x3C || id == 0x3D)  // Diagnose: immer classic
    return crc == lin_checksum(d, dl, 0);
  switch (cs_) {
    case FrameChecksum::CLASSIC:
      return crc == lin_checksum(d, dl, 0);
    case FrameChecksum::ENHANCED:
      return crc == lin_checksum(d, dl, pid_);
    case FrameChecksum::ENHANCED_NP:
      if (crc == lin_checksum(d, dl, pid_)) {  // wie der Truma-Kern: passt die Variante mit Parität, kam der Frame vom Slave
        *slave_variant = true;
        return true;
      }
      return crc == lin_checksum(d, dl, id);
  }
  return false;
}

bool FrameParser::complete_prefix(size_t n) const {
  if (n >= 9)
    return true;                       // länger als 8 Daten + Prüfsumme gibt es nicht
  if (n < 2)
    return n == 0;                     // noch keine Daten: der Frame war eine reine Anfrage ohne Antwort
  bool sv;
  return check_crc(buf_, n - 1, buf_[n - 1], &sv);
}

void FrameParser::start_frame(uint8_t pid, uint32_t t) {
  in_frame_ = true;
  pid_ = pid;
  t_pid_ = t;
  t_last_ = t;
  n_ = 0;
  n_before_zero_ = 0;
}

void FrameParser::finish() {
  if (!in_frame_)
    return;
  in_frame_ = false;
  ObservedFrame f;
  f.pid = pid_;
  f.id = pid_ & 0x3F;
  f.t_us = t_pid_;
  const size_t stored = n_ < 9 ? n_ : 9;
  const bool truma = cs_ == FrameChecksum::ENHANCED_NP;
  if (stored == 0) {
    f.status = FrameStatus::NO_ANSWER;
  } else {
    bool sv = false, ok = false;
    if (stored >= 2)
      ok = check_crc(buf_, stored - 1, buf_[stored - 1], &sv);
    if (ok) {
      f.status = FrameStatus::VALID;
      f.len = (uint8_t) (stored - 1);
      memcpy(f.data, buf_, f.len);
    } else if (n_ >= 9) {
      f.status = FrameStatus::BAD_CHECKSUM;
      f.len = 8;
      memcpy(f.data, buf_, 8);
    } else {
      f.status = FrameStatus::PARTIAL;
      f.len = (uint8_t) stored;
      memcpy(f.data, buf_, stored);
    }
    if (truma && (f.status == FrameStatus::VALID || f.status == FrameStatus::BAD_CHECKSUM)) {
      if (f.id == 0x3C)
        f.source = FrameSource::MASTER;
      else if (f.id == 0x3D)
        f.source = FrameSource::SLAVE;
      else
        f.source = sv ? FrameSource::SLAVE : FrameSource::MASTER;
    }
  }
  stats_.frames++;
  switch (f.status) {
    case FrameStatus::VALID: stats_.valid++; break;
    case FrameStatus::BAD_CHECKSUM: stats_.bad_checksum++; break;
    case FrameStatus::PARTIAL: stats_.partial++; break;
    case FrameStatus::NO_ANSWER: stats_.no_answer++; break;
  }
  if (cb_)
    cb_(f);
}

void FrameParser::feed(uint8_t b, uint32_t t) {
  for (int i = 3; i > 0; i--)
    h_[i] = h_[i - 1];
  h_[0].b = b;
  h_[0].t = t;
  h_[0].ok = true;

  const bool header = h_[2].ok && h_[2].b == 0x00 && h_[1].b == 0x55 && lin_pid_valid(b);
  if (header) {
    bool accept = !in_frame_;
    if (!accept) {
      const size_t n0 = n_before_zero_;                    // Bytes vor dem 00
      const bool gap = h_[3].ok && (uint32_t) (h_[2].t - h_[3].t) > gap_us_;
      accept = gap || complete_prefix(n0 < 9 ? n0 : 9);
      if (accept)
        n_ = n0;                                           // 00 und 55 (und das PID-Byte) gehören nicht mehr zum alten Frame
    }
    if (accept) {
      finish();
      start_frame(b, t);
      return;
    }
  }
  if (!in_frame_)
    return;
  if (b == 0x00)
    n_before_zero_ = n_;
  if (n_ < kBuf)
    buf_[n_] = b;
  n_++;
  t_last_ = t;
}

void FrameParser::tick(uint32_t now_us) {
  // Mit Vorzeichen rechnen: now_us kann etwas VOR dem Zeitstempel des letzten Bytes liegen (der Aufrufer nimmt die Zeit, bevor er die Bytes aus dem Ring holt,
  // und der Lese-Task legt währenddessen neue Bytes mit späterem Zeitstempel hinein). Ohne Vorzeichen wäre die Differenz riesig und der Frame würde mitten
  // in der Antwort als "partial data received" abgeschlossen. Der Zähler darf überlaufen (Differenzen unter 35 Minuten).
  if (in_frame_ && (int32_t) (now_us - t_last_) > (int32_t) idle_us_)
    finish();
}

// ---------------------------------------------------------------- TapRing
struct TapRing::Impl {
  TapByte buf[kSize];
  std::atomic<uint32_t> head{0};  // Schreibposition (Erzeuger)
  std::atomic<uint32_t> tail{0};  // Leseposition (Verbraucher)
  std::atomic<uint32_t> dropped{0};
};

TapRing::TapRing() : p_(new Impl()) {}
TapRing::~TapRing() { delete p_; }

bool TapRing::push(uint8_t b, uint32_t t_us) {
  const uint32_t h = p_->head.load(std::memory_order_relaxed);
  const uint32_t t = p_->tail.load(std::memory_order_acquire);
  if (h - t >= kSize) {
    p_->dropped.fetch_add(1, std::memory_order_relaxed);
    return false;
  }
  p_->buf[h & (kSize - 1)] = TapByte{t_us, b};
  p_->head.store(h + 1, std::memory_order_release);
  return true;
}

bool TapRing::pop(TapByte *out) {
  const uint32_t t = p_->tail.load(std::memory_order_relaxed);
  const uint32_t h = p_->head.load(std::memory_order_acquire);
  if (t == h)
    return false;
  *out = p_->buf[t & (kSize - 1)];
  p_->tail.store(t + 1, std::memory_order_release);
  return true;
}

uint32_t TapRing::dropped() const { return p_->dropped.load(std::memory_order_relaxed); }
size_t TapRing::size() const { return p_->head.load(std::memory_order_acquire) - p_->tail.load(std::memory_order_acquire); }
void TapRing::clear() {
  p_->tail.store(p_->head.load(std::memory_order_acquire), std::memory_order_release);
  p_->dropped.store(0, std::memory_order_relaxed);
}

}  // namespace lin
