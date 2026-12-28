// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "ota_update.h"

#include <atomic>
#include <cstring>
#include <mutex>

#include "esp_app_format.h"
#include "esp_crt_bundle.h"
#include "esp_err.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "status_info.h"
#include "lba_text.h"

namespace lin_bus_adapter {

static const char *const TAG = "lba_ota";

// ------------------------------------------------------------------ Zustand
static std::atomic<bool> s_active{false};  // ein Update läuft (Pull-Task aktiv)
static std::atomic<bool> s_pending{false};  // angenommen, Download noch nicht gestartet
static std::function<bool()> s_pending_cancel;
static std::atomic<OtaState> s_state{OtaState::IDLE};
static std::atomic<size_t> s_done{0};
static std::atomic<size_t> s_total{0};
static std::mutex s_mutex;
static std::string s_message;
static OtaStatusCallback s_callback;
static OtaHealthCheck s_health;
// Abbruch: 0 = nein, 1 = angefordert, 2 = gesperrt (Punkt ohne Rückkehr erreicht: Image prüfen/Boot-Slot umschalten)
static std::atomic<int> s_cancel{0};
// Kleinster freier Stack des Pull-Tasks (Byte) im letzten Lauf, -1 = noch nie gelaufen. Wird bei jedem publish() (läuft immer im Pull-Task)
// nachgeführt, weil der Task sich selbst beendet; "status" zeigt den Wert auch nach dem Ende (ota_stack_free_min()).
static std::atomic<int32_t> s_stack_free_min{-1};

static bool claim() {
  bool expected = false;
  return s_active.compare_exchange_strong(expected, true);
}

static void publish(OtaState st, const std::string &msg) {
  if (s_active)  // nur aus dem Pull-Task heraus (alle Aufrufer von publish() laufen dort)
    s_stack_free_min = (int32_t) uxTaskGetStackHighWaterMark(nullptr);
  OtaStatus s;
  OtaStatusCallback cb;
  {
    std::lock_guard<std::mutex> lock(s_mutex);
    s_state = st;
    s_message = msg;
    cb = s_callback;
    s.state = st;
    s.bytes_done = s_done;
    s.bytes_total = s_total;
    s.message = msg;
  }
  if (cb)
    cb(s);
}

static void fail(const std::string &msg) {
  ESP_LOGE(TAG, LBA_T_OTA_FAILED, msg.c_str());
  publish(OtaState::FAILED, msg);
  s_active = false;
}

static bool cancel_requested() { return s_cancel.load() == 1; }

// Benutzerabbruch: Download verwerfen (Handle, falls schon vorhanden), Updater wieder freigeben.
static void finish_cancelled(esp_https_ota_handle_t handle) {
  if (handle != nullptr)
    esp_https_ota_abort(handle);
  ESP_LOGW(TAG, LBA_T_OTA_CANCELLED);
  publish(OtaState::IDLE, "abgebrochen");
  s_active = false;
}

static void reboot_soon() {
  publish(OtaState::REBOOTING, LBA_T_OTA_OK_RESTART);
  vTaskDelay(pdMS_TO_TICKS(3000));  // Zeit, den Status noch zu melden (MQTT-Anzeige "rebooting", RS485-Abfrage)
  esp_restart();                    // kehrt auf dem Gerät nicht zurück
  s_active = false;                 // nur falls der Neustart ausbleibt: Updater nicht dauerhaft blockieren
}

// Passt das neue Image zur laufenden Firmware? Rückgabe "" = ok, sonst Fehlertext.
static std::string check_image_desc(const esp_app_desc_t *nd) {
  const esp_partition_t *running = esp_ota_get_running_partition();
  esp_app_desc_t rd;
  if (running != nullptr && esp_ota_get_partition_description(running, &rd) == ESP_OK) {
    ESP_LOGI(TAG, LBA_T_OTA_RUNNING_NEW, rd.project_name, rd.version, nd->project_name, nd->version);
#ifdef CONFIG_LBA_OTA_REQUIRE_PROJECT_NAME
    if (strncmp(rd.project_name, nd->project_name, sizeof(rd.project_name)) != 0)
      return std::string(LBA_T_OTA_WRONG_PROJECT) + nd->project_name + "'";
#endif
  }
  return "";
}

// Fortschritt melden, aber nicht bei jedem Chunk (Callback soll selten laufen).
static void progress(size_t done, size_t total, size_t *last_reported) {
  s_done = done;
  s_total = total;
  const size_t step = total > 0 ? total / 20 : 65536;  // 5 % bzw. 64 KB
  if (done - *last_reported >= (step ? step : 1)) {
    *last_reported = done;
    publish(OtaState::RECEIVING, "");
  }
}

// ------------------------------------------------------------------ Rollback-Bestätigung
static void validate_cb(void *) {
  const bool healthy = s_health ? s_health() : true;
  if (healthy) {
    esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    ESP_LOGI(TAG, LBA_T_OTA_IMAGE_CONFIRMED, err == ESP_OK ? "ok" : LBA_T_OTA_ERROR_WORD);
  } else {
    ESP_LOGE(TAG, LBA_T_OTA_HEALTH_FAILED);
    esp_ota_mark_app_invalid_rollback_and_reboot();
  }
}

void ota_init(OtaHealthCheck health) {
  s_health = std::move(health);
  const esp_partition_t *running = esp_ota_get_running_partition();
  if (running == nullptr)
    return;
  esp_app_desc_t desc;
  if (esp_ota_get_partition_description(running, &desc) == ESP_OK)
    ESP_LOGI(TAG, "Firmware %s v%s, Slot '%s'", desc.project_name, desc.version, running->label);

  esp_ota_img_states_t state;
  if (esp_ota_get_state_partition(running, &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY) {
    ESP_LOGW(TAG, LBA_T_OTA_UNCONFIRMED, CONFIG_LBA_OTA_VALIDATE_AFTER_S);
    static esp_timer_handle_t timer = nullptr;
    esp_timer_create_args_t args = {};
    args.callback = validate_cb;
    args.name = "ota_validate";
    if (esp_timer_create(&args, &timer) == ESP_OK)
      esp_timer_start_once(timer, (uint64_t) CONFIG_LBA_OTA_VALIDATE_AFTER_S * 1000000ULL);
  }
}

void ota_rollback_and_reboot() {
  ESP_LOGW(TAG, LBA_T_OTA_ROLLBACK_REQ);
  esp_ota_mark_app_invalid_rollback_and_reboot();  // kehrt nur zurück, wenn es keinen gültigen Vorgänger gibt
  ESP_LOGE(TAG, LBA_T_OTA_ROLLBACK_IMPOSSIBLE);
}

// ------------------------------------------------------------------ Status
void ota_set_status_callback(OtaStatusCallback cb) {
  std::lock_guard<std::mutex> lock(s_mutex);
  s_callback = std::move(cb);
}

OtaStatus ota_status() {
  std::lock_guard<std::mutex> lock(s_mutex);
  OtaStatus s;
  s.state = s_state;
  s.bytes_done = s_done;
  s.bytes_total = s_total;
  s.message = s_message;
  return s;
}

bool ota_busy() { return s_active || s_pending; }

static void set_state(OtaState st, const std::string &msg) {
  std::lock_guard<std::mutex> lock(s_mutex);
  s_state = st;
  s_message = msg;
}

void ota_set_pending(std::function<bool()> cancel) {
  s_pending_cancel = std::move(cancel);
  s_done = 0;
  s_total = 0;
  set_state(OtaState::RECEIVING, "");
  s_pending = true;
}

void ota_clear_pending() { s_pending = false; }

void ota_set_last_failure(const std::string &message) { set_state(OtaState::FAILED, message); }

// ------------------------------------------------------------------ Pull (HTTPS)
namespace {
struct PullArg {
  std::string url;           // feste URL (ota_start_url) ...
  OtaUrlResolver resolver;   // ... oder Resolver, der sie im Task bestimmt (ota_start_resolver)
};
}  // namespace

static void pull_task(void *arg) {
  PullArg *pa = static_cast<PullArg *>(arg);
  std::string url = pa->url;
  OtaUrlResolver resolver = pa->resolver;
  delete pa;

  s_done = 0;
  s_total = 0;
  publish(OtaState::RECEIVING, resolver ? LBA_T_OTA_FETCH_RELEASE : LBA_T_OTA_CONNECTING);
  if (cancel_requested()) {  // Abbruch kam schon vor dem Start des Tasks
    finish_cancelled(nullptr);
    vTaskDelete(nullptr);
    return;
  }

  if (resolver) {  // URL erst jetzt bestimmen (z. B. GitHub-API); blockiert, aber nur dieser Task
    std::string why;
    if (!resolver(&url, &why) || url.empty()) {
      fail(why.empty() ? std::string(LBA_T_OTA_URL_UNDETERMINED) : why);
      vTaskDelete(nullptr);
      return;
    }
    if (cancel_requested()) {
      finish_cancelled(nullptr);
      vTaskDelete(nullptr);
      return;
    }
    publish(OtaState::RECEIVING, LBA_T_OTA_CONNECTING);
  }

  esp_http_client_config_t http = {};
  http.url = url.c_str();
  http.timeout_ms = CONFIG_LBA_OTA_HTTP_TIMEOUT_MS;
  http.keep_alive_enable = true;
  http.crt_bundle_attach = esp_crt_bundle_attach;
  http.buffer_size = 2048;     // vorsignierte Download-URLs (GitHub) sind lang: Antwort-Header ...
  http.buffer_size_tx = 2048;  // ... und Anfragezeile passen sonst nicht in den Standardpuffer (512 Byte)
  esp_https_ota_config_t cfg = {};
  cfg.http_config = &http;

  esp_https_ota_handle_t handle = nullptr;
  esp_err_t err = esp_https_ota_begin(&cfg, &handle);
  if (err != ESP_OK) {
    fail(std::string(LBA_T_OTA_DL_NOT_STARTED) + esp_err_to_name(err));
    vTaskDelete(nullptr);
    return;
  }

  if (cancel_requested()) {  // während des Verbindungsaufbaus angefordert
    finish_cancelled(handle);
    vTaskDelete(nullptr);
    return;
  }

  esp_app_desc_t new_desc;
  err = esp_https_ota_get_img_desc(handle, &new_desc);
  std::string why = err == ESP_OK ? check_image_desc(&new_desc) : std::string(LBA_T_OTA_HEADER_UNREADABLE);
  if (!why.empty()) {
    esp_https_ota_abort(handle);
    fail(why);
    vTaskDelete(nullptr);
    return;
  }

  const int size = esp_https_ota_get_image_size(handle);
  s_total = size > 0 ? (size_t) size : 0;
  size_t last = 0;
  bool cancelled = false;
  while ((err = esp_https_ota_perform(handle)) == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
    const int read = esp_https_ota_get_image_len_read(handle);
    progress(read > 0 ? (size_t) read : 0, s_total, &last);
    if (cancel_requested()) {
      cancelled = true;
      break;
    }
  }
  if (cancelled) {
    finish_cancelled(handle);
    vTaskDelete(nullptr);
    return;
  }

  if (err != ESP_OK || !esp_https_ota_is_complete_data_received(handle)) {
    esp_https_ota_abort(handle);
    fail(err != ESP_OK ? std::string(LBA_T_OTA_TRANSFER_FAILED) + esp_err_to_name(err)
                       : std::string(LBA_T_OTA_TRANSFER_INCOMPLETE));
    vTaskDelete(nullptr);
    return;
  }

  if (s_total.load() > 0)
    s_done = s_total.load();  // Download vollständig: ab hier melden FINISHING/REBOOTING 100 % (die Schleife oben hat den letzten Chunk nicht mehr gezählt)
  // Punkt ohne Rückkehr: Ab hier wird geprüft und der Boot-Slot umgeschaltet. Das Flag wird atomar gesperrt;
  // ota_cancel() kann danach nichts mehr bewirken. War der Abbruch schon angefordert, gilt er noch.
  int expected = 0;
  if (!s_cancel.compare_exchange_strong(expected, 2)) {
    finish_cancelled(handle);
    vTaskDelete(nullptr);
    return;
  }
  publish(OtaState::FINISHING, LBA_T_OTA_VERIFYING);
  err = esp_https_ota_finish(handle);  // prüft das Image, schaltet den Boot-Slot um
  if (err != ESP_OK) {
    fail(err == ESP_ERR_OTA_VALIDATE_FAILED ? std::string(LBA_T_OTA_IMAGE_INVALID)
                                            : std::string(LBA_T_OTA_FINISH_FAILED) + esp_err_to_name(err));
    vTaskDelete(nullptr);
    return;
  }
  reboot_soon();
  vTaskDelete(nullptr);
}

static bool start_pull(PullArg *arg) {
  if (!claim()) {
    ESP_LOGW(TAG, LBA_T_OTA_ALREADY_RUNNING);
    delete arg;
    return false;
  }
  s_cancel = 0;  // Abbruch-Flag eines früheren Updates zurücksetzen
  s_stack_free_min = -1;  // neuer Task, neue Messung
  if (xTaskCreatePinnedToCore(pull_task, kTaskOta.name, kTaskOta.stack, arg, 3, nullptr, 1) != pdPASS) {
    delete arg;
    fail(LBA_T_OTA_TASK_NOT_STARTED);
    s_stack_free_min = -1;  // fail() lief im Aufrufer-Task, dessen Stackwert gehört nicht hierher
    return false;
  }
  return true;
}

bool ota_start_url(const std::string &url) {
  if (url.empty() || url.size() > 512) {
    ESP_LOGW(TAG, LBA_T_OTA_INVALID_URL);
    return false;
  }
  auto *arg = new PullArg();
  arg->url = url;
  return start_pull(arg);
}

bool ota_start_resolver(OtaUrlResolver resolver) {
  if (!resolver) {
    ESP_LOGW(TAG, LBA_T_OTA_NO_RESOLVER);
    return false;
  }
  auto *arg = new PullArg();
  arg->resolver = std::move(resolver);
  return start_pull(arg);
}

int32_t ota_stack_free_min() { return s_stack_free_min; }

bool ota_cancel() {
  if (s_pending) {
    if (s_pending_cancel && !s_pending_cancel())
      return false;
    s_pending = false;
    set_state(OtaState::IDLE, "abgebrochen");
    return true;
  }
  if (!s_active)
    return false;
  int expected = 0;
  if (s_cancel.compare_exchange_strong(expected, 1)) {
    ESP_LOGW(TAG, LBA_T_OTA_CANCEL_REQ);
    return true;
  }
  return expected == 1;  // schon angefordert: idempotent; 2 = Punkt ohne Rückkehr erreicht, zu spät
}

}  // namespace lin_bus_adapter
