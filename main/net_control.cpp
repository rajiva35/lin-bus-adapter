#include "net_control.h"

#include "esp_log.h"

namespace lin_bus_adapter {

static const char *const TAG = "lba_net";

NetControl::NetControl(Config &cfg, NetOps ops) : cfg_(cfg), ops_(std::move(ops)) {
  // Prüfung beim Setzen von wifi.enable (gilt für "cfg set" auf der Konsole wie für set_wifi()).
  NetOps *ops_ptr = &ops_;
  Config *cfg_ptr = &cfg_;
  cfg_.set_guard([ops_ptr, cfg_ptr](const std::string &name, const std::string &value, std::string *err) {
    if (name != "wifi.enable")
      return true;
    if (value == "1" && cfg_ptr->get("wifi.ssid").empty()) {
      if (err)
        *err = "keine SSID gesetzt (erst cfg set wifi.ssid ...)";
      return false;
    }
    if (value == "0" && ops_ptr->ota_busy && ops_ptr->ota_busy()) {
      if (err)
        *err = "OTA läuft, erst abbrechen";
      return false;
    }
    return true;
  });
}

void NetControl::boot() {
  std::lock_guard<std::mutex> lock(mu_);
  if (cfg_.wifi_enabled()) {
    apply_locked_();
  } else if (cfg_.get_bool("wifi.enable")) {
    ESP_LOGW(TAG, "wifi.enable ist an, aber wifi.ssid ist leer: WLAN, MQTT und OTA bleiben aus");
  } else {
    ESP_LOGI(TAG, "WLAN, MQTT und OTA aus (wifi.enable off; cfg set wifi.ssid ..., cfg set wifi.enable on, cfg save)");
  }
}

std::string NetControl::mqtt_key_now_() const {
  return cfg_.get("mqtt.uri") + "\n" + cfg_.get("mqtt.user") + "\n" + cfg_.get("mqtt.pass");
}

void NetControl::mqtt_sync_locked_() {
  if (!running_ || cfg_.get("mqtt.uri").empty()) {
    if (mqtt_running_) {
      ops_.mqtt_stop();
      mqtt_running_ = false;
    }
    mqtt_pending_ = false;
    return;
  }
  if (mqtt_running_ && mqtt_key_ != mqtt_key_now_()) {
    ESP_LOGI(TAG, "MQTT-Zugangsdaten geändert: MQTT wird neu gestartet");
    ops_.mqtt_stop();
    mqtt_running_ = false;
  }
  if (!mqtt_running_)
    mqtt_pending_ = true;
}

void NetControl::poll() {
  std::lock_guard<std::mutex> lock(mu_);
  if (!running_ || !mqtt_pending_ || !ops_.wifi_connected || !ops_.wifi_connected())
    return;
  mqtt_key_ = mqtt_key_now_();
  mqtt_pending_ = false;
  mqtt_running_ = true;
  ops_.mqtt_start();
}

std::string NetControl::apply_locked_() {
  const bool want = cfg_.wifi_enabled();
  if (want && !running_) {
    ESP_LOGI(TAG, "WLAN wird eingeschaltet");
    ops_.wifi_start();
    running_ = true;
    if (cfg_.get("mqtt.uri").empty())
      ESP_LOGI(TAG, "MQTT aus (mqtt.uri leer; cfg set mqtt.uri ...)");
    else
      ESP_LOGI(TAG, "MQTT startet, sobald das WLAN verbunden ist");
    mqtt_sync_locked_();
  } else if (!want && running_) {
    if (ops_.ota_busy && ops_.ota_busy()) {  // nicht abschalten; der Schalter springt zurück auf "an"
      std::string e;
      cfg_.set("wifi.enable", "on", &e);
      return "OTA läuft: WLAN bleibt an (erst abbrechen)";
    }
    ESP_LOGI(TAG, "WLAN wird ausgeschaltet");
    if (mqtt_running_) {
      ops_.mqtt_stop();
      mqtt_running_ = false;
    }
    mqtt_pending_ = false;
    ops_.wifi_stop();
    running_ = false;
  } else if (want && running_) {
    mqtt_sync_locked_();  // z. B. mqtt.uri/user/pass wurden im Betrieb geändert
  }
  return "";
}

std::string NetControl::apply() {
  std::lock_guard<std::mutex> lock(mu_);
  return apply_locked_();
}

NetControl::Result NetControl::set_wifi(bool on, bool persist) {
  std::lock_guard<std::mutex> lock(mu_);
  std::string err;
  // Die Regeln (Einschalten braucht SSID, Ausschalten nicht bei laufendem OTA) stehen nur im Wächter des Konstruktors.
  // "on"/"off" sind immer gültige Werte, eine Ablehnung kommt also nur vom Wächter.
  if (!cfg_.set("wifi.enable", on ? "on" : "off", &err))
    return on ? Result::NO_SSID : Result::OTA_BUSY;
  apply_locked_();
  if (persist && !cfg_.save_key("wifi.enable", &err)) {
    ESP_LOGW(TAG, "wifi.enable konnte nicht gespeichert werden: %s", err.c_str());
    return Result::SAVE_FAILED;
  }
  return Result::OK;
}

bool NetControl::running() const {
  std::lock_guard<std::mutex> lock(mu_);
  return running_;
}

uint8_t NetControl::wifi_state() const {
  std::lock_guard<std::mutex> lock(mu_);
  if (!running_)
    return 0;
  return ops_.wifi_connected && ops_.wifi_connected() ? 2 : 1;
}

}  // namespace lin_bus_adapter
