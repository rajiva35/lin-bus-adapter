// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Gemeinsamer BT-Host für alle BT-Devices (bt_device.h): hält den Stack (BtLink) hinter einer Schnittstelle, damit Zustandsautomaten und Verwaltung auf dem Host
// gegen ein Fake getestet werden. Aufgaben:
//   * Passiver Dauerscan; Werbepakete von Geräten mit einer MAC eines aktiven BT-Devices gehen an dieses Gerät, alle anderen werden verworfen (außer beim Suchlauf).
//   * Verbindungen (Art CONNECT) nacheinander aufbauen, nie mehr gleichzeitig als Plätze da sind (max_conn), mit Backoff wiederholen. Verbunden wird nur, wenn das
//     Gerät kürzlich beworben hat (Scan sieht es): so blockiert ein fehlendes Gerät den Scan der anderen nicht, und ein Gerät, das gerade eine andere Verbindung
//     hält (z. B. die Truma-App am Cooler) und nicht wirbt, wird nicht bestürmt.
//   * Ereignisse aus dem Bluetooth-Task kommen über Warteschlangen in die Main-Loop (loop()); Geräte laufen nur dort.
//   * Suchlauf für die Konsole (bt scan): sammelt alle Geräte in der Umgebung, damit die MAC ohne Handy-App zu finden ist.
// Der Stack startet erst mit start() (wenn mindestens ein BT-Device aktiv ist oder ein Suchlauf verlangt wird) und läuft dann bis zum Neustart.
#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "bt_device.h"
#include "bt_registry.h"
#include "bt_types.h"

namespace lin_bus_adapter {

// Ereignisse des Stacks an den Host. Dürfen aus jedem Thread kommen (Warteschlangen, kurze Sperre).
class BtLinkEvents {
 public:
  virtual ~BtLinkEvents() = default;
  virtual void on_advert(const BtAdvert &a) = 0;
  virtual void on_connect_result(const BtAddr &peer, bool ok) = 0;  // Antwort auf BtLink::connect
  virtual void on_disconnected(const BtAddr &peer) = 0;             // eine stehende (oder gerade aufgebaute) Verbindung ist weg
  virtual void on_notify(const BtAddr &peer, uint16_t handle, const uint8_t *data, size_t len) = 0;
  virtual void on_gatt(const BtAddr &, bool, const uint8_t *, size_t) {}  // Antwort auf BtLink::read_uuid / write_uuid
  virtual void on_setup(const BtAddr &, bool, uint16_t, uint16_t) {}       // Antwort auf BtLink::setup_secure
};

// Der Bluetooth-Stack hinter dem Host (ESP: bt_nimble.cpp, Test: Fake). Aufrufe kommen nur aus der Main-Loop und kehren sofort zurück.
class BtLink {
 public:
  virtual ~BtLink() = default;
  virtual void set_events(BtLinkEvents *e) = 0;
  virtual void set_active_scan(bool) {}  // vor start(): Scan-Anfragen senden (Standard: nur zuhören)
  // Zeilen für "status" bei Log-Stufe debug (z. B. Auslastung der Stack-Puffer); leer = nichts anzuzeigen. Nur aufrufen, solange der Stack läuft.
  virtual std::string debug_info() { return std::string(); }
  virtual void stop() = 0;   // Stack beenden und seinen Heap freigeben (Verbindungen und Scan enden ohne weitere Ereignisse); nach stop() kein start() mehr
  virtual bool start() = 0;  // Stack starten und passiven Scan beginnen (Werbepakete über on_advert). false = nicht möglich.
  virtual bool connect(const BtAddr &peer) = 0;      // Aufbau beginnen, Ergebnis über on_connect_result; hält den Scan ggf. an und nimmt ihn danach wieder auf
  virtual void disconnect(const BtAddr &peer) = 0;   // Verbindung beenden oder einen laufenden Aufbau abbrechen
  virtual bool write(const BtAddr &peer, uint16_t handle, const uint8_t *data, size_t len, bool with_response) = 0;
  virtual bool subscribe(const BtAddr &peer, uint16_t cccd_handle) = 0;
  virtual bool read_uuid(const BtAddr &, const BtUuid &) { return false; }
  virtual bool write_uuid(const BtAddr &, const BtUuid &, const uint8_t *, size_t) { return false; }
  virtual bool setup_secure(const BtAddr &, const BtUuid &, const BtUuid &) { return false; }
  virtual void forget_bonds() {}  // alle gespeicherten Kopplungen löschen (RAM und NVS)
  virtual size_t max_connections() const = 0;        // wie viele Verbindungen der Stack hält (Obergrenze für max_conn)
};

class BtHost : public BtLinkEvents {
 public:
  static constexpr uint32_t kTickMs = 100;              // Geräte-tick höchstens so oft
  static constexpr uint32_t kInitialBackoffMs = 2000;   // Wiederholung nach einem Fehler oder Verbindungsverlust
  static constexpr uint32_t kMaxBackoffMs = 60000;
  static constexpr uint32_t kGoodConnectionMs = 10000;  // eine Verbindung, die so lange hielt, setzt den Backoff zurück
  static constexpr uint32_t kConnectTimeoutMs = 20000;  // der Stack meldet sich nicht: Aufbau abbrechen
  static constexpr uint32_t kSeenMaxAgeMs = 20000;      // nur verbinden, wenn das Gerät so kurz vorher beworben hat
  static constexpr size_t kMaxAdverts = 32;             // Warteschlange der Werbepakete (überzählige gehen verloren, zählt dropped())
  static constexpr size_t kMaxCtrl = 64;
  static constexpr uint32_t kPollMaxMs = 45000;         // Art POLL: eine Verbindung hält höchstens so lange
  static constexpr uint32_t kCloseTimeoutMs = 5000;     // Trennmeldung bleibt aus: als getrennt werten
  static constexpr size_t kMaxScan = 48;                // Geräte im Suchlauf

