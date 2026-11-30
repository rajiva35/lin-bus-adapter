// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "pin_hw.h"

#include "driver/gpio.h"
#include "esp_err.h"

namespace lin_bus_adapter {

namespace {

bool configure(int pin, gpio_mode_t mode, PinPull pull) {
  gpio_config_t c = {};
  c.pin_bit_mask = 1ULL << pin;
  c.mode = mode;
  c.pull_up_en = pull == PinPull::UP ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE;
  c.pull_down_en = pull == PinPull::DOWN ? GPIO_PULLDOWN_ENABLE : GPIO_PULLDOWN_DISABLE;
  c.intr_type = GPIO_INTR_DISABLE;
  return gpio_config(&c) == ESP_OK;
}

}  // namespace

PinHw make_gpio_pin_hw() {
  PinHw hw;
  hw.to_output = [](int pin, bool level) {
    gpio_set_level(static_cast<gpio_num_t>(pin), level ? 1 : 0);  // Pegel vor der Umschaltung setzen: kein Glitch
    // INPUT_OUTPUT statt OUTPUT: der Pegel am Pin bleibt lesbar (zeigt z. B. einen Kurzschluss)
    return configure(pin, GPIO_MODE_INPUT_OUTPUT, PinPull::NONE);
  };
  hw.to_input = [](int pin, PinPull pull) { return configure(pin, GPIO_MODE_INPUT, pull); };
  hw.set_level = [](int pin, bool level) { return gpio_set_level(static_cast<gpio_num_t>(pin), level ? 1 : 0) == ESP_OK; };
  // Richtung auf Ein-/Ausgang: der Ausgang bleibt aktiv und behält seinen Pegel, der Pegel am Pin wird lesbar
  hw.enable_readback = [](int pin) { return gpio_set_direction(static_cast<gpio_num_t>(pin), GPIO_MODE_INPUT_OUTPUT) == ESP_OK; };
  hw.read_level = [](int pin) { return gpio_get_level(static_cast<gpio_num_t>(pin)); };
  return hw;
}

}  // namespace lin_bus_adapter
