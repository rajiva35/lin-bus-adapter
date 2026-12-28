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
  void set_active_scan(bool on) override { active_scan_ = on; }
  bool start() override;
  void stop() override;
  std::string debug_info() override;
  bool connect(const BtAddr &peer) override;
  void disconnect(const BtAddr &peer) override;
  bool write(const BtAddr &peer, uint16_t handle, const uint8_t *data, size_t len, bool with_response) override;
  bool subscribe(const BtAddr &peer, uint16_t cccd_handle) override;
  bool read_uuid(const BtAddr &peer, const BtUuid &uuid) override;
  bool write_uuid(const BtAddr &peer, const BtUuid &uuid, const uint8_t *data, size_t len) override;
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
  // Ein Auftrag über UUID zugleich (nur die eine POLL-Verbindung nutzt das).
  struct GattOp {
    BtAddr peer;
    ble_uuid128_t uuid{};
    uint8_t data[8] = {};
    uint16_t len = 0, val_handle = 0;
    bool got = false;
  };
  GattOp op_;
  void gatt_done(bool ok, const uint8_t *data, size_t len) {
    if (events_ != nullptr)
      events_->on_gatt(op_.peer, ok, data, len);
  }
  static int read_cb_(uint16_t, const struct ble_gatt_error *error, struct ble_gatt_attr *attr, void *) { return instance().on_read(error, attr); }
  static int chr_cb_(uint16_t conn, const struct ble_gatt_error *error, const struct ble_gatt_chr *chr, void *) { return instance().on_chr(conn, error, chr); }
  static int write_cb_(uint16_t, const struct ble_gatt_error *error, struct ble_gatt_attr *, void *) {
    instance().gatt_done(error->status == 0, nullptr, 0);
    return 0;
  }
  int on_read(const struct ble_gatt_error *error, struct ble_gatt_attr *attr);
  int on_chr(uint16_t conn, const struct ble_gatt_error *error, const struct ble_gatt_chr *chr);
  bool conn_of(const BtAddr &peer, uint16_t *handle);

  BtLinkEvents *events_ = nullptr;
  uint8_t own_addr_type_ = BLE_OWN_ADDR_PUBLIC;
  std::atomic<bool> started_{false}, stopped_{false};  // start() lief / stop() lief; nach stop() startet der Stack nicht wieder
  std::atomic<bool> active_scan_{false};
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
  ESP_LOGI(TAG, "Bluetooth ready, %s scan", active_scan_ ? "active" : "passive");
}

