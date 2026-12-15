// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "master_mqtt.h"

namespace lin_bus_adapter {

MasterMqtt::MasterMqtt(MqttTransport *transport, const AdapterDiscoveryConfig &cfg)
    : transport_(transport), cfg_(cfg), discovery_(build_adapter_discovery(cfg)) {}

void MasterMqtt::on_mqtt_message(const std::string &topic, const std::string &payload, bool retained) {
  if (commands_ != nullptr && commands_->handles(topic)) {
    commands_->on_message(topic, payload, retained);
    return;
  }
  for (size_t i = 0; i < devs_.size(); i++) {  // Befehl eines Master-Geräts: nur einreihen (retained wird bewusst ignoriert, sonst Wiederholung nach jedem Reconnect)
    const std::string &root = devs_[i].root;
    if (topic.size() > root.size() && topic.compare(0, root.size(), root) == 0 && topic[root.size()] == '/') {
      if (!retained) {
        std::lock_guard<std::mutex> lock(rx_mu_);
        if (dev_rx_.size() < kMaxDevRx)
          dev_rx_.push_back({i, topic.substr(root.size() + 1), payload});
      }
      return;
    }
  }
  // Home Assistant ist (neu) gestartet: Discovery erneut senden. Eine retained Nachricht stammt aus einem früheren Start -> ignorieren.
  if (cfg_.enabled && !retained && topic == cfg_.discovery_prefix + "/status" && payload == "online")
    ha_online_event_ = true;
}

void MasterMqtt::set_info(const std::string &key, const std::string &value) {
  auto it = info_.find(key);
  if (it != info_.end() && it->second == value)
    return;
  info_[key] = value;
  pending_[key] = value;
}

void MasterMqtt::loop() {
  auto queue_subscriptions = [this]() {
    sub_pending_.clear();
    if (cfg_.enabled)
      sub_pending_.push_back(cfg_.discovery_prefix + "/status");
    if (commands_ != nullptr)
      for (const auto &t : commands_->topics())
        sub_pending_.push_back(t);
    for (const Dev &d : devs_)
      for (const auto &suf : d.dev->command_suffixes())
        sub_pending_.push_back(d.root + "/" + suf);
  };
  auto queue_discovery = [this]() {
    disc_pending_.clear();
    for (size_t i = 0; i < discovery_.size(); i++)
      disc_pending_.push_back(i);
  };
  const bool disconnected = disconnected_event_.exchange(false);
  const bool connected = connected_event_.exchange(false);
  if (disconnected) {
    synced_ = false;
    sub_pending_.clear();
    disc_pending_.clear();
    pending_ = info_;  // nach dem nächsten Verbinden alles erneut senden
  }
  if (connected) {
    synced_ = false;
    queue_subscriptions();
    queue_discovery();
    pending_ = info_;
  }
  if (disconnected || connected) {  // Geräte: Wartendes ist veraltet, nach dem Verbinden alle retained Werte vollständig erneut
    dev_out_.clear();
    dev_full_ = true;
  }
  if (ha_online_event_.exchange(false) && synced_) {
    queue_discovery();
    dev_full_ = true;  // auch die Discovery-Nachrichten der Geräte (MqttOut::absolute) und ihre Werte erneut
  }
  if (!transport_->connected())
    return;
  if (!synced_) {
    if (!devices_only_ && !transport_->publish(cfg_.base_topic + "/status", "online", 1, true))
      return;  // später erneut
    synced_ = true;
  }
  while (!sub_pending_.empty()) {
    if (!transport_->subscribe(sub_pending_.front(), 1))
      return;  // später erneut
    sub_pending_.pop_front();
  }
  if (commands_ != nullptr)
    commands_->dispatch();
  {  // Befehle an Master-Geräte (Main-Loop)
    std::deque<Rx> rx;
    {
      std::lock_guard<std::mutex> lock(rx_mu_);
      rx.swap(dev_rx_);
    }
    for (const Rx &m : rx)
      devs_[m.dev].dev->on_command(m.suffix, m.payload);
  }
  while (!disc_pending_.empty()) {
    const DiscoveryMessage &m = discovery_[disc_pending_.front()];
    if (!transport_->publish(m.topic, m.payload, 1, true))
      return;  // später erneut (Reihenfolge bleibt erhalten)
    disc_pending_.pop_front();
  }
  for (auto it = pending_.begin(); it != pending_.end();) {
    // Schlüssel ohne "/" liegen unter <base>/info/<key>, mit "/" direkt unter <base>/<key> (z. B. "lin/bus_fault")
    const bool direct = it->first.find('/') != std::string::npos;
    if (!transport_->publish(cfg_.base_topic + (direct ? "/" : "/info/") + it->first, it->second, 0, true))
      break;
    it = pending_.erase(it);
  }
  // Werte der Master-Geräte: sammeln, dann in Reihenfolge veröffentlichen (bei Fehlschlag später erneut)
  if (!devs_.empty()) {
    for (Dev &d : devs_) {
      std::vector<MqttOut> o;
      d.dev->collect(dev_full_, &o);
      if (d.bus_fault) {  // Busfehler des Geräts: nur bei Änderung, nach (erneutem) Verbinden immer
        const int f = d.bus_fault() ? 1 : 0;
        if (dev_full_ || f != d.last_fault)
          o.push_back({d.fault_suffix, f ? "ON" : "OFF", true});
        d.last_fault = f;
      }
      for (MqttOut &m : o) {
        const std::string topic = m.absolute ? m.suffix : d.root + "/" + m.suffix;
        if (m.retained)  // ein neuer Wert ersetzt einen noch wartenden desselben Topics
          for (auto it = dev_out_.begin(); it != dev_out_.end();) {
            if (it->retained && it->topic == topic)
              it = dev_out_.erase(it);
            else
              ++it;
          }
        if (dev_out_.size() >= kMaxDevOut)
          dev_out_.pop_front();
        dev_out_.push_back({topic, std::move(m.payload), m.retained, m.qos});
      }
    }
    dev_full_ = false;
    while (!dev_out_.empty()) {
      const Out &m = dev_out_.front();
      if (!transport_->publish(m.topic, m.payload, m.qos, m.retained))
        break;  // später erneut (Reihenfolge bleibt erhalten)
      dev_out_.pop_front();
    }
  }
}

}  // namespace lin_bus_adapter
