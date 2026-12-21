// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "bt_nimble.h"

#include "sdkconfig.h"

#if CONFIG_LBA_BT_ENABLE

#include <atomic>
#include <cstring>
#include <mutex>

#include "esp_err.h"
#include "esp_log.h"
#include "heap_mark.h"
#include "os/os_mempool.h"
#include "lba_text.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "os/os_mbuf.h"

#ifndef CONFIG_BT_NIMBLE_MAX_CONNECTIONS
#define CONFIG_BT_NIMBLE_MAX_CONNECTIONS 3
#endif

namespace lin_bus_adapter {

namespace {

const char *TAG = "bt";

// NimBLE speichert Adressen mit dem niedrigsten Byte zuerst (val[0]); BtAddr in der Reihenfolge der Textschreibweise.
BtAddr to_addr(const ble_addr_t &a) {
  BtAddr r;
  for (int i = 0; i < 6; i++)
    r.b[i] = a.val[5 - i];
  r.type = a.type;
  return r;
}
ble_addr_t to_ble(const BtAddr &a) {
  ble_addr_t r;
  r.type = a.type;
  for (int i = 0; i < 6; i++)
    r.val[5 - i] = a.b[i];
  return r;
}

class Nimble : public BtLink {
 public:
  void set_events(BtLinkEvents *e) override { events_ = e; }
  bool start() override;
  void stop() override;
  std::string debug_info() override;
  bool connect(const BtAddr &peer) override;
  void disconnect(const BtAddr &peer) override;
  bool write(const BtAddr &peer, uint16_t handle, const uint8_t *data, size_t len, bool with_response) override;
  bool subscribe(const BtAddr &peer, uint16_t cccd_handle) override;
  size_t max_connections() const override { return CONFIG_BT_NIMBLE_MAX_CONNECTIONS; }

  static Nimble &instance() {
    static Nimble n;
    return n;
  }

 private:
  static void on_sync_(void) { instance().on_sync(); }
  static void on_reset_(int reason) { ESP_LOGW(TAG, "NimBLE host reset, reason %d", reason); }
  static void host_task_(void *) {
    nimble_port_run();  // kehrt erst nach nimble_port_stop zurück
    nimble_port_freertos_deinit();
  }
  static int gap_event_(struct ble_gap_event *ev, void *arg) { return instance().on_gap(ev); }

  void on_sync();
  int on_gap(struct ble_gap_event *ev);
  void start_scan();
  bool conn_of(const BtAddr &peer, uint16_t *handle);

  BtLinkEvents *events_ = nullptr;
  uint8_t own_addr_type_ = BLE_OWN_ADDR_PUBLIC;
  std::atomic<bool> started_{false}, stopped_{false};  // start() lief / stop() lief; nach stop() startet der Stack nicht wieder
  std::atomic<bool> synced_{false};  // gesetzt im Host-Task (on_sync), gelesen in der Main-Loop

