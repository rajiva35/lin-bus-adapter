// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

// Kompakter Speicher für die Discovery-Nachrichten, die nach jedem Verbinden erneut gesendet werden. Ein std::vector<DiscoveryMessage> braucht je Nachricht
// zwei std::string (64 Byte) plus zwei Heap-Blöcke samt Verwaltung und der Vektor hält bis zu doppelt so viele Plätze wie benutzt: bei 134 Nachrichten
// gemessen gut doppelt so viel wie der Text selbst. Hier liegen alle Texte hintereinander in einem Block (Topic, dann Nutzlast) und je Nachricht gibt es
// nur 8 Byte Verzeichnis. Die Nachrichten werden beim Start einzeln eingefügt (der Aufrufer kann die Quelle sofort freigeben) und später Stück für
// Stück ausgelesen. Nur aus der Main-Loop benutzen (kein Schutz gegen mehrere Tasks); nach dem Start wird nichts mehr eingefügt.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "adapter_discovery.h"

namespace lin_bus_adapter {

class DiscoveryStore {
 public:
  // Fügt eine Nachricht an. Topic und Nutzlast sind je höchstens 65535 Byte lang (die größte gemessene Nachricht hat 1305 Byte); längere Texte werden
  // abgeschnitten.
  void add(const DiscoveryMessage &m) {
    const size_t tl = m.topic.size() > kMaxPart ? kMaxPart : m.topic.size();
    const size_t pl = m.payload.size() > kMaxPart ? kMaxPart : m.payload.size();
    Rec r;
    r.off = (uint32_t) blob_.size();
    r.topic_len = (uint16_t) tl;
    r.payload_len = (uint16_t) pl;
    blob_.append(m.topic, 0, tl);
    blob_.append(m.payload, 0, pl);
    recs_.push_back(r);
  }
  void add(const std::vector<DiscoveryMessage> &v) {
    size_t extra = 0;
    for (const DiscoveryMessage &m : v)
      extra += m.topic.size() + m.payload.size();
    blob_.reserve(blob_.size() + extra);  // genau, kein Verdoppeln
    recs_.reserve(recs_.size() + v.size());
    for (const DiscoveryMessage &m : v)
      add(m);
  }
  // Nach dem letzten add(): überschüssige Kapazität zurückgeben.
  void finish() {
    blob_.shrink_to_fit();
    recs_.shrink_to_fit();
  }

  size_t count() const { return recs_.size(); }
  size_t text_bytes() const { return blob_.size(); }  // Topic + Nutzlast aller Nachrichten
  size_t heap_bytes() const { return blob_.capacity() + recs_.capacity() * sizeof(Rec); }  // was der Speicher auf dem Heap belegt (ohne Verwaltung)

  // Nachricht i in die übergebenen Strings kopieren (deren Kapazität wird wiederverwendet). false, wenn es i nicht gibt.
  bool get(size_t i, std::string *topic, std::string *payload) const {
    if (i >= recs_.size())
      return false;
    const Rec &r = recs_[i];
    topic->assign(blob_, r.off, r.topic_len);
    payload->assign(blob_, r.off + r.topic_len, r.payload_len);
    return true;
  }

 private:
  struct Rec {
    uint32_t off;  // Beginn des Topics im Block
    uint16_t topic_len;
    uint16_t payload_len;
  };
  static constexpr size_t kMaxPart = 0xFFFF;
  std::string blob_;
  std::vector<Rec> recs_;
};

}  // namespace lin_bus_adapter
