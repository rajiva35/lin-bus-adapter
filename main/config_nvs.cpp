// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "config_nvs.h"

#include <vector>

#include "esp_log.h"
#include "nvs.h"
#include "lba_text.h"

namespace lin_bus_adapter {

static const char *const TAG = "lba_cfg";
static const char *const NS = "lba_cfg";

bool NvsConfigStore::read(const std::string &key, std::string *value) {
  nvs_handle_t h;
  if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK)
    return false;  // Namespace existiert noch nicht: nichts gespeichert
  size_t len = 0;
  bool ok = false;
  if (nvs_get_str(h, key.c_str(), nullptr, &len) == ESP_OK && len > 0 && len <= 256) {
    std::vector<char> buf(len);
    if (nvs_get_str(h, key.c_str(), buf.data(), &len) == ESP_OK) {
      value->assign(buf.data());
      ok = true;
    }
  }
  nvs_close(h);
  return ok;
}

bool NvsConfigStore::write(const std::string &key, const std::string &value) {
  nvs_handle_t h;
  if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK)
    return false;
  esp_err_t err = nvs_set_str(h, key.c_str(), value.c_str());
  if (err == ESP_OK)
    err = nvs_commit(h);
  nvs_close(h);
  if (err != ESP_OK)
    ESP_LOGW(TAG, LBA_T_NVS_WRITE_FAILED, key.c_str(), (int) err);
  return err == ESP_OK;
}

bool NvsConfigStore::remove(const std::string &key) {
  nvs_handle_t h;
  if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK)
    return false;
  esp_err_t err = nvs_erase_key(h, key.c_str());
  if (err == ESP_ERR_NVS_NOT_FOUND)
    err = ESP_OK;
  if (err == ESP_OK)
    err = nvs_commit(h);
  nvs_close(h);
  return err == ESP_OK;
}

}  // namespace lin_bus_adapter
