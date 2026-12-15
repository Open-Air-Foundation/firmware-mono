/**
 * AirGradient OneOpenAir — LED bar level tests
 *
 * Verifies the levels, colors and pixel counts of each LED mode.
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include <catch2/catch_test_macros.hpp>

#include "air_quality.h"
#include "led/ooa_led_levels.h"

namespace {

bool same(Rgb a, Rgb b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

// Pixels lit, all from the last one down in one color.
int lit_from_end(const led_levels::Frame &frame, Rgb color) {
  int lit = 0;
  for (size_t i = frame.size(); i-- > 0;) {
    if (same(frame[i], Rgb{})) {
      break;
    }
    CHECK(same(frame[i], color));
    ++lit;
  }
  for (size_t i = 0; i + static_cast<size_t>(lit) < frame.size(); ++i) {
    CHECK(same(frame[i], Rgb{}));
  }
  return lit;
}

Measures with_co2(int ppm) {
  Measures m{};
  m.co2 = CO2Data{ppm};
  return m;
}

Measures with_pm25(float ugm3) {
  Measures m{};
  m.pm_a.pm_25 = ugm3;
  return m;
}

// Top level: nine pixels from the last one down, purple and red in turn.
void check_top_level(const led_levels::Frame &frame) {
  const Rgb purple = air_quality::category_to_rgb(air_quality::UsAqiCategory::VeryUnhealthy);
  const Rgb red = air_quality::category_to_rgb(air_quality::UsAqiCategory::Unhealthy);
  for (size_t i = 0; i < frame.size(); ++i) {
    const size_t from_end = frame.size() - 1 - i;
    const Rgb want = from_end >= 9 ? Rgb{} : (from_end % 2 == 0 ? purple : red);
    CHECK(same(frame[i], want));
  }
}

} // namespace

TEST_CASE("LED levels follow the LED bar scale", "[oneopenair][led_levels]") {
  struct Co2Case {
    int ppm;
    int level;
  };
  const Co2Case co2[] = {{400, 1},  {600, 1},  {601, 2},  {1000, 3}, {1250, 4},
                         {2000, 7}, {3000, 8}, {3001, 9}, {-1, 0}};
  for (const auto &c : co2) {
    CAPTURE(c.ppm);
    CHECK(led_levels::co2_level(c.ppm) == c.level);
  }
  struct PmCase {
    float ugm3;
    int level;
  };
  const PmCase pm[] = {{0, 1},   {5, 1},      {5.1f, 2}, {35.4f, 4}, {35.5f, 5},
                       {100, 7}, {225.4f, 9}, {300, 10}, {-1, 0}};
  for (const auto &c : pm) {
    CAPTURE(c.ugm3);
    CHECK(led_levels::pm25_level(c.ugm3) == c.level);
  }
}

TEST_CASE("CO2 mode lights one pixel per level in the category color", "[oneopenair][led_levels]") {
  const auto frame = led_levels::frame(LedMode::Co2, with_co2(1100));
  CHECK(lit_from_end(frame, air_quality::category_to_rgb(air_quality::Co2Category::NotIdeal)) == 4);
  // Above the last limit nine pixels light purple and red in turn.
  check_top_level(led_levels::frame(LedMode::Co2, with_co2(4000)));
}

TEST_CASE("PM2.5 mode lights one pixel per level in the US AQI category color",
          "[oneopenair][led_levels]") {
  const auto frame = led_levels::frame(LedMode::Pm, with_pm25(12.0f));
  CHECK(lit_from_end(frame, air_quality::category_to_rgb(air_quality::UsAqiCategory::Moderate)) ==
        3);
  const auto very_unhealthy = led_levels::frame(LedMode::Pm, with_pm25(200.0f));
  CHECK(lit_from_end(very_unhealthy, air_quality::category_to_rgb(
                                         air_quality::UsAqiCategory::VeryUnhealthy)) == 9);
  check_top_level(led_levels::frame(LedMode::Pm, with_pm25(300.0f)));
}

TEST_CASE("GO IAQS mode lights eleven minus the score", "[oneopenair][led_levels]") {
  Measures m = with_co2(1100); // CO2 sub-score 6
  m.pm_a.pm_25 = 5.0f;         // PM2.5 sub-score 9: the score is 6
  const auto frame = led_levels::frame(LedMode::Iaqs, m);
  CHECK(lit_from_end(frame, air_quality::category_to_rgb(air_quality::GoIaqsCategory::Moderate)) ==
        5);
  // A score of 10 still lights one pixel.
  const auto best = led_levels::frame(LedMode::Iaqs, with_co2(400));
  CHECK(lit_from_end(best, air_quality::category_to_rgb(air_quality::GoIaqsCategory::Good)) == 1);
}

TEST_CASE("The bar is off for Off and without a valid reading", "[oneopenair][led_levels]") {
  const Measures none{};
  for (const LedMode mode : {LedMode::Off, LedMode::Co2, LedMode::Pm, LedMode::Iaqs}) {
    for (const Rgb pixel : led_levels::frame(mode, none)) {
      CHECK(same(pixel, Rgb{}));
    }
  }
  for (const Rgb pixel : led_levels::frame(LedMode::Off, with_co2(2500))) {
    CHECK(same(pixel, Rgb{}));
  }
}

TEST_CASE("Scaling keeps the percentage of each channel", "[oneopenair][led_levels]") {
  led_levels::Frame frame{};
  frame[0] = {255, 128, 0};
  const auto half = led_levels::scaled(frame, 50);
  CHECK(same(half[0], {127, 64, 0}));
  CHECK(same(led_levels::scaled(frame, 100)[0], frame[0]));
  CHECK(same(led_levels::scaled(frame, 0)[0], Rgb{}));
  CHECK(same(led_levels::scaled(frame, 150)[0], frame[0]));
}
