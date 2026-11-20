#include "master_mqtt.h"

namespace lin_bus_adapter {

MasterMqtt::MasterMqtt(MqttTransport *transport, const AdapterDiscoveryConfig &cfg)
    : transport_(transport), cfg_(cfg), discovery_(build_adapter_discovery(cfg)) {}

void MasterMqtt::on_mqtt_message(const std::string &topic, const std::string &payload, bool retained) {
  if (commands_ != nullptr && commands_->handles(topic)) {
    commands_->on_message(topic, payload, retained);
    return;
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
  };
  auto queue_discovery = [this]() {
    disc_pending_.clear();
    for (size_t i = 0; i < discovery_.size(); i++)
      disc_pending_.push_back(i);
  };
  if (disconnected_event_.exchange(false)) {
    synced_ = false;
    sub_pending_.clear();
    disc_pending_.clear();
    pending_ = info_;  // nach dem nächsten Verbinden alles erneut senden
  }
  if (connected_event_.exchange(false)) {
    synced_ = false;
    queue_subscriptions();
    queue_discovery();
    pending_ = info_;
  }
  if (ha_online_event_.exchange(false) && synced_)
    queue_discovery();
  if (!transport_->connected())
    return;
  if (!synced_) {
    if (!transport_->publish(cfg_.base_topic + "/status", "online", 1, true))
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
  while (!disc_pending_.empty()) {
    const DiscoveryMessage &m = discovery_[disc_pending_.front()];
    if (!transport_->publish(m.topic, m.payload, 1, true))
      return;  // später erneut (Reihenfolge bleibt erhalten)
    disc_pending_.pop_front();
  }
  for (auto it = pending_.begin(); it != pending_.end();) {
    if (!transport_->publish(cfg_.base_topic + "/info/" + it->first, it->second, 0, true))
      break;
    it = pending_.erase(it);
  }
}

}  // namespace lin_bus_adapter
