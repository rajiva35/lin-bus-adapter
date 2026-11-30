// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "lin_diag.h"

#include <algorithm>
#include <cstring>

#include "esp_log.h"
#include "lba_text.h"

namespace lin {

static const char *const TAG = "lin_diag";
static constexpr uint8_t PAD = 0xFF;

const char *diag_status_name(DiagStatus s) {
  switch (s) {
    case DiagStatus::OK: return "OK";
    case DiagStatus::TIMEOUT: return "TIMEOUT";
    case DiagStatus::BUS_ERROR: return "BUS_ERROR";
    case DiagStatus::PROTOCOL_ERROR: return "PROTOCOL_ERROR";
    case DiagStatus::TOO_LONG: return "TOO_LONG";
  }
  return "?";
}

std::vector<std::vector<uint8_t>> diag_build_request(uint8_t nad, const std::vector<uint8_t> &p) {
  std::vector<std::vector<uint8_t>> frames;
  if (p.size() > kDiagMaxPayload || p.empty())
    return frames;
  if (p.size() <= 6) {
    std::vector<uint8_t> f(8, PAD);
    f[0] = nad;
    f[1] = static_cast<uint8_t>(p.size());
    std::copy(p.begin(), p.end(), f.begin() + 2);
    frames.push_back(f);
    return frames;
  }
  std::vector<uint8_t> ff(8, PAD);
  ff[0] = nad;
  ff[1] = static_cast<uint8_t>(0x10 | ((p.size() >> 8) & 0x0F));
  ff[2] = static_cast<uint8_t>(p.size() & 0xFF);
  std::copy(p.begin(), p.begin() + 5, ff.begin() + 3);
  frames.push_back(ff);
  size_t pos = 5;
  uint8_t sn = 1;
  while (pos < p.size()) {
    std::vector<uint8_t> cf(8, PAD);
    cf[0] = nad;
    cf[1] = static_cast<uint8_t>(0x20 | (sn & 0x0F));
    const size_t n = std::min<size_t>(6, p.size() - pos);
    std::copy(p.begin() + pos, p.begin() + pos + n, cf.begin() + 2);
    frames.push_back(cf);
    pos += n;
    sn = (sn + 1) & 0x0F;
  }
  return frames;
}

// Pollt Header 0x3D, bis ein Frame mit passendem NAD und gültiger Prüfsumme kommt (oder das Zeitbudget leer ist).
// Rückgabe: OK mit Frame in f, TIMEOUT oder BUS_ERROR.
static DiagStatus poll_response(LinMaster &m, uint8_t nad, uint32_t timeout_ms, uint8_t f[8], uint32_t *polls) {
  const uint32_t period_ms = std::max<uint32_t>(1, frame_max_us(m.config(), 8) / 1000);
  const uint32_t budget = std::max<uint32_t>(1, timeout_ms / period_ms);
  for (uint32_t i = 0; i < budget; i++) {
    Request rq;
    rq.id = kDiagSlaveResponseId;
    rq.type = ReqType::SUBSCRIBE;
    rq.checksum = Checksum::CLASSIC;
    rq.len = 8;
    const Result r = m.execute(rq);
    (*polls)++;
    if (r.status == Status::ECHO_ERROR || r.status == Status::UART_ERROR)
      return DiagStatus::BUS_ERROR;
    if (r.status != Status::OK)
      continue;  // TIMEOUT: Slave noch nicht bereit; CHECKSUM: Störung -> weiter versuchen
    if (nad != 0x7F && r.data[0] != nad)
      continue;  // Antwort eines anderen Knotens
    memcpy(f, r.data, 8);
    return DiagStatus::OK;
  }
  return DiagStatus::TIMEOUT;
}

DiagResult diag_transact(LinMaster &m, uint8_t nad, const std::vector<uint8_t> &request, uint32_t timeout_ms) {
  DiagResult res;
  if (request.size() > kDiagMaxPayload) {
    res.status = DiagStatus::TOO_LONG;
    return res;
  }
  const auto frames = diag_build_request(nad, request);
  if (frames.empty()) {
    res.status = DiagStatus::PROTOCOL_ERROR;
    return res;
  }

  // --- Anfrage senden
  for (const auto &f : frames) {
    Request rq;
    rq.id = kDiagMasterRequestId;
    rq.type = ReqType::PUBLISH;
    rq.checksum = Checksum::CLASSIC;
    rq.len = 8;
    std::copy(f.begin(), f.end(), rq.data);
    if (m.execute(rq).status != Status::OK) {
      res.status = DiagStatus::BUS_ERROR;
      return res;
    }
  }

  // --- Antwort lesen
  uint8_t f[8];
  DiagStatus st = poll_response(m, nad, timeout_ms, f, &res.polls);
  if (st != DiagStatus::OK) {
    res.status = st;
    return res;
  }
  res.nad = f[0];
  const uint8_t type = f[1] >> 4;
  if (type == 0) {  // Single Frame
    const uint8_t len = f[1] & 0x0F;
    if (len < 1 || len > 6) {
      res.status = DiagStatus::PROTOCOL_ERROR;
      return res;
    }
    res.payload.assign(f + 2, f + 2 + len);
    res.status = DiagStatus::OK;
    return res;
  }
  if (type != 1) {  // erwartet First Frame
    res.status = DiagStatus::PROTOCOL_ERROR;
    return res;
  }
  const size_t total = (static_cast<size_t>(f[1] & 0x0F) << 8) | f[2];
  if (total < 7) {
    res.status = DiagStatus::PROTOCOL_ERROR;
    return res;
  }
  res.payload.assign(f + 3, f + 8);
  uint8_t sn = 1;
  while (res.payload.size() < total) {
    st = poll_response(m, res.nad, timeout_ms, f, &res.polls);
    if (st != DiagStatus::OK) {
      res.status = st;
      return res;
    }
    if ((f[1] >> 4) != 2 || (f[1] & 0x0F) != sn) {
      ESP_LOGW(TAG, LBA_T_LM_CF_UNEXPECTED, f[1], sn);
      res.status = DiagStatus::PROTOCOL_ERROR;
      return res;
    }
    const size_t n = std::min<size_t>(6, total - res.payload.size());
    res.payload.insert(res.payload.end(), f + 2, f + 2 + n);
    sn = (sn + 1) & 0x0F;
  }
  res.status = DiagStatus::OK;
  return res;
}

}  // namespace lin