  std::mutex mu_;  // schützt die Verbindungsliste (Host-Task schreibt, Main-Loop liest)
  struct Conn {
    bool used = false;
    uint16_t handle = 0;
    BtAddr peer;
  };
  Conn conns_[CONFIG_BT_NIMBLE_MAX_CONNECTIONS];
  bool connecting_ = false;  // nur ein Aufbau gleichzeitig (der BT-Host sorgt dafür)
  BtAddr connecting_peer_;
};

bool Nimble::start() {
  if (stopped_)
    return false;
  if (started_ || synced_)
    return true;
  LBA_HEAP_MARK(TAG, LBA_T_HEAP_BT_BEFORE);
  if (nimble_port_init() != ESP_OK) {  // initialisiert auch den Controller (BLE-Modus)
    ESP_LOGE(TAG, "nimble_port_init failed");
    return false;
  }
  ble_hs_cfg.reset_cb = on_reset_;
  ble_hs_cfg.sync_cb = on_sync_;
  nimble_port_freertos_init(host_task_);
  started_ = true;
  return true;  // der Scan beginnt in on_sync, sobald der Host bereit ist
}

// Stack beenden (vor einem OTA-Abruf). Reihenfolge wie im NimBLE-Beispiel von ESP-IDF: Host anhalten, dann Port und Controller abbauen.
// Die Aufrufe sind aus der Erinnerung geschrieben und nie gebaut oder am Gerät ausgeführt (siehe HANDOVER): Rückgabewerte werden geloggt, bei einem
// Fehler bleibt der Zustand „aus“ trotzdem gemerkt, damit der Host nicht erneut in den Stack greift.
void Nimble::stop() {
  if (!started_)
    return;
  synced_ = false;  // ab jetzt weisen connect/write/subscribe ab
  (void) ble_gap_disc_cancel();  // Fehler (z. B. kein Scan aktiv) sind hier ohne Bedeutung
  const int rc = nimble_port_stop();
  if (rc != 0) {
    ESP_LOGW(TAG, "nimble_port_stop failed: %d", rc);
  } else {
    const esp_err_t e = nimble_port_deinit();
    if (e != ESP_OK)
      ESP_LOGW(TAG, "nimble_port_deinit failed: %d", (int) e);
  }
  started_ = false;
  stopped_ = true;
  for (Conn &c : conns_)
    c.used = false;
  connecting_ = false;
  ESP_LOGI(TAG, "Bluetooth stopped");
}

// Auslastung der NimBLE-Puffer (Mempools von Host und Transport): je Pool die kleinste Zahl freier Blöcke seit dem Start. Daran sieht man, wie viel Reserve die
// Puffergrößen in sdkconfig.defaults haben (wie die Stack-Spitzen in "status"). Die Liste der Pools ändert sich nach dem Start nicht.
std::string Nimble::debug_info() {
  std::string out;
  struct os_mempool *mp = nullptr;
  struct os_mempool_info omi;
  char b[160];
  while ((mp = os_mempool_info_get_next(mp, &omi)) != nullptr) {
    snprintf(b, sizeof(b), LBA_T_ST_BT_POOL, omi.omi_name, (unsigned) omi.omi_min_free, (unsigned) omi.omi_num_blocks, (unsigned) omi.omi_block_size);
    out += (out.empty() ? "" : "\n") + std::string(b);
  }
  return out;
}

void Nimble::on_sync() {
  int rc = ble_hs_util_ensure_addr(0);
  if (rc == 0)
    rc = ble_hs_id_infer_auto(0, &own_addr_type_);
  if (rc != 0) {
    ESP_LOGE(TAG, "no BLE address: %d", rc);
    return;
  }
  synced_ = true;
  LBA_HEAP_MARK(TAG, LBA_T_HEAP_BT_AFTER);
  start_scan();
  ESP_LOGI(TAG, "Bluetooth ready, passive scan");
}

void Nimble::start_scan() {
  struct ble_gap_disc_params dp;
  memset(&dp, 0, sizeof(dp));
  dp.passive = 1;            // keine Scan-Anfragen senden: nur zuhören
  dp.filter_duplicates = 0;  // jedes Werbepaket zählt (Messwerte ändern sich)
  dp.itvl = 160;             // 100 ms
  dp.window = 96;            // 60 ms (Rest bleibt WLAN)
  const int rc = ble_gap_disc(own_addr_type_, BLE_HS_FOREVER, &dp, gap_event_, nullptr);
  if (rc != 0 && rc != BLE_HS_EALREADY)
    ESP_LOGW(TAG, "scan start failed: %d", rc);
}

bool Nimble::connect(const BtAddr &peer) {
  if (!synced_)
    return false;
  {
    std::lock_guard<std::mutex> l(mu_);
    if (connecting_)
      return false;
    connecting_ = true;
    connecting_peer_ = peer;
  }
  ble_gap_disc_cancel();  // Aufbau und Scan gleichzeitig geht auf dem Controller nicht; der Scan läuft nach dem Ergebnis weiter
  const ble_addr_t a = to_ble(peer);
  const int rc = ble_gap_connect(own_addr_type_, &a, 10000, nullptr, gap_event_, nullptr);
  if (rc != 0) {
    ESP_LOGW(TAG, "connect %d", rc);
    std::lock_guard<std::mutex> l(mu_);
    connecting_ = false;
    start_scan();
    return false;
  }
  return true;
}

bool Nimble::conn_of(const BtAddr &peer, uint16_t *handle) {
  std::lock_guard<std::mutex> l(mu_);
  for (const Conn &c : conns_) {
    if (c.used && c.peer == peer) {
      *handle = c.handle;
      return true;
    }
  }
  return false;
}

void Nimble::disconnect(const BtAddr &peer) {
  uint16_t h;
  if (conn_of(peer, &h)) {
    ble_gap_terminate(h, BLE_ERR_REM_USER_CONN_TERM);
    return;
  }
  bool was_connecting = false;
  {
    std::lock_guard<std::mutex> l(mu_);
    was_connecting = connecting_ && connecting_peer_ == peer;
  }
  if (was_connecting)
    ble_gap_conn_cancel();  // das Ergebnis kommt als Verbindungsereignis mit Fehler
}

bool Nimble::write(const BtAddr &peer, uint16_t handle, const uint8_t *data, size_t len, bool with_response) {
  uint16_t h;
  if (!conn_of(peer, &h))
    return false;
  const int rc = with_response ? ble_gattc_write_flat(h, handle, data, (uint16_t) len, nullptr, nullptr) : ble_gattc_write_no_rsp_flat(h, handle, data, (uint16_t) len);
  return rc == 0;
}

bool Nimble::subscribe(const BtAddr &peer, uint16_t cccd_handle) {
  uint16_t h;
  if (!conn_of(peer, &h))
    return false;
  const uint8_t on[2] = {0x01, 0x00};  // Meldungen (Notifications) einschalten
  return ble_gattc_write_flat(h, cccd_handle, on, sizeof(on), nullptr, nullptr) == 0;
}

int Nimble::on_gap(struct ble_gap_event *ev) {
  if (events_ == nullptr)
    return 0;
  switch (ev->type) {
    case BLE_GAP_EVENT_DISC: {
      BtAdvert a;
      a.addr = to_addr(ev->disc.addr);
      a.rssi = ev->disc.rssi;
      a.connectable = ev->disc.event_type == BLE_HCI_ADV_RPT_EVTYPE_ADV_IND || ev->disc.event_type == BLE_HCI_ADV_RPT_EVTYPE_DIR_IND;
      a.data.assign(ev->disc.data, ev->disc.data + ev->disc.length_data);
      events_->on_advert(a);
      return 0;
    }
    case BLE_GAP_EVENT_DISC_COMPLETE:
      start_scan();
      return 0;
    case BLE_GAP_EVENT_CONNECT: {
      BtAddr peer;
      bool known = false;
      {
        std::lock_guard<std::mutex> l(mu_);
        peer = connecting_peer_;
        known = connecting_;
        connecting_ = false;
        if (known && ev->connect.status == 0) {
          for (Conn &c : conns_) {
            if (!c.used) {
              c.used = true;
              c.handle = ev->connect.conn_handle;
              c.peer = peer;
              break;
            }
          }
        }
      }
      start_scan();
      if (known)
        events_->on_connect_result(peer, ev->connect.status == 0);
      return 0;
    }
    case BLE_GAP_EVENT_DISCONNECT: {
      BtAddr peer;
      bool found = false;
      {
        std::lock_guard<std::mutex> l(mu_);
        for (Conn &c : conns_) {
          if (c.used && c.handle == ev->disconnect.conn.conn_handle) {
            peer = c.peer;
            c.used = false;
            found = true;
            break;
          }
        }
      }
      start_scan();
      if (found)
        events_->on_disconnected(peer);
      return 0;
    }
    case BLE_GAP_EVENT_NOTIFY_RX: {
      BtAddr peer;
      bool found = false;
      {
        std::lock_guard<std::mutex> l(mu_);
        for (const Conn &c : conns_) {
          if (c.used && c.handle == ev->notify_rx.conn_handle) {
            peer = c.peer;
            found = true;
            break;
          }
        }
      }
      if (!found || ev->notify_rx.om == nullptr)
        return 0;
      const uint16_t len = OS_MBUF_PKTLEN(ev->notify_rx.om);
      uint8_t buf[64];
      if (len > sizeof(buf))
        return 0;  // längere Meldungen kennt kein BT-Device
      if (os_mbuf_copydata(ev->notify_rx.om, 0, len, buf) == 0)
        events_->on_notify(peer, ev->notify_rx.attr_handle, buf, len);
      return 0;
    }
    default: return 0;
  }
}

}  // namespace

BtLink *bt_nimble_link() { return &Nimble::instance(); }

}  // namespace lin_bus_adapter

#else  // Bluetooth gehört nicht zum Build

namespace lin_bus_adapter {
BtLink *bt_nimble_link() { return nullptr; }
}  // namespace lin_bus_adapter

#endif
