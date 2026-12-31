// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "bt_host.h"
#include "gas_proto.h"
#include "govee.h"
#include "lc_proto.h"
#include "victron_proto.h"

#include <algorithm>

namespace lin_bus_adapter {

BtAddr BtHost::Conn::peer() const { return p_->addr; }
bool BtHost::Conn::write(uint16_t handle, const uint8_t *data, size_t len, bool with_response) {
  return p_->state == PeerState::CONNECTED && h_->link_->write(p_->addr, handle, data, len, with_response);
}
bool BtHost::Conn::subscribe(uint16_t cccd_handle) { return p_->state == PeerState::CONNECTED && h_->link_->subscribe(p_->addr, cccd_handle); }

bool BtHost::Conn::read_uuid(const BtUuid &u) { return p_->state == PeerState::CONNECTED && !p_->closing && h_->link_->read_uuid(p_->addr, u); }
bool BtHost::Conn::write_uuid(const BtUuid &u, const uint8_t *data, size_t len) {
  return p_->state == PeerState::CONNECTED && !p_->closing && h_->link_->write_uuid(p_->addr, u, data, len);
}
bool BtHost::Conn::setup_secure(const BtUuid &w, const BtUuid &n) {
  return p_->state == PeerState::CONNECTED && !p_->closing && h_->link_->setup_secure(p_->addr, w, n);
}
void BtHost::Conn::close() {
  if (p_->state != PeerState::CONNECTED || p_->closing)
    return;
  p_->closing = true;
  p_->close_ms = h_->now_();
  h_->link_->disconnect(p_->addr);
}

BtHost::BtHost(BtLink *link, std::function<uint32_t()> now_ms, size_t max_conn) : link_(link), now_(std::move(now_ms)), max_conn_(max_conn) {
  if (link_ != nullptr) {
    link_->set_events(this);
    if (link_->max_connections() < max_conn_)
      max_conn_ = link_->max_connections();  // der Stack hält nicht mehr, als er kann
  }
}

const BtDevice *BtHost::device(const std::string &id) const {
  for (const auto &e : entries_)
    if (id == e.dev->id())
      return e.dev;
  return nullptr;
}

void BtHost::add(BtDevice *dev, const BtDeviceDesc *desc, const std::vector<BtAddr> &macs) {
  const size_t idx = entries_.size();
  entries_.push_back({dev, desc});
  if (desc->active_scan && link_ != nullptr)
    link_->set_active_scan(true);
  for (const BtAddr &m : macs) {
    Peer p;
    p.entry = idx;
    p.addr = m;
    p.state = desc->kind == BtKind::ADVERTISE ? PeerState::LISTEN : PeerState::IDLE;
    peers_.push_back(std::move(p));
    peers_.back().conn = std::make_unique<Conn>(this, &peers_.back());
    watch_.push_back(m);
  }
}

bool BtHost::start() {
  std::lock_guard<std::mutex> l(start_mu_);  // zwei Aufrufer (Main-Loop und Konsole) starten den Stack nie doppelt
  if (stopped_)
    return false;  // nach shutdown() bleibt Bluetooth bis zum Neustart aus
  if (started_)
    return true;
  if (link_ == nullptr || !link_->start()) {
    failed_ = true;
    return false;
  }
  started_ = true;
  failed_ = false;
  return true;
}

bool BtHost::shutdown() {
  std::lock_guard<std::mutex> sl(start_mu_);
  if (stopped_)
    return false;
  stopped_ = true;
  const bool was_running = started_.exchange(false);  // ab jetzt tut loop() nichts mehr
  if (!was_running)
    return false;
  if (link_ != nullptr)
    link_->stop();  // danach kommen keine Ereignisse mehr
  {
    std::lock_guard<std::mutex> l(mu_);
    adverts_.clear();
    ctrl_.clear();
    collect_ = false;
    info_.clear();
  }
  const uint32_t now = now_();
  for (Peer &p : peers_) {  // alle Verbindungen sind weg: die Geräte erfahren es, damit ihre Frist (Busfehler) läuft
    if (p.state == PeerState::CONNECTED)
      entries_[p.entry].dev->on_disconnected(p.addr);
    p.state = p.state == PeerState::LISTEN ? PeerState::LISTEN : PeerState::IDLE;
    p.seen = false;
    p.closing = false;
    p.next_try_ms = now;
  }
  stop_req_ = false;
  return true;
}

bool BtHost::request_shutdown() {
  std::lock_guard<std::mutex> sl(start_mu_);
  if (stopped_)
    return false;
  if (!started_) {  // nichts zu beenden, aber ein Start (bt scan) während des OTA-Abrufs würde den Heap wieder belegen
    stopped_ = true;
    return false;
  }
  stop_req_ = true;
  return true;
}

bool BtHost::watched_locked(const BtAddr &a) const {
  for (const BtAddr &w : watch_)
    if (w == a)
      return true;
  return false;
}

void BtHost::on_advert(const BtAdvert &a) {
  std::lock_guard<std::mutex> l(mu_);
  if (!collect_ && !watched_locked(a.addr))
    return;
  if (adverts_.size() >= kMaxAdverts) {
    dropped_++;
    return;
  }
  adverts_.push_back(a);
}

void BtHost::on_connect_result(const BtAddr &peer, bool ok) {
  std::lock_guard<std::mutex> l(mu_);
  if (ctrl_.size() >= kMaxCtrl)
    return;  // Überlauf: der Aufbau-Timeout des Hosts fängt ein verlorenes Ergebnis ab
  Ctrl c;
  c.kind = ok ? Ctrl::CONNECT_OK : Ctrl::CONNECT_FAIL;
  c.peer = peer;
  ctrl_.push_back(std::move(c));
}

void BtHost::on_disconnected(const BtAddr &peer) {
  std::lock_guard<std::mutex> l(mu_);
  if (ctrl_.size() >= kMaxCtrl)
    return;
  Ctrl c;
  c.kind = Ctrl::DISCONNECTED;
  c.peer = peer;
  ctrl_.push_back(std::move(c));
}

void BtHost::on_notify(const BtAddr &peer, uint16_t handle, const uint8_t *data, size_t len) {
  std::lock_guard<std::mutex> l(mu_);
  if (ctrl_.size() >= kMaxCtrl)
    return;
  Ctrl c;
  c.kind = Ctrl::NOTIFY;
  c.peer = peer;
  c.handle = handle;
  c.data.assign(data, data + len);
  ctrl_.push_back(std::move(c));
}

void BtHost::on_gatt(const BtAddr &peer, bool ok, const uint8_t *data, size_t len) {
  std::lock_guard<std::mutex> l(mu_);
  if (ctrl_.size() >= kMaxCtrl)
    return;  // das Gerät bricht nach seiner Frist selbst ab
  Ctrl c;
  c.kind = Ctrl::GATT;
  c.peer = peer;
  c.handle = ok ? 1 : 0;
  if (data != nullptr)
    c.data.assign(data, data + len);
  ctrl_.push_back(std::move(c));
}

void BtHost::on_setup(const BtAddr &peer, bool ok, uint16_t write_handle, uint16_t notify_handle) {
  std::lock_guard<std::mutex> l(mu_);
  if (ctrl_.size() >= kMaxCtrl)
    return;  // das Gerät bricht nach seiner Frist selbst ab
  Ctrl c;
  c.kind = Ctrl::SETUP;
  c.peer = peer;
  c.handle = ok ? notify_handle : 0;
  if (ok)
    c.data = {static_cast<uint8_t>(write_handle), static_cast<uint8_t>(write_handle >> 8)};
  ctrl_.push_back(std::move(c));
}

// Art POLL: Ende der Verbindung ist der Normalfall, kein Fehler: kein Backoff, die nächste Messung bestimmt das Gerät.
void BtHost::poll_closed(Peer *p) {
  p->state = PeerState::IDLE;
  p->closing = false;
  p->backoff_ms = kInitialBackoffMs;
  entries_[p->entry].dev->on_disconnected(p->addr);
}

BtHost::Peer *BtHost::peer_of(const BtAddr &a) {
  for (Peer &p : peers_)
    if (p.addr == a)
      return &p;
  return nullptr;
}

void BtHost::fail_peer(Peer *p, uint32_t now) {
  if (p->state == PeerState::CONNECTING && is_poll(*p))
    entries_[p->entry].dev->on_connect_failed(p->addr);
  p->state = PeerState::BACKOFF;
  p->next_try_ms = now + p->backoff_ms;
  p->backoff_ms = std::min<uint32_t>(p->backoff_ms * 2, kMaxBackoffMs);
}

void BtHost::handle_ctrl(const Ctrl &c, uint32_t now) {
  Peer *p = peer_of(c.peer);
  if (p == nullptr)
    return;
  BtDevice *dev = entries_[p->entry].dev;
  switch (c.kind) {
    case Ctrl::CONNECT_OK:
      if (p->state != PeerState::CONNECTING)
        return;  // Ergebnis eines schon abgebrochenen Aufbaus
      p->state = PeerState::CONNECTED;
      p->closing = false;  // ein früheres close() gilt nicht für diese Verbindung
      p->since_ms = now;
      dev->on_connected(p->conn.get());
      break;
    case Ctrl::CONNECT_FAIL:
      if (p->state == PeerState::CONNECTING)
        fail_peer(p, now);
      break;
    case Ctrl::DISCONNECTED:
      if (p->state == PeerState::CONNECTED && is_poll(*p)) {
        poll_closed(p);
      } else if (p->state == PeerState::CONNECTED) {
        const bool good = static_cast<uint32_t>(now - p->since_ms) >= kGoodConnectionMs;
        if (good)
          p->backoff_ms = kInitialBackoffMs;
        dev->on_disconnected(p->addr);
        fail_peer(p, now);
        if (good)
          p->next_try_ms = now + kInitialBackoffMs;
      } else if (p->state == PeerState::CONNECTING) {
        fail_peer(p, now);
      }
      break;
    case Ctrl::GATT:
      if (p->state == PeerState::CONNECTED && !p->closing)
        dev->on_gatt(p->addr, c.handle != 0, c.data.data(), c.data.size());
      break;
    case Ctrl::SETUP:
      if (p->state == PeerState::CONNECTED && !p->closing) {
        const bool ok = c.data.size() == 2;
        dev->on_setup(p->addr, ok, ok ? static_cast<uint16_t>(c.data[0] | c.data[1] << 8) : 0, c.handle);
      }
      break;
    case Ctrl::NOTIFY:
      if (p->state == PeerState::CONNECTED)
        dev->on_notify(p->addr, c.handle, c.data.data(), c.data.size());
      break;
  }
}

void BtHost::handle_advert(const BtAdvert &a, uint32_t now) {
  {
    std::lock_guard<std::mutex> l(mu_);
    if (collect_) {
      auto it = std::find_if(scan_.begin(), scan_.end(), [&](const ScanEntry &e) { return e.addr == a.addr; });
      if (it == scan_.end() && scan_.size() < kMaxScan) {
        scan_.push_back(ScanEntry{});
        it = scan_.end() - 1;
        it->addr = a.addr;
      }
      if (it != scan_.end()) {
        const uint8_t *vd;
        size_t vn;
        VicHeader vh;
        if (victron_find(a.data, &vd, &vn, &vh)) {
          const VicType *t = victron_type(vh.record);
          it->hint = std::string("Victron ") + (t != nullptr ? t->name : "?");
        }
        GasReading gr;
        if (gas_decode_mopeka_pro(a.data, a.addr, 100, &gr))
          it->hint = "Mopeka Pro";
        else if (gas_decode_mopeka_std(a.data, a.addr, 100, &gr))
          it->hint = "Mopeka Standard";
        else if (gas_decode_senso4s(a.data, a.addr, 100, &gr))
          it->hint = "Senso4s";
        else if (gas_decode_dimes(a.data, a.addr, 100, &gr))
          it->hint = "Rotarex DIMES";
        else if (lc_advert(a.data))
          it->hint = "Truma LevelControl";
        GoveeRecord gv;  // Kennung 0x0001 (H510x) nutzen auch andere Geräte: dort kein Hinweis
        if (govee_decode_adv(a.data, &gv) && gv.model != GoveeModel::H510X)
          it->hint = "Govee";
        it->rssi = a.rssi;
        it->count++;
        it->connectable = it->connectable || a.connectable;
        const std::string n = bt_ad_name(a.data);  // das Werbepaket oder die Scan-Antwort trägt den Namen, nicht jedes beides
        if (!n.empty())
          it->name = n;
      }
    }
  }
  for (Peer &p : peers_) {
    if (!(p.addr == a.addr))
      continue;
    p.addr.type = a.addr.type;  // für den Verbindungsaufbau
    p.rssi = a.rssi;
    p.seen_ms = now;
    p.seen = true;
    entries_[p.entry].dev->on_advert(a);
  }
}

void BtHost::schedule(uint32_t now) {
  size_t busy = 0;
  bool connecting = false, polling = false;
  for (Peer &p : peers_) {
    if (p.state == PeerState::CONNECTING) {
      busy++;
      connecting = true;
      if (static_cast<uint32_t>(now - p.since_ms) >= kConnectTimeoutMs) {  // der Stack meldet sich nicht
        link_->disconnect(p.addr);
        fail_peer(&p, now);
        busy--;
        connecting = false;
      }
    } else if (p.state == PeerState::CONNECTED) {
      busy++;
      if (is_poll(p)) {
        if (p.closing && static_cast<uint32_t>(now - p.close_ms) >= kCloseTimeoutMs) {
          poll_closed(&p);
          busy--;
        } else if (!p.closing && static_cast<uint32_t>(now - p.since_ms) >= kPollMaxMs) {
          p.conn->close();
        }
      }
    }
    if (is_poll(p) && (p.state == PeerState::CONNECTING || p.state == PeerState::CONNECTED))
      polling = true;
  }
  if (connecting || peers_.empty() || busy >= max_conn_)
    return;  // nur ein Aufbau gleichzeitig, und nie mehr Verbindungen als Plätze
  for (size_t i = 0; i < peers_.size(); i++) {
    Peer &p = peers_[(rr_ + i) % peers_.size()];
    if (p.state != PeerState::IDLE && p.state != PeerState::BACKOFF)
      continue;
    if (p.state == PeerState::BACKOFF && static_cast<int32_t>(now - p.next_try_ms) < 0)
      continue;
    if (!p.seen || static_cast<uint32_t>(now - p.seen_ms) > kSeenMaxAgeMs)
      continue;  // das Gerät wirbt nicht (ausgeschaltet, außer Reichweite oder schon verbunden)
    if (is_poll(p) && (polling || !entries_[p.entry].dev->wants_connection(p.addr)))
      continue;  // alle POLL-Geräte teilen sich einen Verbindungsplatz
    if (gate_ && !gate_())
      return;  // kein Fehlversuch: beim nächsten Durchlauf erneut
    p.state = PeerState::CONNECTING;
    p.since_ms = now;
    if (!link_->connect(p.addr))
      fail_peer(&p, now);
    rr_ = (rr_ + i + 1) % peers_.size();
    return;
  }
}

void BtHost::snapshot(uint32_t now) {
  std::vector<PeerInfo> &v = info_work_;  // wiederverwendet: nach dem ersten Durchlauf keine Heap-Zugriffe mehr (Kennungen sind kurze Strings)
  v.clear();
  for (const Peer &p : peers_) {
    PeerInfo i;
    i.dev_id = entries_[p.entry].desc->id;
    i.addr = p.addr;
    i.state = p.state;
    i.seen = p.seen;
    i.rssi = p.rssi;
    i.seen_ago_ms = p.seen ? static_cast<uint32_t>(now - p.seen_ms) : 0;
    i.retry_in_ms = (p.state == PeerState::BACKOFF && static_cast<int32_t>(p.next_try_ms - now) > 0) ? p.next_try_ms - now : 0;
    if (is_poll(p))
      i.has_poll = entries_[p.entry].dev->poll_info(p.addr, now, &i.poll);
    v.push_back(i);
  }
  std::lock_guard<std::mutex> l(mu_);
  info_.swap(v);
}

void BtHost::loop() {
  if (stop_req_)
    shutdown();
  if (!started_) {
    if (stopped_) {  // Stack ist aus (OTA): die Geräte laufen weiter, damit ihre Frist den BT-Busfehler meldet
      const uint32_t t = now_();
      if (!ticked_ || static_cast<uint32_t>(t - last_tick_) >= kTickMs) {
        ticked_ = true;
        last_tick_ = t;
        for (Entry &e : entries_)
          e.dev->tick(t);
      }
    }
    return;
  }
  const uint32_t now = now_();
  {
    std::lock_guard<std::mutex> l(mu_);
    ctrl_work_.swap(ctrl_);  // beide Seiten sind dauerhaft angelegte Puffer: Tauschen allokiert nichts
    adverts_work_.swap(adverts_);
    if (collect_ && static_cast<int32_t>(now - scan_deadline_) >= 0)
      collect_ = false;
  }
  for (const Ctrl &c : ctrl_work_)
    handle_ctrl(c, now);
  for (const BtAdvert &a : adverts_work_)
    handle_advert(a, now);
  ctrl_work_.clear();
  adverts_work_.clear();
  schedule(now);
  if (!ticked_ || static_cast<uint32_t>(now - last_tick_) >= kTickMs) {
    ticked_ = true;
    last_tick_ = now;
    for (Entry &e : entries_)
      e.dev->tick(now);
  }
  snapshot(now);
}

bool BtHost::scan_begin(uint32_t duration_ms) {
  if (!start())
    return false;
  std::lock_guard<std::mutex> l(mu_);
  scan_.clear();
  collect_ = true;
  scan_deadline_ = now_() + duration_ms;
  return true;
}

bool BtHost::scan_running() const {
  std::lock_guard<std::mutex> l(mu_);
  return collect_;
}

std::vector<BtHost::ScanEntry> BtHost::scan_results() const {
  std::vector<ScanEntry> v;
  {
    std::lock_guard<std::mutex> l(mu_);
    v = scan_;
  }
  std::stable_sort(v.begin(), v.end(), [](const ScanEntry &a, const ScanEntry &b) { return a.rssi > b.rssi; });
  return v;
}

std::vector<BtHost::PeerInfo> BtHost::peers() const {
  std::lock_guard<std::mutex> l(mu_);
  return info_;
}

uint32_t BtHost::dropped_adverts() const {
  std::lock_guard<std::mutex> l(mu_);
  return dropped_;
}

}  // namespace lin_bus_adapter
