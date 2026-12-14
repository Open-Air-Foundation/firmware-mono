/**
 * AirGradient OneOpenAir — LED bar test double
 *
 * Records fill and show requests and can simulate initialization and write failures.
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef OOA_RECORDING_LED_BAR_H
#define OOA_RECORDING_LED_BAR_H

#include <vector>

#include "led/ooa_led_hal.h"

class RecordingLedBar final : public LedBar {
public:
  bool init() override { return init_ok; }
  bool fill(Rgb color) override {
    last = color;
    return ++writes != fail_on_write;
  }
  bool show(const Rgb *colors, size_t count) override {
    pixels.assign(colors, colors + count);
    return ++writes != fail_on_write;
  }

  Rgb last{};
  std::vector<Rgb> pixels; // the last show() request
  bool init_ok = true;
  unsigned writes = 0;
  unsigned fail_on_write = 0;
};

#endif // OOA_RECORDING_LED_BAR_H
