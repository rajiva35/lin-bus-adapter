// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "discovery_memory_nvs.h"

#include "nvs.h"

namespace lin_bus_adapter {

static const char *const NS = "lba_disc";
static const char *const KEY = "topics";

bool NvsDiscoveryStore::load(std::vector<uint8_t> *blob) {
  nvs_handle_t h;
  if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK)
    return false;
  size_t len = 0;
  bool ok = nvs_get_blob(h, KEY, nullptr, &len) == ESP_OK && len > 0 && len <= 4 + 4 * DiscoveryMemory::kMaxTopics;
  if (ok) {
    blob->resize(len);
    ok = nvs_get_blob(h, KEY, blob->data(), &len) == ESP_OK;
  }
  nvs_close(h);
  return ok;
}

bool NvsDiscoveryStore::save(const std::vector<uint8_t> &blob) {
  nvs_handle_t h;
  if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK)
    return false;
  static const uint8_t kNone = 0;
  esp_err_t err = nvs_set_blob(h, KEY, blob.empty() ? &kNone : blob.data(), blob.empty() ? 1 : blob.size());
  if (err == ESP_OK)
    err = nvs_commit(h);
  nvs_close(h);
  return err == ESP_OK;
}

}  // namespace lin_bus_adapter