  enum class PeerState : uint8_t { LISTEN, IDLE, CONNECTING, CONNECTED, BACKOFF };  // LISTEN: Art ADVERTISE, keine Verbindung

  struct PeerInfo {
    std::string dev_id;
    BtAddr addr;
    PeerState state = PeerState::IDLE;
    bool seen = false;
    int8_t rssi = 0;
    uint32_t seen_ago_ms = 0;   // seit dem letzten Werbepaket
    uint32_t retry_in_ms = 0;   // bei BACKOFF: bis zum nächsten Versuch
    bool has_poll = false;      // Art POLL: poll gilt
    BtPollInfo poll;
  };
  struct ScanEntry {
    BtAddr addr;
    int8_t rssi = 0;  // zuletzt
    bool connectable = false;
    std::string name;
    std::string hint;  // bekanntes Format im Werbepaket (z. B. Victron-Gerätetyp)
    uint32_t count = 0;
  };

  BtHost(BtLink *link, std::function<uint32_t()> now_ms, size_t max_conn);

  // Sperre vor jedem Verbindungsaufbau (z. B. zu wenig Heap): false = jetzt nicht, später erneut. Vor start() setzen, Aufruf aus loop().
  void set_connect_gate(std::function<bool()> g) { gate_ = std::move(g); }
  // Mindest-Heap für einen Aufbau; darunter hält MQTT schon bald Nachrichten zurück (kMqttMinFreeHeapBytes = 10240).
  static constexpr uint32_t kConnectMinFreeHeap = 20480;
  static constexpr uint32_t kConnectMinBlock = 8192;
  // Erste Verbindung erst nach dieser Laufzeit: vorher haben WLAN und MQTT ihren Speicher noch nicht belegt. Stürzt der Adapter beim Verbinden ab,
  // bleibt so nach jedem Start Zeit, das Gerät an der Konsole auszuschalten.
  static constexpr uint32_t kConnectHoldoffMs = 30000;

  // Ein aktives BT-Device anmelden (vor start()). dev gehört dem Aufrufer. macs: die MACs aus der Konfiguration.
  void add(BtDevice *dev, const BtDeviceDesc *desc, const std::vector<BtAddr> &macs);
  const BtDevice *device(const std::string &id) const;  // eingebundenes Gerät oder nullptr
  // Stack starten (einmal; weitere Aufrufe tun nichts). Gibt zurück, ob der Stack läuft. Ein Fehler wird gemerkt (failed()), die Geräte bleiben angemeldet und
  // melden dann über ihre Frist einen BT-Busfehler.
  bool start();
  bool started() const { return started_.load(); }
  // Stack beenden (vor einem OTA-Abruf, damit dessen Heap frei wird). Danach ist Bluetooth bis zum Neustart aus: start() und scan_begin() liefern false,
  // alle Verbindungen gelten als getrennt, die Geräte bleiben angemeldet und melden über ihre Frist einen BT-Busfehler. Gibt zurück, ob ein laufender
  // Stack beendet wurde (false: lief gar nicht). Aufruf aus der Main-Loop oder einem Task; kehrt erst nach dem Beenden zurück.
  bool shutdown();
  // Aus jedem Task (z. B. dem OTA-Task): bittet die Main-Loop, shutdown() auszuführen (loop() tut es beim nächsten Durchlauf). Läuft der Stack nicht, ist nichts zu
  // beenden: false, aber stopped() ist dann gesetzt, damit ein späterer Start (bt scan) unterbleibt. Bei true mit stopped() auf das Ende warten.
  bool request_shutdown();
  bool stopped() const { return stopped_.load(); }
  // Debug-Zeilen des Stacks (siehe BtLink::debug_info); leer, wenn der Stack nicht läuft.
  std::string link_debug_info() const { return started_.load() && link_ != nullptr ? link_->debug_info() : std::string(); }
  bool failed() const { return failed_.load(); }
  // Main-Loop, so oft wie möglich (mindestens alle 10 ms).
  void loop();

