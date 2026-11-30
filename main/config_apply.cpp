// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "config_apply.h"

#include <cstdio>

namespace lin_bus_adapter {

namespace {

lin::Checksum parse_checksum(const std::string &s) {
  if (s == "classic")
    return lin::Checksum::CLASSIC;
  if (s == "enhanced-np")
    return lin::Checksum::ENHANCED_NP;
  return lin::Checksum::ENHANCED;
}

// Prüfsumme, Break, Delimiter (gehören zur Leitung; Baudrate/Stoppbits setzt der Aufrufer).
void apply_line_extras(const Config &cfg, lin::MasterConfig &mc) {
  mc.default_checksum = parse_checksum(cfg.get("master.checksum"));
  mc.brk.break_bits = static_cast<float>(cfg.get_float("master.brk_bits"));
  mc.brk.delimiter_extra_us = static_cast<uint32_t>(cfg.get_int("master.delim"));
}

// Echo, Antwortfaktor, Frame-Abstand: Hardware/Timing des Adapters, keine Geräteeigenschaft (gelten auch bei aktiven Master-Geräten).
void apply_timing(const Config &cfg, lin::MasterConfig &mc) {
  mc.tx_echo = cfg.get_bool("master.echo");
  mc.response_factor = static_cast<float>(cfg.get_float("master.resp"));
  mc.frame_gap_ms = static_cast<uint32_t>(cfg.get_int("master.gap_ms"));
}

std::string num(double v) {
  char b[32];
  snprintf(b, sizeof(b), "%g", v);
  return b;
}

}  // namespace

void apply_master_config(const Config &cfg, lin::MasterConfig &mc) {
  mc.baud = static_cast<uint32_t>(cfg.get_int("master.baud"));
  mc.stop_bits = static_cast<uint8_t>(cfg.get_int("master.stop"));
  mc.brk.baud = mc.baud;
  mc.brk.stop_bits = mc.stop_bits;
  apply_line_extras(cfg, mc);
  apply_timing(cfg, mc);
}

esp_err_t apply_master_live(const Config &cfg, lin::LinMaster &master, bool line_locked) {
  apply_timing(cfg, master.config());
  if (line_locked)
    return ESP_OK;  // aktive Master-Geräte geben die Leitung vor: master.baud/stop/checksum/brk_bits/delim bleiben gespeichert, wirken aber nicht
  apply_line_extras(cfg, master.config());
  const uint32_t baud = static_cast<uint32_t>(cfg.get_int("master.baud"));
  const uint8_t stop = static_cast<uint8_t>(cfg.get_int("master.stop"));
  if (baud == master.config().baud && stop == master.config().stop_bits)
    return ESP_OK;
  return master.set_line(baud, stop);
}

void capture_master_config(Config &cfg, const lin::MasterConfig &mc, bool line_locked) {
  std::string err;
  if (!line_locked) {  // sonst stünden die Werte der Geräte in master.* und würden mit "cfg save" zur Debugger-Einstellung
    cfg.set("master.baud", std::to_string(mc.baud), &err);
    cfg.set("master.stop", std::to_string(mc.stop_bits), &err);
    cfg.set("master.checksum", lin::checksum_name(mc.default_checksum), &err);
    cfg.set("master.brk_bits", num(mc.brk.break_bits), &err);
    cfg.set("master.delim", std::to_string(mc.brk.delimiter_extra_us), &err);
  }
  cfg.set("master.echo", mc.tx_echo ? "1" : "0", &err);
  cfg.set("master.resp", num(mc.response_factor), &err);
  cfg.set("master.gap_ms", std::to_string(mc.frame_gap_ms), &err);
}

}  // namespace lin_bus_adapter
