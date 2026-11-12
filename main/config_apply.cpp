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

// Alles außer Baudrate/Stoppbits.
void apply_common(const Config &cfg, lin::MasterConfig &mc) {
  mc.default_checksum = parse_checksum(cfg.get("master.checksum"));
  mc.brk.break_bits = static_cast<float>(cfg.get_float("master.brk_bits"));
  mc.brk.delimiter_extra_us = static_cast<uint32_t>(cfg.get_int("master.delim"));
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
  apply_common(cfg, mc);
}

esp_err_t apply_master_live(const Config &cfg, lin::LinMaster &master) {
  apply_common(cfg, master.config());
  const uint32_t baud = static_cast<uint32_t>(cfg.get_int("master.baud"));
  const uint8_t stop = static_cast<uint8_t>(cfg.get_int("master.stop"));
  if (baud == master.config().baud && stop == master.config().stop_bits)
    return ESP_OK;
  return master.set_line(baud, stop);
}

void capture_master_config(Config &cfg, const lin::MasterConfig &mc) {
  std::string err;
  cfg.set("master.baud", std::to_string(mc.baud), &err);
  cfg.set("master.stop", std::to_string(mc.stop_bits), &err);
  cfg.set("master.checksum", lin::checksum_name(mc.default_checksum), &err);
  cfg.set("master.brk_bits", num(mc.brk.break_bits), &err);
  cfg.set("master.delim", std::to_string(mc.brk.delimiter_extra_us), &err);
  cfg.set("master.echo", mc.tx_echo ? "1" : "0", &err);
  cfg.set("master.resp", num(mc.response_factor), &err);
  cfg.set("master.gap_ms", std::to_string(mc.frame_gap_ms), &err);
}

}  // namespace lin_bus_adapter