  // Suchlauf (Konsole, kann aus einem anderen Task kommen): startet bei Bedarf den Stack und sammelt duration_ms lang alle Werbepakete.
  bool scan_begin(uint32_t duration_ms);
  bool scan_running() const;
  std::vector<ScanEntry> scan_results() const;  // nach Signalstärke (stärkster zuerst)
  std::vector<PeerInfo> peers() const;          // Schnappschuss vom letzten loop()
  size_t max_conn() const { return max_conn_; }
  uint32_t dropped_adverts() const;

  // BtLinkEvents (thread-sicher)
  void on_advert(const BtAdvert &a) override;
  void on_connect_result(const BtAddr &peer, bool ok) override;
  void on_disconnected(const BtAddr &peer) override;
  void on_notify(const BtAddr &peer, uint16_t handle, const uint8_t *data, size_t len) override;
  void on_gatt(const BtAddr &peer, bool ok, const uint8_t *data, size_t len) override;
  void on_setup(const BtAddr &peer, bool ok, uint16_t write_handle, uint16_t notify_handle) override;

 private:
  struct Entry {
    BtDevice *dev;
    const BtDeviceDesc *desc;
  };
  std::function<bool()> gate_;
  struct Peer;
  class Conn : public BtConn {
   public:
    Conn(BtHost *h, Peer *p) : h_(h), p_(p) {}
    BtAddr peer() const override;
    bool write(uint16_t handle, const uint8_t *data, size_t len, bool with_response) override;
    bool subscribe(uint16_t cccd_handle) override;
    bool read_uuid(const BtUuid &u) override;
    bool write_uuid(const BtUuid &u, const uint8_t *data, size_t len) override;
    void close() override;
    bool setup_secure(const BtUuid &write_chr, const BtUuid &notify_chr) override;

   private:
    BtHost *h_;
    Peer *p_;
  };
  struct Peer {
    size_t entry = 0;
    BtAddr addr;
    PeerState state = PeerState::IDLE;
    bool seen = false;
    int8_t rssi = 0;
    uint32_t seen_ms = 0;
    uint32_t next_try_ms = 0;
    uint32_t backoff_ms = kInitialBackoffMs;
    uint32_t since_ms = 0;  // CONNECTING: Beginn; CONNECTED: Beginn der Verbindung
    bool closing = false;   // Art POLL: Trennen verlangt
    uint32_t close_ms = 0;
    std::unique_ptr<Conn> conn;
  };
  struct Ctrl {
    enum Kind : uint8_t { CONNECT_OK, CONNECT_FAIL, DISCONNECTED, NOTIFY, GATT, SETUP } kind;
    BtAddr peer;
    uint16_t handle = 0;
    std::vector<uint8_t> data;
  };

  Peer *peer_of(const BtAddr &a);
  bool is_poll(const Peer &p) const { return entries_[p.entry].desc->kind == BtKind::POLL; }
  void poll_closed(Peer *p);
  void handle_ctrl(const Ctrl &c, uint32_t now);
  void handle_advert(const BtAdvert &a, uint32_t now);
  void fail_peer(Peer *p, uint32_t now);
  void schedule(uint32_t now);
  void snapshot(uint32_t now);
  bool watched_locked(const BtAddr &a) const;

  BtLink *link_;
  std::function<uint32_t()> now_;
  size_t max_conn_;
  std::vector<Entry> entries_;
  std::deque<Peer> peers_;  // deque: Zeiger auf Elemente (Conn) bleiben beim Anhängen gültig
  size_t rr_ = 0;           // Rundlauf beim Verbinden
  std::atomic<bool> started_{false}, failed_{false}, stopped_{false}, stop_req_{false};  // start() kann aus dem Konsolen-Task kommen (bt scan)
  uint32_t last_tick_ = 0;
  bool ticked_ = false;

  std::mutex start_mu_;
  mutable std::mutex mu_;  // schützt alles unterhalb (Bluetooth-Task schreibt Warteschlangen, Konsole liest Suchlauf und Schnappschuss)
  std::vector<BtAddr> watch_;  // alle MACs der aktiven Geräte (nur in add() verändert, vor start())
  std::deque<BtAdvert> adverts_;
  std::deque<Ctrl> ctrl_;
  // Arbeitspuffer der Main-Loop: loop() tauscht sie gegen adverts_/ctrl_ aus und legt so im Leerlauf nichts auf dem Heap an
  // (ein leeres std::deque reserviert schon Speicher; loop() läuft mehrere hundert Mal pro Sekunde).
  std::deque<BtAdvert> adverts_work_;
  std::deque<Ctrl> ctrl_work_;
  std::vector<PeerInfo> info_work_;
  uint32_t dropped_ = 0;
  bool collect_ = false;
  uint32_t scan_deadline_ = 0;
  std::vector<ScanEntry> scan_;
  std::vector<PeerInfo> info_;
};

}  // namespace lin_bus_adapter
