// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "role.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include "nvs.h"
#include "lba_text.h"

namespace lin_bus_adapter {

static const char *const TAG = "lba_role";
static const char *const NS = "lba_role";
static const char *const KEY = "role";

LinRole role_load(LinRole default_role) {
  nvs_handle_t h;
  if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK)
    return default_role;
  uint8_t v = static_cast<uint8_t>(default_role);
  const esp_err_t err = nvs_get_u8(h, KEY, &v);
  nvs_close(h);
  if (err != ESP_OK || v > 1)
    return default_role;
  return static_cast<LinRole>(v);
}

bool role_store(LinRole r) {
  nvs_handle_t h;
  if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK)
    return false;
  esp_err_t err = nvs_set_u8(h, KEY, static_cast<uint8_t>(r));
  if (err == ESP_OK)
    err = nvs_commit(h);
  nvs_close(h);
  if (err != ESP_OK)
    ESP_LOGW(TAG, LBA_T_ROLE_SAVE_FAILED);
  return err == ESP_OK;
}

void role_pin_release(int pin) {
  gpio_config_t c = {};
  c.pin_bit_mask = 1ULL << pin;
  c.mode = GPIO_MODE_INPUT;
  c.pull_up_en = GPIO_PULLUP_DISABLE;
  c.pull_down_en = GPIO_PULLDOWN_DISABLE;
  c.intr_type = GPIO_INTR_DISABLE;
  gpio_config(&c);
}

void role_pin_master(int pin) {
  gpio_set_level(static_cast<gpio_num_t>(pin), 1);  // Pegel vor der Umschaltung auf Ausgang setzen (kein Glitch)
  gpio_set_direction(static_cast<gpio_num_t>(pin), GPIO_MODE_OUTPUT);
  gpio_set_level(static_cast<gpio_num_t>(pin), 1);
}

}  // namespace lin_bus_adapter
