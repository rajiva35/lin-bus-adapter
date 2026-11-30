// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Befehle an den Adapter selbst über MQTT (nicht an ein Gerät), z. B. <base>/ota/start. Rollenunabhängig: TrumaBridge (Slave) und
// MasterMqtt (Master) leiten Abo und Nachrichten hierher. Ein Befehl ist nur gültig, wenn die Nutzlast genau "PRESS" ist
// (Home-Assistant-Button, Groß-/Kleinschreibung egal) und die Nachricht NICHT retained ist: eine retained Nachricht würde nach
// jedem Neustart und Reconnect erneut ausgeführt.
// on_message läuft im MQTT-Task und stellt nur in die Warteschlange; die Handler laufen in dispatch() im Aufruf-Task (Main-Loop).
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace lin_bus_adapter {

class AdapterCommands {
 public:
  using Handler = std::function<void()>;

  // Vor dem Start des Netzwerks aufrufen (Topics werden beim Verbinden abonniert).
  void add(const std::string &topic, Handler h) { handlers_[topic] = std::move(h); }
  std::vector<std::string> topics() const {
    std::vector<std::string> t;
    for (const auto &h : handlers_)
      t.push_back(h.first);
    return t;
  }
  bool handles(const std::string &topic) const { return handlers_.count(topic) != 0; }

  // MQTT-Task.
  void on_message(const std::string &topic, const std::string &payload, bool retained) {
    if (retained || !handles(topic) || !is_press(payload))
      return;
    std::lock_guard<std::mutex> lock(mu_);
    if (pending_.size() < kMax)
      pending_.push_back(topic);
  }

  // Main-Loop: führt die wartenden Befehle aus.
  void dispatch() {
    std::deque<std::string> p;
    {
      std::lock_guard<std::mutex> lock(mu_);
      p.swap(pending_);
    }
    for (const auto &t : p)
      handlers_[t]();
  }

 private:
  static bool is_press(const std::string &p) {
    static const char kPress[] = "PRESS";
    if (p.size() != 5)
      return false;
    for (size_t i = 0; i < 5; i++)
      if ((p[i] & ~0x20) != kPress[i])  // nur Buchstaben vergleichen (Groß-/Kleinschreibung)
        return false;
    return true;
  }
  static constexpr size_t kMax = 8;
  std::map<std::string, Handler> handlers_;
  std::mutex mu_;
  std::deque<std::string> pending_;
};

}  // namespace lin_bus_adapter
