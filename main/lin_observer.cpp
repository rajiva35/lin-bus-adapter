// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "lin_observer.h"

#include <cstdio>

#include "lba_text.h"

namespace lin_bus_adapter {

void LinObserver::configure(lin::FrameChecksum cs, uint32_t baud, uint8_t stop_bits) {
  parser_.configure(cs, baud, stop_bits);
  ring_.clear();  // Bytes aus der Zeit vor der Einstellung gehören nicht zum neuen Bus
  dropped_reported_ = 0;
  parser_.set_callback([this](const lin::ObservedFrame &f) {
    if (sink_)
      sink_(lin::format_frame_line(f));
    if (frame_sink_ && f.status == lin::FrameStatus::VALID)  // ein Dekoder bekommt nur gesicherte Frames
      frame_sink_(f);
  });
  configured_ = true;
}

void LinObserver::tap(void *ctx, const uint8_t *data, size_t len, uint32_t t_us) {
  LinObserver *o = static_cast<LinObserver *>(ctx);
  if (o == nullptr)
    return;
  for (size_t i = 0; i < len; i++)
    o->ring_.push(data[i], t_us);
}

void LinObserver::loop(uint32_t now_us) {
  if (!configured_)
    return;
  lin::TapByte tb;
  while (ring_.pop(&tb))
    parser_.feed(tb.b, tb.t_us);
  parser_.tick(now_us);
  const uint32_t d = ring_.dropped();
  if (d != dropped_reported_) {
    char b[96];
    snprintf(b, sizeof(b), LBA_T_OBS_DROPPED, (unsigned) (d - dropped_reported_));
    dropped_reported_ = d;
    if (sink_)
      sink_(b);
  }
}

}  // namespace lin_bus_adapter
