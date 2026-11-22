#include "boot_store_nvs.h"

#include "esp_log.h"
#include "nvs.h"
#include "lba_text.h"

namespace lin_bus_adapter {

static const char *const TAG = "lba_boot";
static const char *const NS = "lba_boot";
static const char *const KEY = "cnt";

bool NvsBootStore::read_count(uint8_t *count) {
  nvs_handle_t h;
  if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK)
    return false;  // Namespace existiert noch nicht: es gab noch keinen Fehlstart
  const esp_err_t err = nvs_get_u8(h, KEY, count);
  nvs_close(h);
  return err == ESP_OK;
}

bool NvsBootStore::write_count(uint8_t count) {
  nvs_handle_t h;
  if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK)
    return false;
  esp_err_t err = nvs_set_u8(h, KEY, count);
  if (err == ESP_OK)
    err = nvs_commit(h);
  nvs_close(h);
  if (err != ESP_OK)
    ESP_LOGW(TAG, LBA_T_BOOT_WRITE_FAILED, (int) err);
  return err == ESP_OK;
}

}  // namespace lin_bus_adapter
