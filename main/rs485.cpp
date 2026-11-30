// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "rs485.h"

namespace lin_bus_adapter {

static bool is_letter(uint8_t c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
static bool is_digit(uint8_t c) { return c >= '0' && c <= '9'; }

void Rs485Parser::tick(uint32_t now_ms) {
  if (state_ != State::IDLE && (now_ms - last_ms_) > timeout_ms_) {
    state_ = State::IDLE;
    timeouts_++;
  }
}

void Rs485Parser::feed(uint8_t c, uint32_t now_ms) {
  tick(now_ms);  // zuerst Zeitablauf: ein altes Fragment darf ein neues Zeichen nicht "mitnehmen"
  last_ms_ = now_ms;

  switch (state_) {
    case State::IDLE:
      if (c == '#')
        state_ = State::HASH;
      break;

    case State::HASH:
      if (c == '#') {
        // weitere Start-Hashes (###:)
      } else if (c == ':') {
        state_ = State::LETTERS;
        nletters_ = 0;
        ndigits_ = 0;
        value_ = 0;
        flag_ = Rs485Flag::NONE;
        negative_ = false;
      } else {
        state_ = State::IDLE;
      }
      break;

    case State::LETTERS:
      if (is_letter(c)) {
        code_[nletters_++] = static_cast<char>(c);
        if (nletters_ == 2) {
          code_[2] = '\0';
          state_ = State::DIGITS;
        }
      } else {
        reject();
        state_ = c == '#' ? State::HASH : State::IDLE;  // "#" kann ein neuer Befehl beginnen
      }
      break;

    case State::DIGITS:
      if (is_digit(c)) {
        if (ndigits_ >= 6) {  // mehr als 6 Ziffern
          reject();
          state_ = State::IDLE;
        } else {
          value_ = value_ * 10 + (c - '0');
          ndigits_++;
        }
      } else if ((c == '>' || c == '<') && flag_ == Rs485Flag::NONE && !negative_ && ndigits_ == 0) {
        flag_ = c == '>' ? Rs485Flag::GREATER : Rs485Flag::LESS;  // nur ein Flag, nur direkt nach den Buchstaben
      } else if (c == '-' && !negative_ && ndigits_ == 0) {
        negative_ = true;
      } else if (c == '#') {
        Rs485Command cmd;
        cmd.code[0] = code_[0];
        cmd.code[1] = code_[1];
        cmd.flag = flag_;
        cmd.minus = negative_;
        cmd.value = negative_ ? -static_cast<int32_t>(value_) : static_cast<int32_t>(value_);
        commands_++;
        state_ = State::IDLE;  // das schließende "#" ist KEIN Start des nächsten Befehls
        if (cb_)
          cb_(cmd);
      } else {
        reject();
        state_ = State::IDLE;
      }
      break;
  }
}

bool Rs485Dispatcher::dispatch(const Rs485Command &cmd, std::vector<uint8_t> &response) const {
  auto it = handlers_.find(std::string(cmd.code, 2));
  if (it == handlers_.end())
    return false;  // unbekannt: ignorieren
  response.clear();
  return it->second(cmd, response);
}

}  // namespace lin_bus_adapter
