/**
 * AirGradient OneOpenAir — LED bar levels
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "ooa_led_levels.h"

#include "air_quality.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace led_levels {
namespace {

constexpr int CO2_LEVEL_LIMITS[] = {600, 800, 1000, 1250, 1500, 1750, 2000, 3000};
constexpr float PM25_LEVEL_LIMITS[] = {5, 9, 20, 35.4f, 45, 55.4f, 100, 125.4f, 225.4f};
constexpr int MAX_PERCENT = 100;
constexpr int CO2_TOP_LEVEL = 9;
constexpr int PM25_TOP_LEVEL = 10;

// Lights count pixels from the last one down.
void fill_from_end(Frame &frame, int count, Rgb color) {
  const int lit = std::min(count, static_cast<int>(PIXEL_COUNT));
  for (int i = 0; i < lit; ++i) {
    frame[PIXEL_COUNT - 1 - static_cast<size_t>(i)] = color;
  }
}

// Top level: purple and red in turn from the last pixel down, as on ONE Gen 9.
void fill_top_level(Frame &frame) {
  const Rgb purple = air_quality::category_to_rgb(air_quality::UsAqiCategory::VeryUnhealthy);
  const Rgb red = air_quality::category_to_rgb(air_quality::UsAqiCategory::Unhealthy);
  for (int i = 0; i < MAX_LEVEL_PIXELS; ++i) {
    frame[PIXEL_COUNT - 1 - static_cast<size_t>(i)] = i % 2 == 0 ? purple : red;
  }
}

} // namespace

int co2_level(int ppm) {
  if (!CO2Data{ppm}.is_valid()) {
    return 0;
  }
  const auto *limit =
      std::lower_bound(std::begin(CO2_LEVEL_LIMITS), std::end(CO2_LEVEL_LIMITS), ppm);
  return static_cast<int>(limit - std::begin(CO2_LEVEL_LIMITS)) + 1;
}

int pm25_level(float ugm3) {
  if (std::isnan(ugm3) || ugm3 < 0.0f) {
    return 0;
  }
  const auto *limit =
      std::lower_bound(std::begin(PM25_LEVEL_LIMITS), std::end(PM25_LEVEL_LIMITS), ugm3);
  return static_cast<int>(limit - std::begin(PM25_LEVEL_LIMITS)) + 1;
}

Frame frame(LedMode mode, const Measures &readings) {
  Frame frame{};
  switch (mode) {
  case LedMode::Co2:
    if (readings.co2.is_valid()) {
      const int ppm = readings.co2.co2;
      if (co2_level(ppm) >= CO2_TOP_LEVEL) {
        fill_top_level(frame);
      } else {
        fill_from_end(frame, co2_level(ppm),
                      air_quality::category_to_rgb(air_quality::co2_to_category(ppm)));
      }
    }
    break;
  case LedMode::Pm:
    if (readings.pm_a.is_pm_25_valid()) {
      const float pm25 = readings.pm_a.pm_25;
      const auto category = air_quality::us_aqi_to_category(air_quality::pm25_to_us_aqi(pm25));
      if (pm25_level(pm25) >= PM25_TOP_LEVEL) {
        fill_top_level(frame);
      } else {
        fill_from_end(frame, std::min(pm25_level(pm25), MAX_LEVEL_PIXELS),
                      air_quality::category_to_rgb(category));
      }
    }
    break;
  case LedMode::Iaqs: {
    const int subs[] = {
        readings.pm_a.is_pm_25_valid() ? air_quality::pm25_to_goiaqs(readings.pm_a.pm_25)
                                       : air_quality::INVALID_GOIAQS,
        readings.co2.is_valid() ? air_quality::co2_to_goiaqs(readings.co2.co2)
                                : air_quality::INVALID_GOIAQS,
    };
    const int score = air_quality::goiaqs_score(subs, std::size(subs));
    if (score != air_quality::INVALID_GOIAQS) {
      fill_from_end(frame, static_cast<int>(PIXEL_COUNT) - score,
                    air_quality::category_to_rgb(air_quality::goiaqs_to_category(score)));
    }
    break;
  }
  case LedMode::Off:
    break;
  }
  return frame;
}

Frame scaled(const Frame &frame, int percent) {
  const int p = std::clamp(percent, 0, MAX_PERCENT);
  Frame out{};
  for (size_t i = 0; i < PIXEL_COUNT; ++i) {
    out[i] = {static_cast<uint8_t>(frame[i].r * p / MAX_PERCENT),
              static_cast<uint8_t>(frame[i].g * p / MAX_PERCENT),
              static_cast<uint8_t>(frame[i].b * p / MAX_PERCENT)};
  }
  return out;
}

} // namespace led_levels
