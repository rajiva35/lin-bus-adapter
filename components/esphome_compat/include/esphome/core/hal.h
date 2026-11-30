// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Zeit- und GPIO-Grundfunktionen im ESPHome-Stil (micros/millis wie in ESPHome: 32 Bit, überlaufend).
#include <cstdint>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace esphome {

inline uint32_t micros() { return static_cast<uint32_t>(esp_timer_get_time()); }
inline uint32_t millis() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }
inline void yield() { taskYIELD(); }

class GPIOPin {
 public:
  virtual ~GPIOPin() = default;
  virtual void setup() = 0;
  virtual bool digital_read() = 0;
  virtual void digital_write(bool value) = 0;
  virtual int get_pin() const = 0;
};

class InternalGPIOPin : public GPIOPin {
 public:
  virtual bool is_inverted() const = 0;
};

// Einfacher GPIO auf Basis des ESP-IDF GPIO-Treibers (Implementierung in src/gpio_pin.cpp).
class EspGpioPin : public InternalGPIOPin {
 public:
  enum Mode { INPUT_PULLUP, INPUT_FLOATING, OUTPUT, INPUT_PULLDOWN };
  EspGpioPin(int pin, Mode mode, bool inverted = false) : pin_(pin), mode_(mode), inverted_(inverted) {}
  void setup() override;
  bool digital_read() override;
  void digital_write(bool value) override;
  int get_pin() const override { return pin_; }
  bool is_inverted() const override { return inverted_; }

 protected:
  int pin_;
  Mode mode_;
  bool inverted_;
};

}  // namespace esphome
