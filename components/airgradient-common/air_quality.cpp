/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "air_quality.h"

#include "measures_types.h"

#include <cmath>

namespace air_quality {

namespace {

constexpr Rgb GREEN = {0, 255, 0};
constexpr Rgb YELLOW = {255, 255, 0};
constexpr Rgb ORANGE = {255, 128, 0};
constexpr Rgb RED = {255, 0, 0};
constexpr Rgb PURPLE = {128, 0, 128};
constexpr Rgb BROWN = {139, 69, 19};
constexpr Rgb GOIAQS_BLUE = {100, 142, 255};

constexpr int CO2_EXCELLENT_MAX_PPM = 800;
constexpr int CO2_ACCEPTABLE_MAX_PPM = 1000;
constexpr int CO2_NOT_IDEAL_MAX_PPM = 1500;
constexpr int CO2_TO_BE_AVOIDED_MAX_PPM = 2000;
constexpr int CO2_UNHEALTHY_MAX_PPM = 3000;

// One GO IAQS band: a concentration range and the index range it maps onto.
struct GoIaqsBand {
  float c_low;
  float c_high;
  int i_low;
  int i_high;
};
constexpr int GOIAQS_BANDS = 3;
constexpr GoIaqsBand GOIAQS_PM25_BANDS[GOIAQS_BANDS] = {
    {0, 10, 0, 2}, {11, 25, 3, 6}, {26, 100, 7, 10}};
constexpr GoIaqsBand GOIAQS_CO2_BANDS[GOIAQS_BANDS] = {
    {450, 800, 0, 2}, {801, 1400, 3, 6}, {1401, 5000, 7, 10}};
constexpr int GOIAQS_BEST = 10;
constexpr int GOIAQS_WORST = 0;
constexpr int GOIAQS_GOOD_MIN = 8;
constexpr int GOIAQS_MODERATE_MIN = 4;
constexpr int GOIAQS_EQUAL_PENALTY_MAX = 7;

int goiaqs_sub_score(const GoIaqsBand (&bands)[GOIAQS_BANDS], float value) {
  float c = std::round(value);
  if (c <= bands[0].c_low) {
    return GOIAQS_BEST;
  }
  for (const GoIaqsBand &band : bands) {
    if (c <= band.c_high) {
      c = c < band.c_low ? band.c_low : c;
      const float index = static_cast<float>(band.i_high - band.i_low) * (c - band.c_low) /
                              (band.c_high - band.c_low) +
                          static_cast<float>(band.i_low);
      return GOIAQS_BEST - static_cast<int>(std::lround(index));
    }
  }
  return GOIAQS_WORST;
}

} // namespace

int pm25_to_us_aqi(float pm25_ugm3) {
  // NaN fails every comparison, so guard it explicitly.
  if (std::isnan(pm25_ugm3) || pm25_ugm3 < 0.0f) {
    return INVALID_AQI;
  }

  // Linear interpolation across the 2024 US EPA PM2.5 breakpoints.
  const float pm = pm25_ugm3;
  if (pm <= 9.0f) {
    return static_cast<int>((50.0f - 0.0f) / (9.0f - 0.0f) * (pm - 0.0f) + 0.0f);
  }
  if (pm <= 35.4f) {
    return static_cast<int>((100.0f - 51.0f) / (35.4f - 9.1f) * (pm - 9.0f) + 51.0f);
  }
  if (pm <= 55.4f) {
    return static_cast<int>((150.0f - 101.0f) / (55.4f - 35.5f) * (pm - 35.5f) + 101.0f);
  }
  if (pm <= 125.4f) {
    return static_cast<int>((200.0f - 151.0f) / (125.4f - 55.5f) * (pm - 55.5f) + 151.0f);
  }
  if (pm <= 225.4f) {
    return static_cast<int>((300.0f - 201.0f) / (225.4f - 125.5f) * (pm - 125.5f) + 201.0f);
  }
  if (pm <= 325.4f) {
    return static_cast<int>((500.0f - 301.0f) / (325.4f - 225.5f) * (pm - 225.5f) + 301.0f);
  }
  return 500;
}

UsAqiCategory us_aqi_to_category(int aqi) {
  if (aqi < 0) {
    return UsAqiCategory::Invalid;
  }
  if (aqi <= 50) {
    return UsAqiCategory::Good;
  }
  if (aqi <= 100) {
    return UsAqiCategory::Moderate;
  }
  if (aqi <= 150) {
    return UsAqiCategory::UnhealthySensitive;
  }
  if (aqi <= 200) {
    return UsAqiCategory::Unhealthy;
  }
  if (aqi <= 300) {
    return UsAqiCategory::VeryUnhealthy;
  }
  return UsAqiCategory::Hazardous;
}

Rgb category_to_rgb(UsAqiCategory category) {
  switch (category) {
  case UsAqiCategory::Good:
    return GREEN;
  case UsAqiCategory::Moderate:
    return YELLOW;
  case UsAqiCategory::UnhealthySensitive:
    return ORANGE;
  case UsAqiCategory::Unhealthy:
    return RED;
  case UsAqiCategory::VeryUnhealthy:
    return PURPLE;
  case UsAqiCategory::Hazardous:
    return BROWN;
  case UsAqiCategory::Invalid:
    return {};
  }
  return {};
}

Co2Category co2_to_category(int ppm) {
  if (!CO2Data{ppm}.is_valid()) {
    return Co2Category::Invalid;
  }
  if (ppm <= CO2_EXCELLENT_MAX_PPM) {
    return Co2Category::Excellent;
  }
  if (ppm <= CO2_ACCEPTABLE_MAX_PPM) {
    return Co2Category::Acceptable;
  }
  if (ppm <= CO2_NOT_IDEAL_MAX_PPM) {
    return Co2Category::NotIdeal;
  }
  if (ppm <= CO2_TO_BE_AVOIDED_MAX_PPM) {
    return Co2Category::ToBeAvoided;
  }
  if (ppm <= CO2_UNHEALTHY_MAX_PPM) {
    return Co2Category::Unhealthy;
  }
  return Co2Category::VeryUnhealthy;
}

Rgb category_to_rgb(Co2Category category) {
  switch (category) {
  case Co2Category::Excellent:
    return GREEN;
  case Co2Category::Acceptable:
    return YELLOW;
  case Co2Category::NotIdeal:
    return ORANGE;
  case Co2Category::ToBeAvoided:
    return RED;
  case Co2Category::Unhealthy:
    return PURPLE;
  case Co2Category::VeryUnhealthy:
    return BROWN;
  case Co2Category::Invalid:
    return {};
  }
  return {};
}

int pm25_to_goiaqs(float pm25_ugm3) {
  if (std::isnan(pm25_ugm3) || pm25_ugm3 < 0.0f) {
    return INVALID_GOIAQS;
  }
  return goiaqs_sub_score(GOIAQS_PM25_BANDS, pm25_ugm3);
}

int co2_to_goiaqs(int ppm) {
  if (!CO2Data{ppm}.is_valid()) {
    return INVALID_GOIAQS;
  }
  return goiaqs_sub_score(GOIAQS_CO2_BANDS, static_cast<float>(ppm));
}

int goiaqs_score(const int *sub_scores, size_t count) {
  int worst = INVALID_GOIAQS;
  size_t present = 0;
  bool all_equal = true;
  for (size_t i = 0; i < count; ++i) {
    const int sub = sub_scores[i];
    if (sub == INVALID_GOIAQS) {
      continue;
    }
    if (present > 0 && sub != worst) {
      all_equal = false;
    }
    worst = present == 0 || sub < worst ? sub : worst;
    ++present;
  }
  if (present >= 2 && all_equal && worst <= GOIAQS_EQUAL_PENALTY_MAX && worst > GOIAQS_WORST) {
    return worst - 1;
  }
  return worst;
}

GoIaqsCategory goiaqs_to_category(int score) {
  if (score < GOIAQS_WORST || score > GOIAQS_BEST) {
    return GoIaqsCategory::Invalid;
  }
  if (score >= GOIAQS_GOOD_MIN) {
    return GoIaqsCategory::Good;
  }
  if (score >= GOIAQS_MODERATE_MIN) {
    return GoIaqsCategory::Moderate;
  }
  return GoIaqsCategory::Unhealthy;
}

char goiaqs_letter(GoIaqsCategory category) {
  switch (category) {
  case GoIaqsCategory::Good:
    return 'A';
  case GoIaqsCategory::Moderate:
    return 'B';
  case GoIaqsCategory::Unhealthy:
    return 'Z';
  case GoIaqsCategory::Invalid:
    break;
  }
  return '\0';
}

Rgb category_to_rgb(GoIaqsCategory category) {
  switch (category) {
  case GoIaqsCategory::Good:
    return GOIAQS_BLUE;
  case GoIaqsCategory::Moderate:
    return ORANGE;
  case GoIaqsCategory::Unhealthy:
    return RED;
  case GoIaqsCategory::Invalid:
    break;
  }
  return {};
}

} // namespace air_quality
