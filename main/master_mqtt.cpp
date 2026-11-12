#include "master_mqtt.h"

namespace lin_bus_adapter {

void MasterMqtt::set_info(const std::string &key, const std::string &value) {
  auto it = info_.find(key);
  if (it != info_.end() && it->second == value)
    return;
  info_[key] = value;
  pending_[key] = value;
}

void MasterMqtt::loop() {
  if (disconnected_event_.exchange(false)) {
    synced_ = false;
    pending_ = info_;  // nach dem nächsten Verbinden alles erneut senden
  }
  if (connected_event_.exchange(false)) {
    synced_ = false;
    pending_ = info_;
  }
  if (!transport_->connected())
    return;
  if (!synced_) {
    if (!transport_->publish(base_ + "/status", "online", 1, true))
      return;  // später erneut
    synced_ = true;
  }
  for (auto it = pending_.begin(); it != pending_.end();) {
    if (!transport_->publish(base_ + "/info/" + it->first, it->second, 0, true))
      break;
    it = pending_.erase(it);
  }
}

}  // namespace lin_bus_adapter
