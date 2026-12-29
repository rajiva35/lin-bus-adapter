// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "master_mqtt.h"

namespace lin_bus_adapter {

MasterMqtt::MasterMqtt(MqttTransport *transport, const AdapterDiscoveryConfig &cfg)
    : transport_(transport), cfg_(cfg) {
  for (size_t first = 0; first < kAdapterDiscoveryMessages; first += kAdapterDiscoveryPart)  // in Teilen: weniger RAM beim Senden
    add_discovery_source([first](const AdapterDiscoveryConfig &c, std::vector<DiscoveryMessage> *out) {
      AdapterDiscoveryConfig part = c;
      part.part_first = first;
      part.part_count = kAdapterDiscoveryPart;
      *out = build_adapter_discovery(part);
    });
}

void MasterMqtt::add_discovery_source(DiscoveryGen gen) {
  std::vector<DiscoveryMessage> v;
  gen(cfg_, &v);
  bool content = false;
  for (const DiscoveryMessage &m : v) {
    if (!m.payload.empty())
      content = true;
    else if (m.only_known ? transport_->published_before(m.topic) : transport_->removal_needed(m.topic))
      discovery_.add(m);  // Entfernen-Nachricht: bleibt nur gespeichert, wenn sie auch gesendet wird
  }
  discovery_.finish();
  if (content)
    sources_.push_back(std::move(gen));
}

void MasterMqtt::add_discovery_group(bool active, DiscoveryGen gen) {
  if (active) {
    add_discovery_source(std::move(gen));
    return;
  }
  std::vector<DiscoveryMessage> v;
  gen(cfg_, &v);
  for (DiscoveryMessage &m : v) {
    std::string().swap(m.payload);  // inaktiv: nur Entfernen
    if (m.only_known ? transport_->published_before(m.topic) : transport_->removal_needed(m.topic))
      discovery_.add(m);
  }
  discovery_.finish();
}

void MasterMqtt::reset_discovery_(DiscPhase phase) {
  disc_phase_ = phase;
  disc_src_ = 0;
  disc_msg_ = 0;
  disc_cur_valid_ = false;
  std::vector<DiscoveryMessage>().swap(disc_cur_);
}

bool MasterMqtt::send_discovery_() {
  while (disc_phase_ == DiscPhase::SOURCES) {
    if (disc_src_ >= sources_.size()) {
      disc_phase_ = DiscPhase::STORE;
      disc_msg_ = 0;
      break;
    }
    if (!disc_cur_valid_) {  // Gruppe erst jetzt erzeugen; nur Nachrichten mit Inhalt (die Entfernen-Nachrichten kommen aus dem Speicher)
      std::vector<DiscoveryMessage>().swap(disc_cur_);
      sources_[disc_src_](cfg_, &disc_cur_);
      for (size_t i = disc_cur_.size(); i-- > 0;)
        if (disc_cur_[i].payload.empty())
          disc_cur_.erase(disc_cur_.begin() + (long) i);
      disc_msg_ = 0;
      disc_cur_valid_ = true;
    }
    while (disc_msg_ < disc_cur_.size()) {
      const DiscoveryMessage &m = disc_cur_[disc_msg_];
      if (!transport_->publish(m.topic, m.payload, 1, true))
        return false;  // später erneut (die Nummer bleibt stehen, die Reihenfolge bleibt erhalten)
      disc_msg_++;
    }
    std::vector<DiscoveryMessage>().swap(disc_cur_);  // Gruppe gesendet: Speicher zurück
    disc_cur_valid_ = false;
    disc_src_++;
    if (disc_hook_)
      disc_hook_((unsigned) disc_src_, (unsigned) sources_.size() + 1);
  }
  if (disc_phase_ == DiscPhase::STORE) {
    std::string topic, payload;
    while (discovery_.get(disc_msg_, &topic, &payload)) {
      if (!transport_->publish(topic, payload, 1, true))
        return false;
      disc_msg_++;
    }
    disc_phase_ = DiscPhase::DONE;
    if (disc_hook_)
      disc_hook_((unsigned) sources_.size() + 1, (unsigned) sources_.size() + 1);
  }
  return true;
}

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

void MasterMqtt::request_full_() {
  for (Dev &d : devs_)
    d.full = true;
}

bool MasterMqtt::flush_devices_() {
  while (!dev_out_.empty()) {
    const Out &m = dev_out_.front();
    if (!transport_->publish(m.topic, m.payload, m.qos, m.retained))
      return false;  // später erneut (Reihenfolge bleibt erhalten)
    dev_out_.pop_front();
  }
  return true;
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
  auto queue_discovery = [this]() { reset_discovery_(DiscPhase::SOURCES); };
  const bool disconnected = disconnected_event_.exchange(false);
  const bool connected = connected_event_.exchange(false);
  if (disconnected) {
    synced_ = false;
    sub_pending_.clear();
    reset_discovery_(DiscPhase::DONE);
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
    request_full_();
  }
  if (ha_online_event_.exchange(false) && synced_) {
    queue_discovery();
    request_full_();   // auch die Discovery-Nachrichten der Geräte (MqttOut::absolute) und ihre Werte erneut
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
    {
      std::lock_guard<std::mutex> lock(rx_mu_);
      rx_work_.swap(dev_rx_);
    }
    for (const Rx &m : rx_work_)
      devs_[m.dev].dev->on_command(m.suffix, m.payload);
    rx_work_.clear();
  }
  if (!send_discovery_())
    return;
  for (auto it = pending_.begin(); it != pending_.end();) {
    // Schlüssel ohne "/" liegen unter <base>/info/<key>, mit "/" direkt unter <base>/<key> (z. B. "lin/bus_fault")
    const bool direct = it->first.find('/') != std::string::npos;
    if (!transport_->publish(cfg_.base_topic + (direct ? "/" : "/info/") + it->first, it->second, 0, true))
      break;
    it = pending_.erase(it);
  }
  // Werte der Geräte, reihum: Das nächste Gerät wird erst abgefragt, wenn alles Bisherige angenommen ist. So wartet nie mehr als die Ausgabe eines Geräts
  // (BT-Devices liefern je Abfrage höchstens einen Sensor mit Werten), und bei vollem Sender geht nichts verloren.
  for (size_t n = 0; n < devs_.size() && flush_devices_(); n++) {
    Dev &d = devs_[next_dev_ % devs_.size()];
    next_dev_ = (next_dev_ + 1) % devs_.size();
    std::vector<MqttOut> o;
    d.dev->collect(d.full, &o);
    if (d.bus_fault) {  // Busfehler des Geräts: nur bei Änderung, nach (erneutem) Verbinden immer
      const int f = d.bus_fault() ? 1 : 0;
      if (d.full || f != d.last_fault)
        o.push_back({d.fault_suffix, f ? "ON" : "OFF", true});
      d.last_fault = f;
    }
    d.full = false;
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
  flush_devices_();
}

}  // namespace lin_bus_adapter
