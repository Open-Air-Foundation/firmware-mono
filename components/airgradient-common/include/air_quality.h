/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef AIRGRADIENT_AIR_QUALITY_H
#define AIRGRADIENT_AIR_QUALITY_H

#include <cstddef>
#include <cstdint>

#include "rgb.h"

namespace air_quality {

/// Sentinel returned by pm25_to_us_aqi() for invalid input.
inline constexpr int INVALID_AQI = -1;

/// PM2.5 (ug/m3) -> US AQI. Uses the 2024 US EPA PM2.5 breakpoints.
/// Returns INVALID_AQI for negative or NaN input.
int pm25_to_us_aqi(float pm25_ugm3);

/// US EPA AQI category bands.
enum class UsAqiCategory : uint8_t {
  Invalid = 0,
  Good = 1,               ///< 0..50
  Moderate = 2,           ///< 51..100
  UnhealthySensitive = 3, ///< 101..150
  Unhealthy = 4,          ///< 151..200
  VeryUnhealthy = 5,      ///< 201..300
  Hazardous = 6,          ///< 301..500
};

/// AQI value -> category. Negative -> Invalid; > 500 -> Hazardous.
UsAqiCategory us_aqi_to_category(int aqi);

/// Category -> unscaled indicator color. Invalid or unknown categories -> black.
Rgb category_to_rgb(UsAqiCategory category);

/// CO2 concentration bands, independent of the numerical US AQI scale.
enum class Co2Category : uint8_t {
  Invalid = 0,
  Excellent = 1,     ///< <= 800 ppm, within the valid measurement range
  Acceptable = 2,    ///< 801..1000 ppm
  NotIdeal = 3,      ///< 1001..1500 ppm
  ToBeAvoided = 4,   ///< 1501..2000 ppm
  Unhealthy = 5,     ///< 2001..3000 ppm
  VeryUnhealthy = 6, ///< > 3000 ppm, within the valid measurement range
};

/// CO2 ppm -> category. Uses CO2Data validity (currently 0..10000 ppm).
Co2Category co2_to_category(int ppm);

/// Category -> unscaled indicator color. Invalid or unknown categories -> black.
Rgb category_to_rgb(Co2Category category);

/// Sentinel for a missing GO IAQS score or sub-score.
inline constexpr int INVALID_GOIAQS = -1;

/// PM2.5 (ug/m3) -> GO IAQS sub-score, from 10 (best) to 0 (worst). The
/// concentration is rounded to a whole number and mapped linearly within its
/// band onto the index (Good 0..2, Moderate 3..6, Unhealthy 7..10); the
/// rounded index is subtracted from 10. Bands: 0..10, 11..25 and 26..100
/// ug/m3. Below the lowest breakpoint gives 10, above the highest 0.
/// Returns INVALID_GOIAQS for negative or NaN input.
int pm25_to_goiaqs(float pm25_ugm3);

/// CO2 (ppm) -> GO IAQS sub-score, as pm25_to_goiaqs() with the bands
/// 450..800, 801..1400 and 1401..5000 ppm. Returns INVALID_GOIAQS outside the
/// CO2Data valid range.
int co2_to_goiaqs(int ppm);

/// Overall GO IAQS score from sub-scores, skipping INVALID_GOIAQS entries:
/// the worst one, or one lower when two or more are present, all equal and
/// between 1 and 7. INVALID_GOIAQS when none is present.
int goiaqs_score(const int *sub_scores, size_t count);

/// GO IAQS categories, each with a letter.
enum class GoIaqsCategory : uint8_t {
  Invalid = 0,
  Good = 1,      ///< A: 10..8
  Moderate = 2,  ///< B: 7..4
  Unhealthy = 3, ///< Z: 3..0
};

/// Score -> category. Values outside 0..10 are Invalid.
GoIaqsCategory goiaqs_to_category(int score);

/// Category -> letter: 'A', 'B' or 'Z'; '\0' for Invalid.
char goiaqs_letter(GoIaqsCategory category);

/// Category -> unscaled indicator color: blue, orange or red. Invalid or
/// unknown categories -> black.
Rgb category_to_rgb(GoIaqsCategory category);

} // namespace air_quality

#endif // AIRGRADIENT_AIR_QUALITY_H
