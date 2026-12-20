// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "wifi.h"

#include "wifi_reason.h"

#include <atomic>
#include <cstring>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "heap_mark.h"
#include "sdkconfig.h"
#include "lba_text.h"

namespace lin_bus_adapter {

static const char *const TAG = "lba_wifi";

static std::atomic<bool> s_connected{false};
static esp_netif_t *s_netif = nullptr;
static esp_timer_handle_t s_reconnect_timer = nullptr;
static int s_fail_count = 0;
static bool s_use_second = false;
static WifiCredentials s_cred;
static bool s_sntp_started = false;
static bool s_sntp_allowed = true;  // false: der CP Plus stellt die Uhr (clock.from_cp), SNTP wird nicht benutzt
static bool s_inited = false;               // esp_wifi_init & Co. nur einmal
static std::atomic<bool> s_running{false};  // zwischen wifi_start() und wifi_stop(); steuert, ob auf Verbindungsabbrüche reagiert wird
static char s_ip[16] = "";

static bool second_configured() { return !s_cred.ssid2.empty(); }

static void apply_credentials() {
  wifi_config_t cfg = {};
  const char *ssid = (s_use_second ? s_cred.ssid2 : s_cred.ssid).c_str();
  const char *pass = (s_use_second ? s_cred.pass2 : s_cred.pass).c_str();
  strncpy((char *) cfg.sta.ssid, ssid, sizeof(cfg.sta.ssid) - 1);
  strncpy((char *) cfg.sta.password, pass, sizeof(cfg.sta.password) - 1);
  cfg.sta.threshold.authmode = strlen(pass) > 0 ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
  cfg.sta.pmf_cfg.capable = true;
  cfg.sta.pmf_cfg.required = false;
  esp_wifi_set_config(WIFI_IF_STA, &cfg);
}

static void reconnect_cb(void *) {
  apply_credentials();
  esp_wifi_connect();
}

static void on_event(void *, esp_event_base_t base, int32_t id, void *data) {
  if (!s_running && base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    s_connected = false;  // durch wifi_stop() ausgelöst: kein erneuter Verbindungsversuch
    s_ip[0] = '\0';
    return;
  }
  if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
    apply_credentials();
    esp_wifi_connect();
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    s_connected = false;
    s_ip[0] = '\0';
    s_fail_count++;
    const int reason = data != nullptr ? (int) ((wifi_event_sta_disconnected_t *) data)->reason : -1;
    // Nach 5 erfolglosen Versuchen zum anderen Netz wechseln (falls konfiguriert).
    if (second_configured() && s_fail_count % 5 == 0)
      s_use_second = !s_use_second;
    ESP_LOGW(TAG, LBA_T_WIFI_DISCONNECTED, s_fail_count, reason,
             wifi_disconnect_reason_text(reason));
    esp_timer_start_once(s_reconnect_timer, 2 * 1000 * 1000);
  } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    auto *ev = (ip_event_got_ip_t *) data;
    snprintf(s_ip, sizeof(s_ip), IPSTR, IP2STR(&ev->ip_info.ip));
    ESP_LOGI(TAG, LBA_T_WIFI_CONNECTED, s_ip);
    LBA_HEAP_MARK(TAG, LBA_T_HEAP_WIFI_UP);
    s_fail_count = 0;
    s_connected = true;
    if (!s_sntp_started && s_sntp_allowed) {
      s_sntp_started = true;
      esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG(CONFIG_LBA_NTP_SERVER);
      esp_netif_sntp_init(&sntp);
    }
  }
}

void wifi_start(const WifiCredentials &creds) {
  if (s_running)
    return;  // läuft schon (Zugangsdaten gelten erst nach wifi_stop() + wifi_start())
  s_cred = creds;
  s_fail_count = 0;
  s_use_second = false;

  if (!s_inited) {  // einmalige Initialisierung; danach nur noch Start/Stopp
    s_netif = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(s_netif, creds.hostname.empty() ? CONFIG_LBA_HOSTNAME : creds.hostname.c_str());

    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));

    esp_timer_create_args_t targs = {};
    targs.callback = reconnect_cb;
    targs.name = "wifi_reconnect";
    ESP_ERROR_CHECK(esp_timer_create(&targs, &s_reconnect_timer));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &on_event, nullptr));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &on_event, nullptr));

    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    s_inited = true;
  }
  s_running = true;
  ESP_ERROR_CHECK(esp_wifi_start());
  // Wie im ESPHome-Beispiel: kein WLAN-Powersave (stabilere Latenzen), feste Sendeleistung.
  ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
  ESP_ERROR_CHECK(esp_wifi_set_max_tx_power(CONFIG_LBA_WIFI_TX_POWER_DBM * 4));  // Einheit: 0,25 dBm
}

void wifi_stop() {
  if (!s_running)
    return;
  s_running = false;  // zuerst: das folgende DISCONNECTED-Ereignis darf keinen Reconnect-Timer mehr starten
  esp_timer_stop(s_reconnect_timer);
  esp_wifi_disconnect();
  esp_wifi_stop();
  if (s_sntp_started) {
    esp_netif_sntp_deinit();
    s_sntp_started = false;
  }
  s_connected = false;
  s_ip[0] = '\0';
  ESP_LOGI(TAG, LBA_T_WIFI_STOPPED);
}

void wifi_sntp_enable(bool allowed) {
  s_sntp_allowed = allowed;
  if (!allowed && s_sntp_started) {
    esp_netif_sntp_deinit();
    s_sntp_started = false;
  } else if (allowed && !s_sntp_started && s_connected) {
    s_sntp_started = true;
    esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG(CONFIG_LBA_NTP_SERVER);
    esp_netif_sntp_init(&sntp);
  }
}

bool wifi_running() { return s_running; }

bool wifi_connected() { return s_connected; }
std::string wifi_ip() { return s_ip; }

std::string wifi_ssid() {
  if (!s_connected)
    return "";
  wifi_ap_record_t ap = {};
  if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
    const char *p = (const char *) ap.ssid;  // laut Treiber nullterminiert; die Länge trotzdem begrenzen
    const std::string s(p, strnlen(p, sizeof(ap.ssid)));
    if (!s.empty())
      return s;
  }
  return s_use_second ? s_cred.ssid2 : s_cred.ssid;  // AP-Daten nicht lesbar: das Netz, das der Verbindungsversuch benutzt hat
}

int wifi_rssi() {
  wifi_ap_record_t ap;
  if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK)
    return ap.rssi;
  return 0;
}

}  // namespace lin_bus_adapter
