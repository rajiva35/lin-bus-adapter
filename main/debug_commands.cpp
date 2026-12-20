// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "debug_commands.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

#include "lin_diag.h"
#include "lba_text.h"

namespace lin_bus_adapter {

namespace {

std::string lower(std::string s) {
  for (auto &c : s)
    c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string hex_bytes(const uint8_t *d, size_t n) {
  std::string s;
  char b[4];
  for (size_t i = 0; i < n; i++) {
    snprintf(b, sizeof(b), "%02X", d[i]);
    s += (i ? " " : "");
    s += b;
  }
  return s;
}

// Zahl: dezimal oder mit 0x-Präfix hexadezimal.
bool parse_num(const std::string &s, unsigned long max, unsigned long *out) {
  if (s.empty())
    return false;
  char *end = nullptr;
  const bool hex = s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
  const unsigned long v = strtoul(s.c_str(), &end, hex ? 16 : 10);
  if (*end != '\0' || v > max)
    return false;
  *out = v;
  return true;
}

// Datenbyte: immer hexadezimal (mit oder ohne 0x).
bool parse_hex_byte(const std::string &s, uint8_t *out) {
  if (s.empty())
    return false;
  char *end = nullptr;
  const unsigned long v = strtoul(s.c_str(), &end, 16);
  if (*end != '\0' || v > 0xFF)
    return false;
  *out = static_cast<uint8_t>(v);
  return true;
}

bool parse_checksum(const std::string &s, lin::Checksum *out) {
  const std::string l = lower(s);
  if (l == "auto") { *out = lin::Checksum::AUTO; return true; }
  if (l == "classic") { *out = lin::Checksum::CLASSIC; return true; }
  if (l == "enhanced" || l == "enh") { *out = lin::Checksum::ENHANCED; return true; }
  if (l == "enhanced-np" || l == "np") { *out = lin::Checksum::ENHANCED_NP; return true; }
  return false;
}

bool parse_onoff(const std::string &s, bool *out) {
  const std::string l = lower(s);
  if (l == "on" || l == "1") { *out = true; return true; }
  if (l == "off" || l == "0") { *out = false; return true; }
  return false;
}

const char *type_name(lin::ReqType t) {
  switch (t) {
    case lin::ReqType::HEADER_ONLY: return "HDR";
    case lin::ReqType::PUBLISH: return "PUB";
    case lin::ReqType::SUBSCRIBE: return "SUB";
  }
  return "?";
}

// Beim Ausführen eines Konsolenbefehls wird die Trace-Ausgabe für diesen Thread unterdrückt (der Befehl gibt sein
// Ergebnis selbst aus). Transaktionen aus anderen Tasks (Geräte) bleiben im Trace sichtbar.
thread_local bool tl_in_console_cmd = false;

struct CmdScope {
  CmdScope() { tl_in_console_cmd = true; }
  ~CmdScope() { tl_in_console_cmd = false; }
};

}  // namespace

std::string format_lin_result(const lin::Request &rq, const lin::Result &r) {
  char head[96];
  snprintf(head, sizeof(head), "LIN %s id=0x%02X pid=0x%02X", type_name(rq.type), r.id, r.pid);
  std::string s = head;
  if (rq.raw_max > 0 && rq.type == lin::ReqType::SUBSCRIBE && (r.status == lin::Status::OK || r.status == lin::Status::TIMEOUT)) {  // Rohmodus
    if (r.raw_len > 0) {
      char rb[40];
      snprintf(rb, sizeof(rb), LBA_T_LIN_RAW_BYTES, (unsigned) r.raw_len);
      s += rb + hex_bytes(r.raw, r.raw_len) + "]";
    }
  } else if (rq.type != lin::ReqType::HEADER_ONLY && r.status != lin::Status::INVALID && r.status != lin::Status::UART_ERROR) {
    s += std::string(" ") + lin::checksum_name(r.checksum_used);
    if (r.len > 0 || r.status == lin::Status::OK) {
      char l[16];
      snprintf(l, sizeof(l), " len=%u ", r.len);
      s += l;
      s += "[" + hex_bytes(r.data, r.len) + "]";
    }
    if (rq.type == lin::ReqType::PUBLISH || r.raw_len > r.len) {
      char c[24];
      snprintf(c, sizeof(c), " crc=0x%02X", rq.type == lin::ReqType::PUBLISH ? r.checksum_calc : r.checksum_rx);
      s += c;
    }
    if (r.status == lin::Status::CHECKSUM) {
      char c[32];
      snprintf(c, sizeof(c), LBA_T_LIN_ERR_EXPECTED, r.checksum_calc);
      s += c;
    }
    if (r.status == lin::Status::TIMEOUT && r.raw_len > 0)
      s += " raw=[" + hex_bytes(r.raw, r.raw_len) + "]";
  }
  if (r.status == lin::Status::ECHO_ERROR) {  // was vom eigenen Senden zurückgelesen wurde (zeigt z. B. zu späte, fehlende oder falsche Bytes)
    char e[128];
    if (r.raw_len > 0)
      snprintf(e, sizeof(e), LBA_T_LIN_ECHO_RX, hex_bytes(r.raw, r.raw_len).c_str());
    else
      snprintf(e, sizeof(e), "%s%s", LBA_T_LIN_ECHO_NONE,
               r.rx_level == 0 ? LBA_T_LIN_ECHO_PIN_LOW : (r.rx_level == 1 ? LBA_T_LIN_ECHO_PIN_HIGH : ""));
    s += e;
  }
  char tail[48];
  snprintf(tail, sizeof(tail), " -> %s %.1f ms", lin::status_name(r.status), r.duration_us / 1000.0);
  return s + tail;
}

namespace {

void lin_status(DebugContext &c) {
  auto *m = c.master;
  const auto &cfg = m->config();
  const auto st = m->stats();
  char b[200];
  snprintf(b, sizeof(b), LBA_T_LIN_CFG_LINE, cfg.uart_num, cfg.tx_pin,
           cfg.rx_pin, (unsigned) cfg.baud, cfg.stop_bits, lin::checksum_name(cfg.default_checksum), cfg.tx_echo ? LBA_T_ON : LBA_T_OFF,
           m->trace_enabled() ? LBA_T_ON : LBA_T_OFF);
  std::string t = b;
  snprintf(b, sizeof(b), LBA_T_LIN_BREAK_LINE,
           (double) cfg.brk.break_bits, (unsigned) lin::break_baud(cfg.brk), (double) lin::break_dominant_us(cfg.brk),
           (double) lin::break_delimiter_us(cfg.brk), lin::frame_max_us(cfg, 8) / 1000.0, (unsigned) lin::response_timeout_ms(cfg, 8));
  t += b;
  snprintf(b, sizeof(b), LBA_T_LIN_STATS_LINE, (unsigned long) st.ok,
           (unsigned long) st.timeout, (unsigned long) st.checksum, (unsigned long) st.echo, (unsigned long) st.invalid);
  t += b;
  if (c.fault_pin >= 0)
    snprintf(b, sizeof(b), LBA_T_LIN_BUS_FAULT_LINE, m->bus_fault() ? LBA_T_ON : LBA_T_OFF, c.fault_pin);
  else
    snprintf(b, sizeof(b), LBA_T_LIN_BUS_FAULT_NOPIN, m->bus_fault() ? LBA_T_ON : LBA_T_OFF);
  t += b;
  const std::string owners = c.line_owners ? c.line_owners() : std::string();
  if (!owners.empty()) {
    snprintf(b, sizeof(b), LBA_T_LIN_LINE_FROM_DEVICES, owners.c_str());
    t += std::string("\n") + b;
  }
  c.console->print(t);
}

bool parse_tx(DebugContext &c, const std::vector<std::string> &a, lin::Request *out) {
  unsigned long id;
  if (a.size() < 3 || !parse_num(a[1], 63, &id)) {
    c.console->print(LBA_T_LIN_USAGE_TX);
    return false;
  }
  lin::Request rq;
  rq.id = static_cast<uint8_t>(id);
  rq.type = lin::ReqType::PUBLISH;
  for (size_t i = 2; i < a.size(); i++) {
    lin::Checksum cs;
    if (parse_checksum(a[i], &cs)) {
      rq.checksum = cs;
    } else if (rq.len < 8 && parse_hex_byte(a[i], &rq.data[rq.len])) {
      rq.len++;
    } else {
      c.console->print(LBA_T_LIN_BAD_DATA_ARG_A + a[i] + LBA_T_LIN_BAD_DATA_ARG_B);
      return false;
    }
  }
  if (rq.len == 0) {
    c.console->print(LBA_T_LIN_NEED_DATA_BYTE);
    return false;
  }
  *out = rq;
  return true;
}

void lin_tx(DebugContext &c, const std::vector<std::string> &a) {
  lin::Request rq;
  if (!parse_tx(c, a, &rq))
    return;
  CmdScope scope;
  c.console->print(format_lin_result(rq, c.master->execute(rq)));
}

bool parse_rx(DebugContext &c, const std::vector<std::string> &a, lin::Request *out) {
  unsigned long id;
  if (a.size() < 2 || !parse_num(a[1], 63, &id)) {
    c.console->print(LBA_T_LIN_USAGE_RX);
    return false;
  }
  lin::Request rq;
  rq.id = static_cast<uint8_t>(id);
  rq.type = lin::ReqType::SUBSCRIBE;
  rq.len = 0;
  for (size_t i = 2; i < a.size(); i++) {
    lin::Checksum cs;
    unsigned long len;
    if (lower(a[i]) == "raw") {  // Rohmodus: alle Bytes nach dem Header, höchstens max (Standard 32, bis 64), ohne Prüfsummenauswertung
      unsigned long mx = 32;
      if (i + 1 < a.size() && parse_num(a[i + 1], lin::kMaxRawBytes, &mx)) {
        if (mx == 0) {
          c.console->print(LBA_T_LIN_USAGE_RX);
          return false;
        }
        i++;
      }
      rq.raw_max = static_cast<uint8_t>(mx);
    } else if (parse_checksum(a[i], &cs)) {
      rq.checksum = cs;
    } else if (parse_num(a[i], 8, &len)) {
      rq.len = static_cast<uint8_t>(len);
    } else {
      c.console->print(LBA_T_LIN_BAD_DATA_ARG_A + a[i] + "'");
      return false;
    }
  }
  *out = rq;
  return true;
}

void lin_rx(DebugContext &c, const std::vector<std::string> &a) {
  lin::Request rq;
  if (!parse_rx(c, a, &rq))
    return;
  CmdScope scope;
  c.console->print(format_lin_result(rq, c.master->execute(rq)));
}

void lin_diag(DebugContext &c, const std::vector<std::string> &a) {
  unsigned long nad;
  if (a.size() < 3 || !parse_num(a[1], 0x7F, &nad)) {
    c.console->print(LBA_T_LIN_USAGE_DIAG);
    return;
  }
  std::vector<uint8_t> req;
  for (size_t i = 2; i < a.size(); i++) {
    uint8_t b;
    if (!parse_hex_byte(a[i], &b)) {
      c.console->print(LBA_T_LIN_BAD_HEX_BYTE + a[i] + "'");
      return;
    }
    req.push_back(b);
  }
  CmdScope scope;
  const lin::DiagResult r = lin::diag_transact(*c.master, static_cast<uint8_t>(nad), req);
  char b[96];
  snprintf(b, sizeof(b), "DIAG nad=0x%02X -> %s nad=0x%02X polls=%lu len=%u", (unsigned) nad, lin::diag_status_name(r.status), r.nad,
           (unsigned long) r.polls, (unsigned) r.payload.size());
  std::string s = b;
  if (!r.payload.empty())
    s += " [" + hex_bytes(r.payload.data(), r.payload.size()) + "]";
  c.console->print(s);
}

void lin_brk(DebugContext &c, const std::vector<std::string> &a) {
  auto &bc = c.master->break_config();
  if (a.size() >= 3 && lower(a[1]) == "bits") {
    char *end = nullptr;
    const float v = strtof(a[2].c_str(), &end);
    lin::BreakConfig t = bc;
    t.break_bits = v;
    if (*end != '\0' || !lin::break_config_valid(t)) {
      char b[96];
      snprintf(b, sizeof(b), LBA_T_LIN_BRK_RANGE, (double) lin::kBreakBitsMin, (double) lin::kBreakBitsMax);
      c.console->print(b);
      return;
    }
    bc.break_bits = v;
  } else if (a.size() >= 3 && lower(a[1]) == "delim") {
    unsigned long us;
    if (!parse_num(a[2], 2000, &us)) {
      c.console->print(LBA_T_LIN_DELIM_RANGE);
      return;
    }
    bc.delimiter_extra_us = static_cast<uint32_t>(us);
  } else if (a.size() != 1) {
    c.console->print(LBA_T_LIN_USAGE_BRK);
    return;
  }
  char b[160];
  snprintf(b, sizeof(b), LBA_T_LIN_BRK_LINE, (double) bc.break_bits,
           (unsigned) lin::break_baud(bc), (double) lin::break_dominant_us(bc), (double) lin::break_delimiter_us(bc), (unsigned) bc.delimiter_extra_us);
  c.console->print(b);
}

#if CONFIG_LIN_MASTER_BREAK_TESTER
void lin_hdr(DebugContext &c, const std::vector<std::string> &a) {
  unsigned long id, count = 1, period = 20;
  if (a.size() < 2 || !parse_num(a[1], 63, &id) || (a.size() > 2 && !parse_num(a[2], 1000000, &count)) ||
      (a.size() > 3 && (!parse_num(a[3], 10000, &period) || period < 1))) {
    c.console->print(LBA_T_LIN_USAGE_HDR);
    return;
  }
  if (c.hdr == nullptr) {
    c.console->print(LBA_T_LIN_HDR_UNAVAILABLE);
    return;
  }
  lin::Request rq;
  rq.id = static_cast<uint8_t>(id);
  rq.type = lin::ReqType::HEADER_ONLY;
  if (c.hdr->running()) {  // ein laufender Test behält seine Zähler
    c.console->print(LBA_T_LIN_HDR_RUNNING);
    return;
  }
  Console *con = c.console;
  c.hdr->set_on_done([con](uint32_t sent, uint32_t failed) {  // läuft im Master-Task, wenn die feste Anzahl erreicht ist
    char d[96];
    snprintf(d, sizeof(d), LBA_T_LIN_HDR_DONE, (unsigned long) sent, (unsigned long) failed);
    con->print(d);
  });
  if (c.master != nullptr)
    c.master->clear_stats();  // jeder Break-Test zählt bei 0 (ok, timeout, checksum, echo ...) in "lin status"
  if (!c.hdr->start(rq, static_cast<uint32_t>(period), static_cast<uint32_t>(count))) {
    c.console->print(LBA_T_LIN_HDR_RUNNING);
    return;
  }
  char b[160];
  snprintf(b, sizeof(b), LBA_T_LIN_HDR_STARTED, (unsigned) id, lin::protected_id((uint8_t) id), count, period);
  c.console->print(b);
}
#endif

// lin txrx <id> <hex…> rx <id> [len 0..8] [wait <ms>] [classic|enhanced|enhanced-np]
// Sendet Daten und liest danach unmittelbar einen Antwort-Frame (beides in einem Bus-Auftrag, ohne Tippverzögerung).
bool parse_txrx(DebugContext &c, const std::vector<std::string> &a, std::vector<lin::LinMaster::SequenceStep> *out) {
  static const char *const usage =
      LBA_T_LIN_USAGE_TXRX;
  unsigned long tx_id, rx_id;
  if (a.size() < 5 || !parse_num(a[1], 63, &tx_id)) {
    c.console->print(usage);
    return false;
  }
  lin::Request tx, rx;
  tx.id = static_cast<uint8_t>(tx_id);
  tx.type = lin::ReqType::PUBLISH;
  rx.type = lin::ReqType::SUBSCRIBE;
  rx.len = 0;
  size_t i = 2;
  for (; i < a.size() && lower(a[i]) != "rx"; i++) {
    if (tx.len >= 8 || !parse_hex_byte(a[i], &tx.data[tx.len])) {
      c.console->print(LBA_T_LIN_BAD_DATA_BYTE_A + a[i] + LBA_T_LIN_BAD_DATA_BYTE_B);
      return false;
    }
    tx.len++;
  }
  if (tx.len == 0 || i + 1 >= a.size() || !parse_num(a[i + 1], 63, &rx_id)) {
    c.console->print(usage);
    return false;
  }
  rx.id = static_cast<uint8_t>(rx_id);
  unsigned long wait_ms = 0;
  for (i += 2; i < a.size(); i++) {
    lin::Checksum cs;
    unsigned long v;
    if (lower(a[i]) == "wait") {
      if (i + 1 >= a.size() || !parse_num(a[i + 1], 5000, &wait_ms)) {
        c.console->print(usage);
        return false;
      }
      i++;
    } else if (parse_checksum(a[i], &cs)) {
      tx.checksum = cs;
      rx.checksum = cs;
    } else if (parse_num(a[i], 8, &v)) {
      rx.len = static_cast<uint8_t>(v);
    } else {
      c.console->print(LBA_T_LIN_BAD_DATA_ARG_A + a[i] + "'");
      return false;
    }
  }
  out->clear();
  out->push_back({tx, 0});
  out->push_back({rx, static_cast<uint32_t>(wait_ms)});  // Pause vor dem Lese-Frame
  return true;
}

void lin_txrx(DebugContext &c, const std::vector<std::string> &a) {
  std::vector<lin::LinMaster::SequenceStep> steps;
  if (!parse_txrx(c, a, &steps))
    return;
  CmdScope scope;
  const auto res = c.master->execute_pair(steps[0].rq, steps[1].wait_before_ms, steps[1].rq);
  c.console->print(format_lin_result(steps[0].rq, res.first) + "\n" + format_lin_result(steps[1].rq, res.second));
}

// lin txtx <id> <hex…> tx <id> <hex…> [rx <id> [len 0..8]] [wait <ms>] [classic|enhanced|enhanced-np]
// Zwei Sende-Frames mit Pause dazwischen (wait, Standard 0) und optional ein Lese-Frame danach, alles in einem Bus-Auftrag.
// Z. B. ein Frame mit gesetztem Flag, 40 ms Pause, derselbe Frame ohne Flag, danach den Status lesen.
bool parse_txtx(DebugContext &c, const std::vector<std::string> &a, std::vector<lin::LinMaster::SequenceStep> *out) {
  static const char *const usage = LBA_T_LIN_USAGE_TXTX;
  unsigned long id1, id2, id3 = 0;
  if (a.size() < 5 || !parse_num(a[1], 63, &id1)) {
    c.console->print(usage);
    return false;
  }
  lin::Request t1, t2, rx;
  t1.id = static_cast<uint8_t>(id1);
  t1.type = lin::ReqType::PUBLISH;
  t2.type = lin::ReqType::PUBLISH;
  rx.type = lin::ReqType::SUBSCRIBE;
  size_t i = 2;
  for (; i < a.size() && lower(a[i]) != "tx"; i++) {
    if (t1.len >= 8 || !parse_hex_byte(a[i], &t1.data[t1.len])) {
      c.console->print(LBA_T_LIN_BAD_DATA_BYTE_A + a[i] + LBA_T_LIN_BAD_DATA_BYTE_B);
      return false;
    }
    t1.len++;
  }
  if (t1.len == 0 || i + 1 >= a.size() || !parse_num(a[i + 1], 63, &id2)) {
    c.console->print(usage);
    return false;
  }
  t2.id = static_cast<uint8_t>(id2);
  lin::Checksum cs;
  for (i += 2; i < a.size(); i++) {  // Daten des zweiten Frames, bis ein Schlüsselwort kommt
    const std::string w = lower(a[i]);
    if (w == "rx" || w == "wait" || parse_checksum(a[i], &cs))
      break;
    if (t2.len >= 8 || !parse_hex_byte(a[i], &t2.data[t2.len])) {
      c.console->print(LBA_T_LIN_BAD_DATA_BYTE_A + a[i] + LBA_T_LIN_BAD_DATA_BYTE_B);
      return false;
    }
    t2.len++;
  }
  if (t2.len == 0) {
    c.console->print(usage);
    return false;
  }
  bool with_rx = false;
  unsigned long wait_ms = 0;
  for (; i < a.size(); i++) {
    unsigned long v;
    if (lower(a[i]) == "wait") {
      if (i + 1 >= a.size() || !parse_num(a[i + 1], 5000, &wait_ms)) {
        c.console->print(usage);
        return false;
      }
      i++;
    } else if (lower(a[i]) == "rx") {
      if (with_rx || i + 1 >= a.size() || !parse_num(a[i + 1], 63, &id3)) {
        c.console->print(usage);
        return false;
      }
      with_rx = true;
      rx.id = static_cast<uint8_t>(id3);
      i++;
      if (i + 1 < a.size() && parse_num(a[i + 1], 8, &v)) {  // optionale Länge
        rx.len = static_cast<uint8_t>(v);
        i++;
      }
    } else if (parse_checksum(a[i], &cs)) {
      t1.checksum = cs;
      t2.checksum = cs;
      rx.checksum = cs;
    } else {
      c.console->print(LBA_T_LIN_BAD_DATA_ARG_A + a[i] + "'");
      return false;
    }
  }
  out->clear();
  out->push_back({t1, 0});
  out->push_back({t2, static_cast<uint32_t>(wait_ms)});
  if (with_rx)
    out->push_back({rx, 0});
  return true;
}

void lin_txtx(DebugContext &c, const std::vector<std::string> &a) {
  std::vector<lin::LinMaster::SequenceStep> steps;
  if (!parse_txtx(c, a, &steps))
    return;
  CmdScope scope;
  const auto res = c.master->execute_sequence(steps);
  std::string out;
  for (size_t k = 0; k < res.size(); k++)
    out += (k ? "\n" : "") + format_lin_result(steps[k].rq, res[k]);
  c.console->print(out);
}

// lin repeat <abstand_ms 10..3600000> [anzahl] <tx|rx|txrx|txtx|hdr ...>   Auftrag wiederholt ausführen (z. B. Heartbeat, Status-Abfrage), im Master-Task
// lin repeat status                                                          laufende Wiederholungen
// lin repeat stop [<n>|all]                                                  eine oder alle beenden
// Die Argumente nach dem Abstand (und der optionalen Anzahl) sind genau die des Einzelbefehls (derselbe Parser). Es laufen bis zu kRepeatSlots Aufträge
// nebeneinander; jeder ist ein eigenes Master-Gerät und läuft in EINEM Bus-Auftrag (Sequenz). Ausgabe: die Antwort der ersten Ausführung, danach nur
// Fehler (bei Änderung der Fehlerart) und die Rückkehr zu OK. Jeden Frame zeigt "lin trace on" (dann entfällt die eigene Ausgabe).
constexpr unsigned long kRepeatMinMs = 10;
constexpr unsigned long kRepeatMaxMs = 3600000;

std::string join_args(const std::vector<std::string> &a, size_t from) {
  std::string t;
  for (size_t i = from; i < a.size(); i++)
    t += (i > from ? " " : "") + a[i];
  return t;
}

std::string format_lin_steps(const std::vector<lin::SequenceStep> &steps, const lin::Result *res, size_t n) {
  std::string out;
  for (size_t k = 0; k < n && k < steps.size(); k++)
    out += (k ? "\n" : "") + format_lin_result(steps[k].rq, res[k]);
  return out;
}

// Baut aus <tx|rx|txrx|txtx|hdr ...> die Schritte; false = Fehler (Meldung ist schon ausgegeben). rx_only: der Auftrag stört nichts (nur lesen).
bool parse_job(DebugContext &c, const std::vector<std::string> &a, std::vector<lin::SequenceStep> *steps, bool *rx_only) {
  const std::string kw = lower(a[0]);
  steps->clear();
  *rx_only = false;
  if (kw == "tx" || kw == "rx") {
    lin::Request rq;
    if (!(kw == "tx" ? parse_tx(c, a, &rq) : parse_rx(c, a, &rq)))
      return false;
    steps->push_back({rq, 0});
    *rx_only = kw == "rx";
    return true;
  }
  if (kw == "txrx" || kw == "txtx") {
    std::vector<lin::LinMaster::SequenceStep> s;
    if (!(kw == "txrx" ? parse_txrx(c, a, &s) : parse_txtx(c, a, &s)))
      return false;
    for (const auto &st : s)
      steps->push_back(st);
    return true;
  }
  if (kw == "hdr") {
    unsigned long id;
    if (a.size() != 2 || !parse_num(a[1], 63, &id)) {
      c.console->print(LBA_T_LIN_USAGE_REPEAT);
      return false;
    }
    lin::Request rq;
    rq.id = static_cast<uint8_t>(id);
    rq.type = lin::ReqType::HEADER_ONLY;
    steps->push_back({rq, 0});
    return true;
  }
  c.console->print(LBA_T_LIN_USAGE_REPEAT);
  return false;
}

void lin_repeat_status(DebugContext &c) {
  char b[400];
  bool any = false;
  for (size_t i = 0; i < DebugContext::kRepeatSlots; i++) {
    lin::ScheduledFrame *f = c.rep[i];
    if (f == nullptr || !f->running())
      continue;
    any = true;
    snprintf(b, sizeof(b), LBA_T_LIN_REPEAT_LINE, (unsigned) (i + 1), (unsigned long) f->period_ms(), (unsigned long) f->count(),
             (unsigned long) f->sent(), (unsigned long) f->failed(), f->label().c_str());
    c.console->print(b);
  }
  if (!any)
    c.console->print(LBA_T_LIN_REPEAT_NONE);
}

void lin_repeat_stop(DebugContext &c, const std::vector<std::string> &a) {
  char b[160];
  if (a.size() > 3) {
    c.console->print(LBA_T_LIN_USAGE_REPEAT);
    return;
  }
  if (a.size() == 3 && lower(a[2]) != "all") {
    unsigned long n;
    if (!parse_num(a[2], DebugContext::kRepeatSlots, &n) || n < 1 || c.rep[n - 1] == nullptr || !c.rep[n - 1]->running()) {
      snprintf(b, sizeof(b), LBA_T_LIN_REPEAT_NOT_RUNNING, a[2].c_str());
      c.console->print(b);
      return;
    }
    c.rep[n - 1]->stop();
    snprintf(b, sizeof(b), LBA_T_LIN_REPEAT_STOPPED, (unsigned) n);
    c.console->print(b);
    return;
  }
  unsigned stopped = 0;  // "lin repeat stop" und "... stop all"
  for (size_t i = 0; i < DebugContext::kRepeatSlots; i++)
    if (c.rep[i] != nullptr && c.rep[i]->running()) {
      c.rep[i]->stop();
      stopped++;
    }
  snprintf(b, sizeof(b), LBA_T_LIN_REPEAT_STOPPED_ALL, stopped);
  c.console->print(b);
}

void lin_repeat(DebugContext &c, const std::vector<std::string> &a) {
  if (a.size() >= 2 && lower(a[1]) == "status") {
    lin_repeat_status(c);
    return;
  }
  if (a.size() >= 2 && lower(a[1]) == "stop") {
    lin_repeat_stop(c, a);
    return;
  }
  unsigned long period, count = 0;
  if (a.size() < 3 || !parse_num(a[1], 0xFFFFFFFFul, &period)) {
    c.console->print(LBA_T_LIN_USAGE_REPEAT);
    return;
  }
  if (period < kRepeatMinMs || period > kRepeatMaxMs) {
    c.console->print(LBA_T_LIN_REPEAT_PERIOD);
    return;
  }
  size_t i = 2;
  if (parse_num(a[i], 1000000, &count)) {  // optionale Anzahl, dann folgt der Befehl
    i++;
    if (i >= a.size()) {
      c.console->print(LBA_T_LIN_USAGE_REPEAT);
      return;
    }
  }
  const std::vector<std::string> job_args(a.begin() + i, a.end());
  std::vector<lin::SequenceStep> steps;
  bool rx_only;
  if (!parse_job(c, job_args, &steps, &rx_only))
    return;
  size_t slot = DebugContext::kRepeatSlots;
  for (size_t k = 0; k < DebugContext::kRepeatSlots; k++)
    if (c.rep[k] != nullptr && !c.rep[k]->running()) {
      slot = k;
      break;
    }
  char b[400];
  if (slot == DebugContext::kRepeatSlots) {
    snprintf(b, sizeof(b), c.rep[0] == nullptr ? LBA_T_LIN_REPEAT_UNAVAILABLE : LBA_T_LIN_REPEAT_FULL, (unsigned) DebugContext::kRepeatSlots);
    c.console->print(b);
    return;
  }
  const std::string owners = c.line_owners ? c.line_owners() : std::string();
  if (!rx_only && !owners.empty()) {  // Senden stört aktive Master-Geräte (Lesen nicht)
    snprintf(b, sizeof(b), LBA_T_LIN_DEVICE_WARN, owners.c_str());
    c.console->print(b);
  }
  lin::ScheduledFrame *f = c.rep[slot];
  const unsigned num = static_cast<unsigned>(slot + 1);
  Console *con = c.console;
  lin::LinMaster *master = c.master;
  auto last_err = std::make_shared<int>(0);  // zuletzt gemeldete Fehlerart (0 = OK), nur im Master-Task benutzt
  f->set_label(join_args(job_args, 0));
  f->set_on_result([con, master, num, last_err](const lin::Slot &sl, const lin::Result *res, size_t n, uint32_t number) {  // Master-Task
    int sig = 0;
    for (size_t k = 0; k < n && sig == 0; k++)
      sig = res[k].status == lin::Status::OK ? 0 : static_cast<int>(res[k].status);
    if (n < sl.count && sig == 0)
      sig = -1;
    std::vector<lin::SequenceStep> st(sl.steps, sl.steps + sl.count);
    char h[120];
    if (!master->trace_enabled()) {  // mit "lin trace on" zeigt der Trace jeden Frame
      if (number == 1) {
        snprintf(h, sizeof(h), LBA_T_LIN_REPEAT_FIRST, num);
        con->print(std::string(h) + "\n" + format_lin_steps(st, res, n));
      } else if (sig != 0 && sig != *last_err) {
        snprintf(h, sizeof(h), LBA_T_LIN_REPEAT_ERR, num, (unsigned long) number);
        con->print(std::string(h) + "\n" + format_lin_steps(st, res, n));
      } else if (sig == 0 && *last_err != 0) {
        snprintf(h, sizeof(h), LBA_T_LIN_REPEAT_RECOVERED, num, (unsigned long) number);
        con->print(h);
      }
    }
    *last_err = sig;
  });
  f->set_on_done([con, num](uint32_t sent, uint32_t failed) {  // feste Anzahl erreicht
    char d[120];
    snprintf(d, sizeof(d), LBA_T_LIN_REPEAT_DONE, num, (unsigned long) sent, (unsigned long) failed);
    con->print(d);
  });
  if (!f->start_sequence(steps.data(), steps.size(), static_cast<uint32_t>(period), static_cast<uint32_t>(count))) {
    c.console->print(LBA_T_LIN_USAGE_REPEAT);
    return;
  }
  snprintf(b, sizeof(b), LBA_T_LIN_REPEAT_STARTED, num, (unsigned long) period, (unsigned long) count, f->label().c_str());
  c.console->print(b);
}

// lin stop: beendet den Header-Test (falls vorhanden) und alle Wiederholungen
void lin_stop(DebugContext &c) {
#if CONFIG_LIN_MASTER_BREAK_TESTER
  if (c.hdr)
    c.hdr->stop();
  c.console->print(LBA_T_LIN_HDR_STOPPING);
#endif
  unsigned stopped = 0;
  for (size_t i = 0; i < DebugContext::kRepeatSlots; i++)
    if (c.rep[i] != nullptr && c.rep[i]->running()) {
      c.rep[i]->stop();
      stopped++;
    }
  char b[120];
  if (stopped > 0) {
    snprintf(b, sizeof(b), LBA_T_LIN_REPEAT_STOPPED_ALL, stopped);
    c.console->print(b);
  }
#if !CONFIG_LIN_MASTER_BREAK_TESTER
  if (stopped == 0)
    c.console->print(LBA_T_LIN_REPEAT_NONE);
#endif
}

// lin baud [<rate> [1|2]]  Baudrate/Stoppbits des Masters zur Laufzeit ändern (nur RAM, bis "cfg save").
void lin_baud(DebugContext &c, const std::vector<std::string> &a) {
  const lin::MasterConfig &cfg = c.master->config();
  if (a.size() >= 2) {
    unsigned long rate, stop = cfg.stop_bits;
    if (!parse_num(a[1], 1000000, &rate) || (a.size() > 2 && !parse_num(a[2], 2, &stop)) || a.size() > 3 || stop < 1) {
      c.console->print(LBA_T_LIN_USAGE_BAUD);
      return;
    }
    if (c.master->set_line(static_cast<uint32_t>(rate), static_cast<uint8_t>(stop)) != ESP_OK) {
      c.console->print(LBA_T_LIN_BAUD_RANGE);
      return;
    }
  }
  char b[128];
  snprintf(b, sizeof(b), LBA_T_LIN_BAUD_LINE, (unsigned) cfg.baud, (unsigned) cfg.stop_bits,
           (unsigned) cfg.stop_bits, (unsigned) lin::break_baud(cfg.brk));
  c.console->print(b);
}

void lin_command(DebugContext &c, const std::vector<std::string> &a) {
  if (c.master == nullptr) {
    c.console->print(LBA_T_LIN_ONLY_MASTER);
    return;
  }
  const std::string sub = a.empty() ? "status" : lower(a[0]);
  std::vector<std::string> args = a;
  if (args.empty())
    args.push_back("status");
  // Aktive Master-Geräte: Sie geben die Leitung vor. Ändernde Aufrufe von baud/brk/cs werden abgelehnt (Abfragen ohne Wert gehen weiter).
  const std::string owners = c.line_owners ? c.line_owners() : std::string();
  if (!owners.empty()) {
    char b[300];
    if ((sub == "baud" || sub == "brk" || sub == "cs") && args.size() >= 2) {
      snprintf(b, sizeof(b), LBA_T_LIN_LINE_LOCKED, owners.c_str());
      c.console->print(b);
      return;
    }
    if (sub == "tx" || sub == "txrx" || sub == "txtx" || sub == "hdr") {  // Frames, die ein aktives Gerät stören können
      snprintf(b, sizeof(b), LBA_T_LIN_DEVICE_WARN, owners.c_str());
      c.console->print(b);
    }
  }
  if (sub == "status") {
    lin_status(c);
  } else if (sub == "txrx") {
    lin_txrx(c, args);
  } else if (sub == "txtx") {
    lin_txtx(c, args);
  } else if (sub == "baud") {
    lin_baud(c, args);
  } else if (sub == "trace") {
    bool on;
    if (args.size() < 2 || !parse_onoff(args[1], &on)) {
      c.console->print(LBA_T_LIN_USAGE_TRACE);
      return;
    }
    if (on) {
      Console *con = c.console;
      c.master->set_trace([con](const lin::Request &rq, const lin::Result &r) {
        if (!tl_in_console_cmd)
          con->print(format_lin_result(rq, r));
      });
    } else {
      c.master->set_trace(nullptr);
    }
    c.console->print(std::string("Trace ") + (on ? LBA_T_LIN_TRACE_ON : LBA_T_OFF));
  } else if (sub == "tx") {
    lin_tx(c, args);
  } else if (sub == "rx") {
    lin_rx(c, args);
  } else if (sub == "diag") {
    lin_diag(c, args);
  } else if (sub == "brk") {
    lin_brk(c, args);
  } else if (sub == "echo") {
    bool on;
    if (args.size() < 2 || !parse_onoff(args[1], &on)) {
      c.console->print(LBA_T_LIN_USAGE_ECHO);
      return;
    }
    c.master->config().tx_echo = on;
    c.console->print(std::string(LBA_T_LIN_ECHO_CHECK) + (on ? LBA_T_ON : LBA_T_OFF));
  } else if (sub == "cs") {
    lin::Checksum cs;
    if (args.size() < 2 || !parse_checksum(args[1], &cs) || cs == lin::Checksum::AUTO) {
      c.console->print(LBA_T_LIN_USAGE_CS);
      return;
    }
    c.master->config().default_checksum = cs;
    c.console->print(std::string(LBA_T_LIN_DEFAULT_CS) + lin::checksum_name(cs));
#if CONFIG_LIN_MASTER_BREAK_TESTER
  } else if (sub == "hdr") {
    lin_hdr(c, args);
#endif
  } else if (sub == "repeat") {
    lin_repeat(c, args);
  } else if (sub == "stop") {
    lin_stop(c);
  } else {
    c.console->print(LBA_T_LIN_UNKNOWN_CMD
#if CONFIG_LIN_MASTER_BREAK_TESTER
                     " hdr"
#endif
                     " stop"
    );
  }
  if (c.master_changed && (sub == "brk" || sub == "echo" || sub == "cs" || sub == "baud"))
    c.master_changed();
}

int parse_level(const std::string &s) {
  const std::string l = lower(s);
  if (l == "none") return 0;
  if (l == "error") return 1;
  if (l == "warn") return 2;
  if (l == "info") return 3;
  if (l == "debug") return 4;
  if (l == "verbose") return 5;
  return -1;
}

// Kurznamen für Tags: lin = LIN-Kern, truma = Truma-Anwendungsschicht, all/* = alle
std::string resolve_log_tag(const std::string &t) {
  const std::string l = lower(t);
  if (l == "lin") return "truma_inetbox.LinBusListener";
  if (l == "truma") return "truma_inetbox.TrumaiNetBoxApp";
  if (l == "all" || l == "*") return "";
  return t;
}


// ---- pin: freie GPIO-Pins ändern (pin_control.h) ----
std::string pin_fail(const PinControl &pc, int pin, PinResult r) {
  char b[200];
  switch (r) {
    case PinResult::NOT_AVAILABLE: snprintf(b, sizeof(b), LBA_T_PIN_NOT_AVAILABLE, pin); break;
    case PinResult::PROTECTED: {
      std::string name;
      pc.check(pin, &name);
      snprintf(b, sizeof(b), LBA_T_PIN_PROTECTED, pin, name.c_str());
      break;
    }
    case PinResult::NOT_SUPPORTED: snprintf(b, sizeof(b), LBA_T_PIN_NOT_SUPPORTED, pin); break;
    default: snprintf(b, sizeof(b), LBA_T_PIN_HW_ERROR, pin); break;
  }
  return b;
}

std::string pin_line(PinControl &pc, int pin) {
  PinInfo i;
  const PinResult r = pc.status(pin, &i);
  if (r != PinResult::OK)
    return pin_fail(pc, pin, r);
  const char *mode = i.mode == PinMode::INPUT ? LBA_T_PIN_MODE_IN : (i.mode == PinMode::OUTPUT ? LBA_T_PIN_MODE_OUT : LBA_T_PIN_MODE_UNCHANGED);
  const char *pull = "";  // nur bei Eingängen bekannt
  if (i.pull_known)
    pull = i.pull == PinPull::UP ? LBA_T_PIN_PULL_UP : (i.pull == PinPull::DOWN ? LBA_T_PIN_PULL_DOWN : LBA_T_PIN_PULL_NONE);
  char b[160];
  snprintf(b, sizeof(b), LBA_T_PIN_LINE, pin, mode, i.level ? 1 : 0, pull);
  return b;
}

bool parse_pin(const std::string &s, int *pin) {
  if (s.empty() || s.size() > 2)
    return false;
  int v = 0;
  for (char ch : s) {
    if (ch < '0' || ch > '9')
      return false;
    v = v * 10 + (ch - '0');
  }
  *pin = v;
  return true;
}

void pin_command(DebugContext &c, const std::vector<std::string> &a) {
  PinControl &pc = *c.pins;
  int pin = 0;
  if (a.empty() || (a.size() == 1 && lower(a[0]) == "list")) {
    std::string out;
    for (int p : pc.usable_pins())
      out += (out.empty() ? "" : "\n") + pin_line(pc, p);
    c.console->print(out + "\n" + LBA_T_PIN_LIST_FOOT);
  } else if (a.size() == 1 && parse_pin(a[0], &pin)) {
    c.console->print(pin_line(pc, pin));
  } else if (a.size() == 2 && parse_pin(a[0], &pin)) {
    const std::string act = lower(a[1]);
    PinResult r;
    if (act == "out") r = pc.to_output(pin);
    else if (act == "in") r = pc.to_input(pin);
    else if (act == "high") r = pc.set_high(pin);
    else if (act == "low") r = pc.set_low(pin);
    else if (act == "pulldown") r = pc.set_low_pulldown(pin);
    else {
      c.console->print(LBA_T_PIN_USAGE);
      return;
    }
    c.console->print(r == PinResult::OK ? pin_line(pc, pin) + LBA_T_PIN_NOT_SAVED : pin_fail(pc, pin, r));
  } else {
    c.console->print(LBA_T_PIN_USAGE);
  }
}

}  // namespace

void register_debug_commands(DebugContext &ctx) {
  DebugContext *c = &ctx;
  Console &con = *ctx.console;

  con.add("status", LBA_T_ST_HELP, [c](const std::vector<std::string> &) {
    char b[255];  // längster Text: Safe-Mode-Zeile auf Deutsch (rund 185 Byte)
    // Messwerte für Entwickler (Heap, Task-Stacks, MQTT-Outbox) erscheinen erst bei Log-Stufe debug oder höher; Info zeigt, was ein Nutzer braucht.
    const bool dbg = c->ops.get_log_level && c->ops.get_log_level() >= 4;
    snprintf(b, sizeof(b), LBA_T_ST_LINE1, role_name(c->requested), role_name(c->active),
             c->ops.uptime_s ? (unsigned) c->ops.uptime_s() : 0u);
    std::string out = b;
    if (dbg && (c->ops.free_heap || c->ops.min_free_heap || c->ops.largest_free_block)) {
      out += "\nHeap:";
      const char *sep = "";
      if (c->ops.free_heap) {
        snprintf(b, sizeof(b), LBA_T_ST_HEAP_FREE, (unsigned) c->ops.free_heap());
        out += b;
        sep = ",";
      }
      if (c->ops.min_free_heap) {
        snprintf(b, sizeof(b), LBA_T_ST_HEAP_MIN, (unsigned) c->ops.min_free_heap());
        out += sep;
        out += b;
        sep = ",";
      }
      if (c->ops.largest_free_block) {
        snprintf(b, sizeof(b), LBA_T_ST_HEAP_BLOCK, sep, (unsigned) c->ops.largest_free_block());
        out += b;
      }
    }
    if (c->ops.firmware_info)
      out += "\nFirmware: " + c->ops.firmware_info();
    out += std::string("\n") + kAuthorLine;  // immer, unabhängig von den optionalen Angaben, direkt unter der Versionszeile (Urheber- und Herkunftsangabe)
    if (c->ops.reset_reason)
      out += LBA_T_ST_LAST_RESTART + c->ops.reset_reason();
    NetStatus ns;
    if (c->ops.net_status && c->ops.net_status(&ns))
      out += "\n" + format_net_status(ns);
    if (c->ops.bt_status) {  // Bluetooth (läuft der Stack, welche Geräte sind aktiv)
      const std::string bt = c->ops.bt_status();
      if (!bt.empty())
        out += "\n" + bt;
    }
    if (c->ops.get_log_level)
      out += "\n" + format_log_status(c->ops.get_log_level(), c->max_log_level, c->default_log_level, c->ops.saved_log_level ? c->ops.saved_log_level() : -1);
    if (c->safe_mode) {
      snprintf(b, sizeof(b), LBA_T_ST_SAFE_MODE, c->safe_mode_starts);
      out += b;
    }
    if (c->ops.config_dirty && c->ops.config_dirty())
      out += LBA_T_ST_CFG_DIRTY;
    if (dbg && c->ops.task_stacks)
      out += "\n" + format_task_stacks(c->ops.task_stacks());
    if (dbg && c->ops.debug_info) {
      const std::string extra = c->ops.debug_info();
      if (!extra.empty())
        out += "\n" + extra;
    }
    c->console->print(out);
  });

  con.add("role", LBA_T_ROLE_HELP, [c](const std::vector<std::string> &a) {
    if (a.empty()) {
      c->console->print(std::string(LBA_T_ROLE_REQUESTED) + role_name(c->requested) + LBA_T_ROLE_ACTIVE + role_name(c->active) +
                        (c->requested != c->active ? LBA_T_ROLE_MISMATCH : ""));
      return;
    }
    LinRole r = c->requested;  // nur nach erfolgreichem role_parse benutzt; die Vorbelegung vermeidet maybe-uninitialized unter -Os
    if (a.size() != 2 || lower(a[0]) != "set" || !role_parse(a[1], &r)) {
      c->console->print(LBA_T_ROLE_USAGE);
      return;
    }
    if (!c->ops.store_role || !c->ops.store_role(r)) {
      c->console->print(LBA_T_ROLE_SAVE_FAILED);
      return;
    }
    c->requested = r;
    c->console->print(std::string(LBA_T_ROLE_SAVED_A) + role_name(r) + LBA_T_ROLE_SAVED_B);
  });

  con.add("reboot", LBA_T_REBOOT_HELP, [c](const std::vector<std::string> &) {
    c->console->print(LBA_T_REBOOT_MSG);
    if (c->ops.reboot)
      c->ops.reboot();
  });

  if (c->ops.ota_status && c->ops.ota_start && c->ops.ota_cancel) {
    con.add("ota", LBA_T_OTA_HELP, [c](const std::vector<std::string> &a) {
      if (a.empty()) {
        c->console->print(c->ops.ota_status());
      } else if (a.size() == 1 && lower(a[0]) == "start") {
        c->console->print(ota_trigger_text(c->ops.ota_start()));
      } else if (a.size() == 1 && lower(a[0]) == "cancel") {
        c->console->print(ota_cancel_text(c->ops.ota_cancel()));
      } else {
        c->console->print(LBA_T_OTA_USAGE);
      }
    });
  }

  if (c->pins != nullptr)
    con.add("pin", LBA_T_PIN_HELP, [c](const std::vector<std::string> &a) { pin_command(*c, a); });

  con.add("factory-reset", LBA_T_FR_HELP,
          [c](const std::vector<std::string> &a) {
    if (a.size() != 1 || lower(a[0]) != "confirm") {
      c->console->print(LBA_T_FR_WARN);
      c->console->print(LBA_T_FR_TO_EXECUTE);
      return;
    }
    if (!c->ops.factory_reset || !c->ops.factory_reset()) {
      c->console->print(LBA_T_FR_FAILED);
      return;
    }
    c->console->print(LBA_T_FR_DONE);
    if (c->ops.reboot)
      c->ops.reboot();
  });

  con.add("log", "log on|off | log level none|error|warn|info|debug|verbose [lin|truma|all|<tag>] | log level save [off]", [c](const std::vector<std::string> &a) {
    if ((a.size() == 2 || (a.size() == 3 && lower(a[2]) == "off")) && lower(a[0]) == "level" && lower(a[1]) == "save") {
      // gesichert wird der aktuelle Gesamt-Level (nicht die Einstellung einzelner Tags); er gilt nach jedem Softwareneustart (auch Absturz), nicht nach dem Ausschalten
      if (!c->ops.save_log_level || !c->ops.get_log_level) {
        c->console->print(LBA_T_LOG_USAGE);
      } else if (a.size() == 3) {
        c->ops.save_log_level(-1);
        c->console->print(LBA_T_LOG_SAVE_OFF);
      } else {
        const int lvl = c->ops.get_log_level();
        c->ops.save_log_level(lvl);
        c->console->print(std::string(LBA_T_LOG_SAVED) + log_level_name(lvl) + LBA_T_LOG_SAVED_NOTE);
      }
    } else if (a.size() == 1 && (lower(a[0]) == "on" || lower(a[0]) == "off")) {
      const bool on = lower(a[0]) == "on";
      if (c->ops.set_log_level)
        c->ops.set_log_level(on ? c->default_log_level : 0, "");
      c->console->print(on ? LBA_T_LOG_ON : LBA_T_LOG_OFF);
    } else if ((a.size() == 2 || a.size() == 3) && lower(a[0]) == "level" && parse_level(a[1]) >= 0) {
      const int lvl = parse_level(a[1]);
      const std::string tag = a.size() == 3 ? resolve_log_tag(a[2]) : "";
      if (c->ops.set_log_level)
        c->ops.set_log_level(lvl, tag);
      c->console->print(LBA_T_LOG_LEVEL + lower(a[1]) + (tag.empty() ? std::string(LBA_T_LOG_ALL) : " (" + tag + ")"));
      // VERBOSE-Meldungen des LIN-Kerns gibt es nur, wenn sie einkompiliert sind (Observer-Frames sind davon unabhängig)
      if (lvl >= 5 && c->core_compile_level < 6 && (tag.empty() || tag == "truma_inetbox.LinBusListener"))
        c->console->print(LBA_T_LOG_CORE_NOTE);
    } else {
      c->console->print(LBA_T_LOG_USAGE);
    }
  });

  con.add("lin", LBA_T_LIN_HELP, [c](const std::vector<std::string> &a) { lin_command(*c, a); });
}

}  // namespace lin_bus_adapter
