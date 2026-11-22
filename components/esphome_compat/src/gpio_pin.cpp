#include "esphome/core/hal.h"
#include "driver/gpio.h"

namespace esphome {

void EspGpioPin::setup() {
  gpio_config_t cfg = {};
  cfg.pin_bit_mask = 1ULL << this->pin_;
  cfg.mode = this->mode_ == OUTPUT ? GPIO_MODE_OUTPUT : GPIO_MODE_INPUT;
  cfg.pull_up_en = this->mode_ == INPUT_PULLUP ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE;
  cfg.pull_down_en = this->mode_ == INPUT_PULLDOWN ? GPIO_PULLDOWN_ENABLE : GPIO_PULLDOWN_DISABLE;
  cfg.intr_type = GPIO_INTR_DISABLE;
  gpio_config(&cfg);
}

bool EspGpioPin::digital_read() { return (gpio_get_level(static_cast<gpio_num_t>(this->pin_)) != 0) != this->inverted_; }

void EspGpioPin::digital_write(bool value) {
  gpio_set_level(static_cast<gpio_num_t>(this->pin_), (value != this->inverted_) ? 1 : 0);
}

}  // namespace esphome
