// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "mqtt_esp.h"

#include <cstring>

#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_system.h"
#include "heap_mark.h"
#include "mqtt_backoff.h"
#include "sdkconfig.h"
#include "lba_text.h"

namespace lin_bus_adapter {

static const char *const TAG = "lba_mqtt_esp";

void EspMqttTransport::start(MqttListener *listener, const std::string &base_topic, const MqttCredentials &creds) {
  std::lock_guard<std::mutex> lock(this->mu_);
  if (this->want_)
    return;  // läuft schon
  this->want_ = true;
  this->creds_ = creds;
  this->listener_ = listener;
  this->status_topic_ = base_topic + "/status";
  this->client_id_ = creds.client_id.empty() ? std::string(CONFIG_LBA_MQTT_CLIENT_ID) : creds.client_id;
  this->refused_count_ = 0;
  this->retry_phase_ = RETRY_NONE;
  if (this->retry_timer_ == nullptr) {
    esp_timer_create_args_t targs = {};
    targs.callback = &EspMqttTransport::retry_cb_;
    targs.arg = this;
    targs.name = "mqtt_retry";
    esp_timer_create(&targs, &this->retry_timer_);
  }
  this->open_locked_();
}

void EspMqttTransport::open_locked_() {
  esp_mqtt_client_config_t cfg = {};
  cfg.broker.address.uri = this->creds_.uri.c_str();
#ifdef CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
  cfg.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
#endif
  cfg.credentials.client_id = this->client_id_.c_str();
  if (!this->creds_.user.empty()) {
    cfg.credentials.username = this->creds_.user.c_str();
    cfg.credentials.authentication.password = this->creds_.pass.c_str();
  }
  cfg.session.keepalive = 30;
  cfg.session.last_will.topic = this->status_topic_.c_str();
  cfg.session.last_will.msg = "offline";
  cfg.session.last_will.msg_len = 7;
  cfg.session.last_will.qos = 1;
  cfg.session.last_will.retain = 1;
  cfg.network.reconnect_timeout_ms = 5000;
  // Puffergrößen und Begründung: mqtt_transport.h (kMqttInBufferBytes, kMqttOutBufferBytes)
  cfg.buffer.size = (int) kMqttInBufferBytes;
  cfg.buffer.out_size = (int) kMqttOutBufferBytes;

  this->client_ = esp_mqtt_client_init(&cfg);
  if (this->client_ == nullptr) {
    ESP_LOGE(TAG, LBA_T_MQTT_INIT_FAILED);
    return;
  }
  esp_mqtt_client_register_event(this->client_, MQTT_EVENT_ANY, &EspMqttTransport::event_handler_, this);
  esp_mqtt_client_start(this->client_);
}

void EspMqttTransport::close_locked_() {
  if (this->client_ == nullptr)
    return;
  if (this->connected_)  // Verfügbarkeit selbst auf offline setzen (Last-Will greift nur bei unsauberem Abbruch)
    esp_mqtt_client_publish(this->client_, this->status_topic_.c_str(), "offline", 7, 1, 1);
  esp_mqtt_client_stop(this->client_);
  esp_mqtt_client_destroy(this->client_);
  this->client_ = nullptr;
  const bool was_connected = this->connected_.exchange(false);
  if (was_connected && this->listener_ != nullptr)
    this->listener_->on_mqtt_disconnected();
}

void EspMqttTransport::stop() {
  std::lock_guard<std::mutex> lock(this->mu_);
  this->want_ = false;
  this->retry_phase_ = RETRY_NONE;
  if (this->retry_timer_ != nullptr)
    esp_timer_stop(this->retry_timer_);
  if (this->client_ == nullptr)
    return;
  this->close_locked_();
  ESP_LOGI(TAG, LBA_T_MQTT_STOPPED);
}

// esp_timer-Task. Phase 1 (kurz nach der Ablehnung): Client beenden, damit esp-mqtt nicht im 5-s-Takt weiter versucht.
// Phase 2 (nach der Wartezeit): Client neu anlegen und starten.
void EspMqttTransport::retry_cb_(void *arg) {
  auto *self = static_cast<EspMqttTransport *>(arg);
  std::lock_guard<std::mutex> lock(self->mu_);
  if (!self->want_)
    return;  // stop() war schneller
  const int phase = self->retry_phase_.load();
  if (phase == RETRY_STOP) {
    self->close_locked_();
    self->retry_phase_ = RETRY_START;
    esp_timer_start_once(self->retry_timer_, self->retry_delay_us_.load());
  } else if (phase == RETRY_START) {
    self->retry_phase_ = RETRY_NONE;
    ESP_LOGI(TAG, LBA_T_MQTT_NEW_ATTEMPT);
    self->open_locked_();
  }
}

bool EspMqttTransport::publish(const std::string &topic, const std::string &payload, int qos, bool retain) {
  std::unique_lock<std::mutex> lock(this->mu_, std::try_to_lock);  // stop() läuft gerade: später erneut versuchen
  if (!lock.owns_lock() || !this->connected_ || this->client_ == nullptr)
    return false;
  // Heap-Wächter: bei knappem Speicher nichts mehr in die Outbox stellen (Meldung nur beim Wechsel, nicht bei jedem Aufruf).
  const uint32_t free_heap = esp_get_free_heap_size();
  if (free_heap < kMqttMinFreeHeapBytes) {
    this->heap_deferred_++;
    if (!this->heap_low_.exchange(true))
      ESP_LOGW(TAG, LBA_T_MQTT_HEAP_LOW, (unsigned) free_heap, (unsigned) kMqttMinFreeHeapBytes);
    return false;
  }
  if (this->heap_low_.exchange(false))
    ESP_LOGI(TAG, LBA_T_MQTT_HEAP_OK, (unsigned) free_heap);
  // Begrenzung der noch nicht bestätigten Nachrichten (Outbox, liegt im Heap): erst wieder annehmen, wenn die Gegenstelle bestätigt hat.
  const int outbox = esp_mqtt_client_get_outbox_size(this->client_);
  if (outbox > this->outbox_peak_)
    this->outbox_peak_ = outbox;
  if (outbox >= kMqttOutboxLimitBytes) {
    this->outbox_deferred_++;
    return false;
  }
  // enqueue: blockiert nicht (Versand im MQTT-Task). QoS 0 wird zu QoS 1 (mqtt_effective_qos in mqtt_transport.h): esp-mqtt sendet wartende QoS-0-Nachrichten nur
  // eine je Sekunde, bei 13 Werten alle 10 s entstand eine Warteschlange von rund 20 s und Einträge verfielen nach 30 s.
  int id = esp_mqtt_client_enqueue(this->client_, topic.c_str(), payload.data(), (int) payload.size(), mqtt_effective_qos(qos),
                                   retain ? 1 : 0, true);
  return id >= 0;
}

int EspMqttTransport::pending_bytes() const {
  std::unique_lock<std::mutex> lock(this->mu_, std::try_to_lock);
  if (!lock.owns_lock() || !this->connected_ || this->client_ == nullptr)
    return 1;  // unbekannt: nicht als „alles bestätigt“ werten
  return esp_mqtt_client_get_outbox_size(this->client_);
}

bool EspMqttTransport::subscribe(const std::string &topic, int qos) {
  std::unique_lock<std::mutex> lock(this->mu_, std::try_to_lock);
  if (!lock.owns_lock() || !this->connected_ || this->client_ == nullptr)
    return false;
  return esp_mqtt_client_subscribe_single(this->client_, topic.c_str(), qos) >= 0;
}

void EspMqttTransport::event_handler_(void *arg, esp_event_base_t, int32_t id, void *data) {
  auto *self = static_cast<EspMqttTransport *>(arg);
  auto *ev = static_cast<esp_mqtt_event_handle_t>(data);
  switch ((esp_mqtt_event_id_t) id) {
    case MQTT_EVENT_CONNECTED:
      ESP_LOGI(TAG, LBA_T_MQTT_CONNECTED);
      LBA_HEAP_MARK(TAG, LBA_T_HEAP_MQTT_UP);
      self->refused_count_ = 0;
      self->connected_ = true;
      self->listener_->on_mqtt_connected();
      break;
    case MQTT_EVENT_DISCONNECTED:
      ESP_LOGW(TAG, LBA_T_MQTT_DISCONNECTED);
      self->connected_ = false;
      self->listener_->on_mqtt_disconnected();
      break;
    case MQTT_EVENT_DATA:
      // Nur vollständige, nicht fragmentierte Nachrichten (alle Befehle sind winzig).
      if (ev->current_data_offset == 0 && ev->data_len == ev->total_data_len && ev->topic != nullptr) {
        self->listener_->on_mqtt_message(std::string(ev->topic, ev->topic_len), std::string(ev->data, ev->data_len),
                                       ev->retain != 0);
      }
      break;
    case MQTT_EVENT_ERROR:
      if (ev->error_handle != nullptr && ev->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
        const int code = (int) ev->error_handle->connect_return_code;
        if (mqtt_refusal_needs_backoff(code) && self->retry_phase_.load() == RETRY_NONE && self->retry_timer_ != nullptr) {
          const uint32_t wait_s = mqtt_refused_backoff_s(++self->refused_count_);
          ESP_LOGE(TAG, LBA_T_MQTT_LOGIN_REFUSED,
                   code, mqtt_refused_text(code), (unsigned) wait_s);
          self->retry_delay_us_ = (uint64_t) wait_s * 1000000ULL;
          self->retry_phase_ = RETRY_STOP;
          esp_timer_start_once(self->retry_timer_, 100 * 1000);  // der Client darf nicht aus seinem eigenen Task beendet werden
          break;
        }
      }
      ESP_LOGW(TAG, LBA_T_MQTT_ERROR, ev->error_handle ? (int) ev->error_handle->error_type : -1);
      break;
    default:
      break;
  }
}

}  // namespace lin_bus_adapter
