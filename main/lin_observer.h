// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Observer: liest einen LIN-Bus nur mit und gibt jeden Frame als Zeile aus (INFO im Log). Reine Logik, host-testbar.
//
// Die Bytes kommen aus zwei möglichen Quellen, immer über tap():
//  * ein Slave-Gerät ist aktiv (z. B. Truma): der UART-Shim reicht jedes vom Slave gelesene Byte weiter (UART-Task, Core 0),
//  * kein Slave aktiv: ein kleiner Lese-Task des Observers besitzt den UART (lin_observer_port.cpp).
// Eine dritte Quelle (GPIO-Flanken, Alde-Beobachter-Eingang) liefert dieselbe Art Bytes (Break als 0x00); der Observer weiß nicht, woher sie kommen.
// tap() tut nur eines: das Byte samt Zeitstempel in einen Ringpuffer legen (nicht blockierend, ist er voll, geht nur das Beobachtungs-
// Byte verloren). loop() läuft in der Main-Loop, wertet den Puffer mit dem Frame-Parser aus und bedient zwei Abnehmer:
//  * Zeilen-Sink (set_line_sink): jede Zeile für das Log, auch ungültige und unvollständige Frames (der Sniffer),
//  * Frame-Sink (set_frame_sink): nur GÜLTIGE Frames (Parität und Prüfsumme geprüft) mit Zeitstempel, für einen Dekoder.
// Beide sind unabhängig und optional; ein Dekoder braucht den Zeilen-Sink nicht (slave.observer aus), der Parser läuft trotzdem.
// Beide Sinks werden aus loop() aufgerufen, also im Kontext der Main-Loop.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

#include "lin_frame_parser.h"

namespace lin_bus_adapter {

class LinObserver {
 public:
  using LineFn = std::function<void(const std::string &)>;
  using FrameFn = std::function<void(const lin::ObservedFrame &)>;

  void set_line_sink(LineFn f) { sink_ = std::move(f); }
  void set_frame_sink(FrameFn f) { frame_sink_ = std::move(f); }
  void configure(lin::FrameChecksum cs, uint32_t baud, uint8_t stop_bits);

  // Erzeugerseite, aus dem UART-Task aufrufbar (Signatur passt zum Abgriff im UART-Shim, ctx = this).
  static void tap(void *ctx, const uint8_t *data, size_t len, uint32_t t_us);

  // Verbraucherseite (Main-Loop): Puffer leeren, Parser füttern, Ruhe erkennen, Zeilen ausgeben.
  void loop(uint32_t now_us);

  uint32_t dropped() const { return ring_.dropped(); }
  const lin::ParserStats &stats() const { return parser_.stats(); }
  lin::FrameChecksum checksum() const { return parser_.checksum(); }

 private:
  lin::TapRing ring_;
  lin::FrameParser parser_;
  LineFn sink_;
  FrameFn frame_sink_;
  uint32_t dropped_reported_ = 0;
  bool configured_ = false;
};

}  // namespace lin_bus_adapter
