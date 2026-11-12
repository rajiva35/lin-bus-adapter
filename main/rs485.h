#pragma once
// RS485-Befehlsprotokoll (der ESP ist immer Slave, antwortet nur auf Anfrage).
//
// Befehl:   #:XXn#   -  "#:" + genau 2 Buchstaben + 0..6 Ziffern + "#"   (Beispiel #:CI123456#)
//   * Das abschließende "#" löst den Befehl sofort aus; danach wartet der Parser auf eine neue Startfolge "#:".
//   * Vor dem ":" dürfen beliebig viele "#" stehen (###:CI200# ist gültig).
//   * Ohne Ziffern gilt der Wert 0 (#:CI# == #:CI0#).
//   * Groß-/Kleinschreibung der Buchstaben ist relevant.
//   * Ungültiges (falsches Zeichen, mehr als 6 Ziffern, weniger als 2 Buchstaben) verwirft den Befehl. Ein "#" in so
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

struct Rs485Command {
  char code[3] = {0, 0, 0};  // zwei Buchstaben
  uint32_t value = 0;        // 0..999999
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
  uint32_t value_{0};
  uint32_t commands_{0}, rejected_{0}, timeouts_{0};
};

// Ordnet den 2-Buchstaben-Codes Handler zu. Unbekannte Befehle werden ignoriert (keine Antwort).
// Handler laufen im RS485-Task: schnell und nicht blockierend arbeiten.
class Rs485Dispatcher {
 public:
  // Handler füllt response (rohe Bytes) und liefert true, wenn geantwortet werden soll.
  using Handler = std::function<bool(uint32_t value, std::vector<uint8_t> &response)>;

  void add(const std::string &code, Handler h) { handlers_[code] = std::move(h); }
  bool dispatch(const Rs485Command &cmd, std::vector<uint8_t> &response) const;
  size_t size() const { return handlers_.size(); }

 private:
  std::map<std::string, Handler> handlers_;
};

}  // namespace lin_bus_adapter
