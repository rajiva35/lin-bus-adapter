// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Debug-Slave: antwortet auf den Header einer eingestellten Frame-ID mit festen Daten (Prüfstand für die Master-Entwicklung, zwei Adapter am Bus).
// Reine Logik ohne ESP-IDF, host-testbar. Der Port (main/lin_responder_port.cpp) füttert on_byte() mit jedem Byte des Busses, so wie der Observer sie
// bekommt (ein Break erscheint als Byte 0x00), und sendet die zurückgegebenen Bytes.
//
// Ablauf: 00 (Break), 55 (Sync), PID mit gültiger Parität. Steht die ID in der Tabelle, liefert on_byte() bei der PID die Antwort (Daten und
// Prüfsumme) zurück. LIN ist eine Einzeldraht-Leitung: die eigene Antwort kommt als Echo auf dem Empfang zurück. Die nächsten n Bytes gelten deshalb
// als Echo (sie werden verglichen und nicht als neuer Header gedeutet). Bleibt das Echo aus (Lücke > 3 Bytezeiten, gerechnet ab on_sent()), zählt das als
// echo_missing, und das Byte wird wieder als Bus-Byte ausgewertet; ein abweichendes Echo zählt als echo_mismatch, ein vollständiges als echo_ok.
// Grenzen: Die Folge 00 55 <gültige PID einer Tabellen-ID> kann in Nutzdaten eines fremden Frames stehen und würde dann beantwortet; ohne
// Break-Ereignis (nur Bytes) ist das nicht auszuschließen, im Prüfstand aber unwahrscheinlich. Die Tabelle gilt nur für Frames, die der Slave sendet
// (der Master liest): Sendet der Master auf derselben ID selbst Daten, kollidiert die Antwort mit ihnen (Echo-Fehler).
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

#include "lin_frame_parser.h"

namespace lin {

class LinResponder {
 public:
  static constexpr size_t kMaxData = 8;
  static constexpr size_t kMaxFrame = kMaxData + 1;  // Daten + Prüfsumme

  struct Entry {
    uint8_t id = 0;
    uint8_t len = 0;
    uint8_t data[kMaxData] = {};
  };
  struct Stats {
    uint32_t responses = 0;     // gesendete Antworten
    uint32_t no_entry = 0;      // Header einer ID ohne Eintrag (gehört einem anderen Slave)
    uint32_t bad_pid = 0;       // Header mit falscher Parität
    uint32_t echo_ok = 0;        // eigene Antwort vollständig und unverändert als Echo zurückgekommen
    uint32_t echo_missing = 0;   // Echo blieb aus oder kam zu spät (Lücke > 3 Bytezeiten): kein Echo auf RX, oder der Treiber liefert die Bytes verspätet aus
    uint32_t echo_mismatch = 0;  // Echo weicht ab (Kollision mit einem anderen Sender)
    uint32_t max_latency_us = 0;  // längste Zeit von der PID bis zum Start des Sendens (vom Port gemeldet)
  };

  // Leitung: bestimmt die Bytezeit (Lücken) und die Prüfsumme der Antwort (ENHANCED und ENHANCED_NP: mit der geschützten PID, CLASSIC: ohne).
  void configure(FrameChecksum cs, uint32_t baud, uint8_t stop_bits);

  // Tabelle (Konsolen-Task schreibt, Lese-Task liest; durch eine Sperre geschützt). len 1..kMaxData, id 0..63.
  bool set(uint8_t id, const uint8_t *data, size_t len);
  bool remove(uint8_t id);  // false: es gab keinen Eintrag
  void clear();
  std::vector<Entry> list() const;  // nach ID aufsteigend
  size_t size() const;

  // Ein Byte vom Bus (auch Echo-Bytes der eigenen Antwort). Rückgabe: Anzahl der zu sendenden Bytes (0 = nichts), out hat Platz für kMaxFrame.
  size_t on_byte(uint8_t b, uint32_t t_us, uint8_t out[kMaxFrame]);
  // Der Port ruft es nach dem Senden auf (das Schreiben blockiert, bis alles draußen ist): t_us = jetzt, latency_us = PID bis Sendebeginn.
  void on_sent(uint32_t t_us, uint32_t latency_us);

  Stats stats() const;
  void reset_stats();

 private:
  enum class St : uint8_t { IDLE, BREAK, SYNC, ECHO };

  void to_idle() { st_ = St::IDLE; }

  mutable std::mutex mu_;  // schützt die Tabelle und die Zähler (kurz gehalten)
  Entry table_[64];
  bool used_[64] = {};
  Stats stats_;

  FrameChecksum cs_ = FrameChecksum::ENHANCED;
  uint32_t byte_us_ = 1146, gap_us_ = 3438;  // Bytezeit; Lücke, ab der ein Header oder ein Echo als abgerissen gilt (3 Bytezeiten)
  St st_ = St::IDLE;
  uint32_t t_last_ = 0;
  uint8_t echo_[kMaxFrame] = {};
  size_t echo_n_ = 0, echo_pos_ = 0;
};

}  // namespace lin
