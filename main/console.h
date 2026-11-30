// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Zeilenorientierte USB-Konsole (UART0) für Debugger, Logsteuerung und Konfiguration.
// Eingabe: eine Zeile je Befehl, "befehl arg1 arg2 ...". Ausgabe: jede Zeile beginnt mit dem Präfix "[DBG] ", damit sie
// sich im Monitor von den ESP-Logs unterscheiden lässt.
// Der Kern (Console) kennt keine ESP-IDF-Funktionen und ist auf dem Host testbar; die UART-Anbindung steht in console_port.*.
#include <functional>
#include <string>
#include <vector>

namespace lin_bus_adapter {

class Console {
 public:
  using Handler = std::function<void(const std::vector<std::string> &args)>;  // args ohne Befehlsnamen
  using Output = std::function<void(const std::string &)>;
  struct Command {
    std::string name;
    std::string help;
    Handler fn;
  };

  static constexpr const char *kPrefix = "[DBG] ";
  static constexpr size_t kMaxLine = 160;

  explicit Console(Output out, bool echo = true);

  void add(const std::string &name, const std::string &help, Handler h);
  void feed(char c);                         // zeichenweise Eingabe (Tastatur/Terminal)
  void execute(const std::string &line);     // eine fertige Zeile ausführen
  void print(const std::string &text);       // Ausgabe; mehrzeiliger Text bekommt je Zeile das Präfix
  const std::vector<Command> &commands() const { return commands_; }

  static std::vector<std::string> tokenize(const std::string &line);

 private:
  Output out_;
  bool echo_;
  std::vector<Command> commands_;
  std::string line_;
  bool last_was_cr_{false};
  int esc_state_{0};  // 0 normal, 1 nach ESC, 2 in ESC [ ...
};

}  // namespace lin_bus_adapter
