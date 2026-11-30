// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// RS485-Befehlsprotokoll (der ESP ist immer Slave, antwortet nur auf Anfrage).
//
// Befehl:   #:XX[F][-]n#   -  "#:" + genau 2 Buchstaben + optional Flag + optional "-" + 0..6 Ziffern + "#"
//   Beispiele: #:CI123456#   #:XX-100#   #:XX>-200#   #:XX<123456#
//   * Flag: ">" oder "<" (höchstens eines, direkt nach den Buchstaben, vor dem Vorzeichen). Die Bedeutung legt der Handler fest.
//   * Vorzeichen: "-" darf jeder Zahl vorangestellt werden (auch mit Flag: #:XX>-200#). "+" gibt es nicht.
//     Wertebereich also -999999..999999. "-" ohne Ziffern gilt wie "-0", also Wert 0.
//   * Das abschließende "#" löst den Befehl sofort aus; danach wartet der Parser auf eine neue Startfolge "#:".
//   * Vor dem ":" dürfen beliebig viele "#" stehen (###:CI200# ist gültig).
//   * Ohne Ziffern gilt der Wert 0 (#:CI# == #:CI0# == #:CI># mit Flag ">"). Flag allein ist also gültig.
//   * Groß-/Kleinschreibung der Buchstaben ist relevant.
//   * Ungültiges (falsches Zeichen, mehr als 6 Ziffern, weniger als 2 Buchstaben, zwei Flags, Flag nach Vorzeichen oder Ziffern,
//     zweites "-") verwirft den Befehl. Ein "#" in so
//     einem Fall kann der Beginn eines neuen Befehls sein. Nach einem gültigen Befehl gilt das abschließende "#" NICHT
//     als Anfang des nächsten.
//   * Ein unvollständiger Befehl wird nach cmd_timeout_ms ohne Zeichen verworfen.
// Antworten sind rohe Bytes ohne Rahmung. Auf dieser Schnittstelle erscheint nie etwas anderes (kein Logging).
//
// Reiner Parser/Dispatcher ohne ESP-IDF-Abhängigkeit (host-testbar). Die UART-Anbindung steht in rs485_port.*.
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace lin_bus_adapter {

enum class Rs485Flag : uint8_t { NONE = 0, GREATER = '>', LESS = '<' };

struct Rs485Command {
  char code[3] = {0, 0, 0};       // zwei Buchstaben
  Rs485Flag flag = Rs485Flag::NONE;
  int32_t value = 0;              // -999999..999999
  bool minus = false;             // "-" stand vor der Zahl (auch bei Wert 0: "-0" ist 0 mit minus, "0" und "" sind 0 ohne minus)
};

class Rs485Parser {
 public:
  using Callback = std::function<void(const Rs485Command &)>;
  explicit Rs485Parser(Callback cb, uint32_t cmd_timeout_ms = 1000) : cb_(std::move(cb)), timeout_ms_(cmd_timeout_ms) {}

  void feed(uint8_t byte, uint32_t now_ms);
  void tick(uint32_t now_ms);  // Zeitablauf prüfen, auch ohne neues Zeichen
  void reset() { state_ = State::IDLE; }
  bool idle() const { return state_ == State::IDLE; }

  uint32_t commands() const { return commands_; }
  uint32_t rejected() const { return rejected_; }
  uint32_t timeouts() const { return timeouts_; }

 private:
  enum class State : uint8_t { IDLE, HASH, LETTERS, DIGITS };
  void reject() { rejected_++; }

  Callback cb_;
  uint32_t timeout_ms_;
  State state_{State::IDLE};
  uint32_t last_ms_{0};
  char code_[3] = {0, 0, 0};
  uint8_t nletters_{0};
  uint8_t ndigits_{0};
  Rs485Flag flag_{Rs485Flag::NONE};
  bool negative_{false};
  uint32_t value_{0};  // Betrag, das Vorzeichen steht in negative_
  uint32_t commands_{0}, rejected_{0}, timeouts_{0};
};

// Ordnet den 2-Buchstaben-Codes Handler zu. Unbekannte Befehle werden ignoriert (keine Antwort).
// Handler laufen im RS485-Task: schnell und nicht blockierend arbeiten.
class Rs485Dispatcher {
 public:
  // Handler füllt response (rohe Bytes) und liefert true, wenn geantwortet werden soll.
  using Handler = std::function<bool(const Rs485Command &cmd, std::vector<uint8_t> &response)>;

  void add(const std::string &code, Handler h) { handlers_[code] = std::move(h); }
  bool dispatch(const Rs485Command &cmd, std::vector<uint8_t> &response) const;
  size_t size() const { return handlers_.size(); }

 private:
  std::map<std::string, Handler> handlers_;
};

}  // namespace lin_bus_adapter
