// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Frame-Parser für einen mitgelesenen LIN-Bus (nur Empfang, kein Senden). Reine Logik ohne ESP-IDF, host-testbar.
//
// Eingabe: Bytes mit Zeitstempel (µs, 32 Bit, Überlauf erlaubt), so wie ein UART sie liefert. Ein Break erscheint dabei als Byte 0x00.
// Ausgabe: je Frame ein ObservedFrame (gültig, Prüfsumme falsch, keine Antwort, unvollständig).
//
// Frame-Anfang: die Folge 00 55 <PID mit gültiger Parität>. Weil die Bytes keine Break-Ereignisse tragen, kann dieselbe Folge in den Nutzdaten
// stehen. Mitten in einem Frame gilt sie deshalb nur als neuer Anfang, wenn (a) vor dem 00 eine Lücke von mehr als 1,5 Bytezeiten liegt, oder
// (b) der Frame davor schon vollständig war (Prüfsumme passt, oder 9 Bytes = 8 Daten + Prüfsumme, oder noch keine Daten). Sonst bleibt sie
// Datum. Grenze: mit ungenauen Zeitstempeln (gebündelt gelesene Bytes) und einem unvollständigen Frame davor kann ein Anfang fehlen oder ein
// Datum fälschlich als Anfang gelten; es entstehen dann höchstens ein bis zwei falsche Zeilen, danach stimmt es wieder.
// Das Frame-Ende steht fest, wenn der nächste Anfang kommt oder tick() eine Ruhe von mehr als 5 Bytezeiten sieht.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace lin {

// Prüfsumme des Busses. ENHANCED_NP: Truma-Variante, Master-Frames mit der PID ohne Paritätsbits, Slave-Frames enhanced (geschützte PID).
enum class FrameChecksum : uint8_t { CLASSIC, ENHANCED, ENHANCED_NP };

enum class FrameSource : uint8_t { UNKNOWN, MASTER, SLAVE };            // wer die Datenbytes gesendet hat (nur beim Truma-Profil bekannt)
enum class FrameStatus : uint8_t { VALID, BAD_CHECKSUM, NO_ANSWER, PARTIAL };

struct ObservedFrame {
  uint8_t pid = 0;      // geschütztes PID-Byte, wie empfangen
  uint8_t id = 0;       // Frame-ID (PID & 0x3F)
  uint8_t data[9] = {};  // Daten; bei PARTIAL alle empfangenen Bytes
  uint8_t len = 0;
  FrameStatus status = FrameStatus::VALID;
  FrameSource source = FrameSource::UNKNOWN;
  uint32_t t_us = 0;    // Zeitstempel des PID-Bytes
};

struct ParserStats {
  uint32_t frames = 0, valid = 0, bad_checksum = 0, partial = 0, no_answer = 0;
};

// Hilfsfunktionen (auch einzeln testbar)
uint8_t lin_parity_pid(uint8_t id);                                                  // ID (0..63) -> geschützte PID
bool lin_pid_valid(uint8_t pid);                                                     // Paritätsbits stimmen
uint8_t lin_checksum(const uint8_t *data, size_t len, uint8_t init);                 // Summe mit Übertrag, invertiert; init = 0 (classic) oder PID
const char *frame_checksum_name(FrameChecksum c);                                    // "classic", "enhanced", "enhanced-np"
bool parse_frame_checksum(const std::string &s, FrameChecksum *out);                 // umgekehrt, false bei unbekanntem Namen
uint32_t lin_byte_time_us(uint32_t baud, uint8_t stop_bits);                         // Dauer eines Bytes (1 Start + 8 Daten + Stoppbits)

// Eine Log-Zeile je Frame, "PID 0C      22.05.00.01.00.00.80.80", ohne Zeitangabe und Präfix.
//   gültig:       PID %02X      <hex>[ - MASTER| - SLAVE]
//   falsche CRC:  PID %02X      <hex>[ - MASTER| - SLAVE] INVALID
//   keine Antwort: PID %02X      order no answer
//   unvollständig: PID %02X      <hex> partial data received
std::string format_frame_line(const ObservedFrame &f);

class FrameParser {
 public:
  using FrameCallback = std::function<void(const ObservedFrame &)>;

  void set_callback(FrameCallback cb) { cb_ = std::move(cb); }
  // Einstellungen des Busses. Setzt den Parser zurück. truma_source = FrameChecksum::ENHANCED_NP (Quelle master/slave wird bestimmt).
  void configure(FrameChecksum cs, uint32_t baud, uint8_t stop_bits);
  void reset();

  void feed(uint8_t byte, uint32_t t_us);
  // Regelmäßig aufrufen (z. B. alle 10 ms): beendet einen Frame nach Ruhe, auch wenn kein weiterer Anfang kommt.
  void tick(uint32_t now_us);

  const ParserStats &stats() const { return stats_; }
  FrameChecksum checksum() const { return cs_; }

 private:
  static constexpr size_t kBuf = 12;
  struct Hist { uint8_t b = 0; uint32_t t = 0; bool ok = false; };

  void finish();
  void start_frame(uint8_t pid, uint32_t t);
  bool complete_prefix(size_t n) const;  // die ersten n Bytes sind ein vollständiger Frame (Prüfsumme passt oder 9 Bytes)
  bool check_crc(const uint8_t *d, size_t dl, uint8_t crc, bool *slave_variant) const;

  FrameChecksum cs_ = FrameChecksum::ENHANCED;
  uint32_t byte_us_ = 1146, gap_us_ = 1719, idle_us_ = 5730;
  FrameCallback cb_;
  ParserStats stats_;

  Hist h_[4];                     // h_[0] = jüngstes Byte
  bool in_frame_ = false;
  uint8_t pid_ = 0;
  uint32_t t_pid_ = 0, t_last_ = 0;
  uint8_t buf_[kBuf] = {};
  size_t n_ = 0;                  // Zahl der Bytes nach der PID (auch über kBuf hinaus mitgezählt)
  size_t n_before_zero_ = 0;      // n_ unmittelbar vor dem zuletzt gelesenen 0x00
};

// Einzelner Erzeuger, einzelner Verbraucher (z. B. UART-Task -> Main-Loop). Nicht blockierend; ist der Puffer voll, wird das Byte verworfen
// und gezählt (Beobachtungsmaterial geht verloren, der Leser des Busses wird nie aufgehalten).
struct TapByte {
  uint32_t t_us;
  uint8_t b;
};

class TapRing {
 public:
  static constexpr size_t kSize = 512;  // Zweierpotenz
  TapRing();
  ~TapRing();
  TapRing(const TapRing &) = delete;
  TapRing &operator=(const TapRing &) = delete;
  bool push(uint8_t b, uint32_t t_us);       // Erzeuger
  bool pop(TapByte *out);                    // Verbraucher
  uint32_t dropped() const;                  // verworfene Bytes seit Start
  size_t size() const;                       // ungefähr belegte Plätze
  void clear();                              // nur im Ruhezustand (Erzeuger und Verbraucher halten an)

 private:
  struct Impl;
  Impl *p_;
};

}  // namespace lin
