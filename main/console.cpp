// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "console.h"

#include <algorithm>
#include <cctype>
#include "lba_text.h"

namespace lin_bus_adapter {

static std::string lower(std::string s) {
  for (auto &c : s)
    c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
  return s;
}

Console::Console(Output out, bool echo) : out_(std::move(out)), echo_(echo) {
  add("help", LBA_T_CON_HELP_HELP, [this](const std::vector<std::string> &) {
    std::string t = LBA_T_CON_COMMANDS;
    for (const auto &c : commands_)
      t += "\n  " + c.name + " - " + c.help;
    print(t);
  });
}

void Console::add(const std::string &name, const std::string &help, Handler h) {
  const std::string n = lower(name);
  for (auto &c : commands_) {
    if (c.name == n) {
      c.help = help;
      c.fn = std::move(h);
      return;
    }
  }
  commands_.push_back(Command{n, help, std::move(h)});
}

std::vector<std::string> Console::tokenize(const std::string &line) {
  std::vector<std::string> tok;
  std::string cur;
  for (char c : line) {
    if (isspace(static_cast<unsigned char>(c))) {
      if (!cur.empty()) {
        tok.push_back(cur);
        cur.clear();
      }
    } else {
      cur += c;
    }
  }
  if (!cur.empty())
    tok.push_back(cur);
  return tok;
}

void Console::print(const std::string &text) {
  size_t pos = 0;
  while (pos <= text.size()) {
    const size_t nl = text.find('\n', pos);
    const std::string line = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
    out_(std::string(kPrefix) + line + "\n");
    if (nl == std::string::npos)
      break;
    pos = nl + 1;
  }
}

void Console::execute(const std::string &line) {
  auto tok = tokenize(line);
  if (tok.empty())
    return;
  const std::string name = lower(tok[0]);
  tok.erase(tok.begin());
  for (auto &c : commands_) {
    if (c.name == name) {
      c.fn(tok);
      return;
    }
  }
  print(LBA_T_CON_UNKNOWN_A + name + LBA_T_CON_UNKNOWN_B);
}

void Console::feed(char c) {
  // Escape-Sequenzen (Pfeiltasten usw.) ignorieren
  if (esc_state_ == 1) {
    esc_state_ = (c == '[' || c == 'O') ? 2 : 0;
    return;
  }
  if (esc_state_ == 2) {
    if (isalpha(static_cast<unsigned char>(c)) || c == '~')
      esc_state_ = 0;
    return;
  }
  if (c == 0x1B) {
    esc_state_ = 1;
    return;
  }

  if (c == '\r' || c == '\n') {
    if (c == '\n' && last_was_cr_) {  // CRLF zählt als ein Zeilenende
      last_was_cr_ = false;
      return;
    }
    last_was_cr_ = c == '\r';
    if (echo_)
      out_("\r\n");
    const std::string line = line_;
    line_.clear();
    execute(line);
    return;
  }
  last_was_cr_ = false;

  if (c == 0x08 || c == 0x7F) {  // Backspace
    if (!line_.empty()) {
      line_.pop_back();
      if (echo_)
        out_("\b \b");
    }
    return;
  }
  if (c < 0x20 || c > 0x7E)
    return;
  if (line_.size() >= kMaxLine) {
    line_.clear();
    print(LBA_T_CON_LINE_TOO_LONG_A + std::to_string(kMaxLine) + LBA_T_CON_LINE_TOO_LONG_B);
    return;
  }
  line_ += c;
  if (echo_)
    out_(std::string(1, c));
}

}  // namespace lin_bus_adapter
