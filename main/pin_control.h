// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Debugger-Funktion: freie GPIO-Pins zur Laufzeit ändern (USB-Konsole "pin ..." und RS485 "CP"). Reine Logik ohne ESP-IDF-Aufrufe
// (host-testbar); die Hardware kommt über PinHw (pin_hw.cpp).
//
// Regeln:
//  * Nichts wird gespeichert, ein Neustart stellt alles wieder her.
//  * Geschützt (nicht änderbar): RX/TX-Pins von UART0 bis UART2 und der Rollen-Pin. Die Liste kommt von main.cpp.
//    Nicht vorhanden/reserviert: GPIO 6..11 (Flash) und alle Nummern, die der ESP32 nicht hat.
//    Änderbar sind auch die Pins, die die Firmware selbst benutzt (CS, Fault); das stört die laufende Funktion, bis zum Neustart.
//  * GPIO 34..39 sind reine Eingänge ohne Pullup/Pulldown.
//  * Ein Pin, den weder der Debugger noch die Firmware (note()) gesetzt hat, ist "unverändert": Sein Modus ist nicht bekannt.
//    Ein Setzbefehl behandelt ihn wie einen Eingang.
//  * Ausgänge werden als Ein-/Ausgang (INPUT_OUTPUT) betrieben, damit der echte Pegel am Pin lesbar bleibt (Kurzschluss sichtbar).
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace lin_bus_adapter {

enum class PinPull : uint8_t { NONE = 0, UP = 1, DOWN = 2 };
enum class PinMode : uint8_t { INPUT = 0, OUTPUT = 1, UNCHANGED = 2 };
enum class PinResult : uint8_t {
  OK,
  NOT_AVAILABLE,  // Pin gibt es nicht oder er ist reserviert (Flash)
  PROTECTED,      // UART-Pin oder Rollen-Pin
  NOT_SUPPORTED,  // Funktion am Pin nicht möglich (GPIO 34..39: Ausgang, Pullup, Pulldown)
  HW_ERROR,       // der Treiber hat abgelehnt
};

struct PinHw {
  std::function<bool(int pin, bool level)> to_output;   // erst Pegel setzen, dann Richtung umschalten (kein Glitch), keine Pulls
  std::function<bool(int pin, PinPull pull)> to_input;  // Eingang mit diesem Pull
  std::function<bool(int pin, bool level)> set_level;   // Pin ist bereits Ausgang
  std::function<int(int pin)> read_level;               // Pegel am Pin, 0 oder 1
  // Optional: bei einem von der Firmware gesetzten Ausgang (CS) das Lesen des Pegels am Pin einschalten, ohne den Ausgang zu ändern.
  std::function<bool(int pin)> enable_readback;
};

struct PinInfo {
  PinMode mode = PinMode::UNCHANGED;
  bool level = false;  // gelesener Pegel am Pin
  PinPull pull = PinPull::NONE;
  bool pull_known = false;  // false bei "unverändert" und bei Ausgängen (dort ohne Bedeutung, Anzeige 0)
};

struct ProtectedPin {
  int pin;
  std::string name;  // z. B. "UART0 TX", wird in der Meldung genannt
};

class PinControl {
 public:
  PinControl(PinHw hw, std::vector<ProtectedPin> protected_pins);

  static bool exists(int pin);           // ESP32-GPIO, ohne Flash-Pins 6..11
  static bool output_capable(int pin);   // exists und nicht 34..39

  // Pin sperren/zulassen prüfen: OK, NOT_AVAILABLE oder PROTECTED. name (optional) = Name des Schutzgrundes.
  PinResult check(int pin, std::string *protected_name = nullptr) const;

  // Von der Firmware gesetzter Zustand (CS, Fault), damit "status" ihn kennt. Geschützte Pins werden nicht eingetragen.
  void note(int pin, PinMode mode, PinPull pull);

  PinResult to_output(int pin);          // Ausgang; war er schon Ausgang, bleibt der Pegel, sonst Low
  PinResult to_input(int pin);           // Eingang ohne Pull
  PinResult set_high(int pin);           // Eingang: Pullup | Ausgang: High
  PinResult set_low(int pin);            // Eingang: kein Pull | Ausgang: Low
  PinResult set_low_pulldown(int pin);   // Eingang: Pulldown | Ausgang: Low
  PinResult status(int pin, PinInfo *out);

  std::vector<int> usable_pins() const;  // alle Pins, die der Debugger ändern darf, aufsteigend

 private:
  struct State {
    PinMode mode = PinMode::UNCHANGED;
    PinPull pull = PinPull::NONE;
  };
  PinResult make_input_(int pin, PinPull pull);

  PinHw hw_;
  std::vector<ProtectedPin> protected_;
  std::map<int, State> state_;
  mutable std::mutex mu_;  // Konsole und RS485 greifen aus verschiedenen Tasks zu
};

}  // namespace lin_bus_adapter