void Nimble::start_scan() {
  struct ble_gap_disc_params dp;
  memset(&dp, 0, sizeof(dp));
  dp.passive = active_scan_ ? 0 : 1;  // Scan-Anfragen nur, wenn ein laufendes Gerät Scan-Antworten braucht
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
  const ble_addr_t a = to_ble(peer);
  bool pending;
  {
    std::lock_guard<std::mutex> l(mu_);
    pending = connecting_;
  }
  if (pending) {
    // Der BT-Host baut nie zwei Verbindungen zugleich auf: ist der Merker noch gesetzt und läuft im Stack nichts mehr, kam das Ergebnis nie an.
    if (ble_gap_conn_active())
      return false;
    ESP_LOGD(TAG, LBA_T_BT_LOG_STALE);
  }
  struct ble_gap_conn_desc desc;
  if (ble_gap_conn_find_by_addr(&a, &desc) == 0) {  // der Stack hält noch eine Verbindung, von der der BT-Host nichts weiß
    ESP_LOGD(TAG, LBA_T_BT_LOG_ORPHAN, (unsigned) desc.conn_handle);
    ble_gap_terminate(desc.conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    std::lock_guard<std::mutex> l(mu_);
    connecting_ = false;
    return false;  // der nächste Versuch verbindet neu
  }
  {
    std::lock_guard<std::mutex> l(mu_);
    connecting_ = true;
    connecting_peer_ = peer;
  }
  ble_gap_disc_cancel();  // Aufbau und Scan gleichzeitig geht auf dem Controller nicht; der Scan läuft nach dem Ergebnis weiter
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
  if (!was_connecting)
    return;
  const int rc = ble_gap_conn_cancel();  // bei 0 kommt das Ergebnis als Verbindungsereignis mit Fehler
  if (rc != 0) {                         // nichts mehr abzubrechen: es kommt kein Ereignis, also selbst aufräumen
    ESP_LOGD(TAG, LBA_T_BT_LOG_CANCEL, rc);
    {
      std::lock_guard<std::mutex> l(mu_);
      connecting_ = false;
    }
    start_scan();
  }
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

// Lesen über UUID: je Treffer ein Aufruf mit Daten, danach einer mit BLE_HS_EDONE.
bool Nimble::read_uuid(const BtAddr &peer, const BtUuid &uuid) {
  uint16_t h;
  if (!conn_of(peer, &h))
    return false;
  op_ = GattOp();
  op_.peer = peer;
  op_.uuid.u.type = BLE_UUID_TYPE_128;
  memcpy(op_.uuid.value, uuid.data(), uuid.size());
  return ble_gattc_read_by_uuid(h, 1, 0xFFFF, &op_.uuid.u, read_cb_, nullptr) == 0;
}

int Nimble::on_read(const struct ble_gatt_error *error, struct ble_gatt_attr *attr) {
  if (error->status == 0 && attr != nullptr && attr->om != nullptr) {
    uint8_t buf[32];
    const uint16_t len = OS_MBUF_PKTLEN(attr->om);
    if (!op_.got && len <= sizeof(buf) && os_mbuf_copydata(attr->om, 0, len, buf) == 0) {
      op_.got = true;
      gatt_done(true, buf, len);
    }
  } else if (!op_.got) {
    op_.got = true;
    gatt_done(false, nullptr, 0);
  }
  return 0;
}

// Schreiben über UUID: erst das Merkmal suchen (BLE_HS_EDONE = Suche fertig), dann mit Antwort schreiben.
bool Nimble::write_uuid(const BtAddr &peer, const BtUuid &uuid, const uint8_t *data, size_t len) {
  uint16_t h;
  if (len > sizeof(op_.data) || !conn_of(peer, &h))
    return false;
  op_ = GattOp();
  op_.peer = peer;
  op_.uuid.u.type = BLE_UUID_TYPE_128;
  memcpy(op_.uuid.value, uuid.data(), uuid.size());
  memcpy(op_.data, data, len);
  op_.len = static_cast<uint16_t>(len);
  return ble_gattc_disc_chrs_by_uuid(h, 1, 0xFFFF, &op_.uuid.u, chr_cb_, nullptr) == 0;
}

int Nimble::on_chr(uint16_t conn, const struct ble_gatt_error *error, const struct ble_gatt_chr *chr) {
  if (error->status == 0 && chr != nullptr) {
    op_.val_handle = chr->val_handle;
  } else if (error->status != BLE_HS_EDONE || op_.val_handle == 0 ||
             ble_gattc_write_flat(conn, op_.val_handle, op_.data, op_.len, write_cb_, nullptr) != 0) {
    gatt_done(false, nullptr, 0);
  }
  return 0;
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
      ESP_LOGD(TAG, LBA_T_BT_LOG_CONNECT_EV, ev->connect.status, known ? 1 : 0, (unsigned) ev->connect.conn_handle);
      if (!known && ev->connect.status == 0)
        ble_gap_terminate(ev->connect.conn_handle, BLE_ERR_REM_USER_CONN_TERM);  // verspätet: niemand wartet darauf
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
      ESP_LOGD(TAG, LBA_T_BT_LOG_DISCONNECT_EV, ev->disconnect.reason, found ? 1 : 0, (unsigned) ev->disconnect.conn.conn_handle);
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
