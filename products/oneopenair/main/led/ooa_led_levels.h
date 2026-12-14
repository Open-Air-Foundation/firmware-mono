/**
 * AirGradient OneOpenAir — LED bar levels
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef OOA_LED_LEVELS_H
#define OOA_LED_LEVELS_H

#include <array>
#include <cstddef>

#include "measures_types.h"
#include "ooa_types.h"
#include "rgb.h"

// The LED bar picture of the air quality, free of hardware so it can be
// host-tested.
namespace led_levels {

inline constexpr size_t PIXEL_COUNT = 11;
// CO2 and PM2.5 light at most this many pixels, from the last one down.
inline constexpr int MAX_LEVEL_PIXELS = 9;

// Colors of the pixels, first to last; black is off.
using Frame = std::array<Rgb, PIXEL_COUNT>;

// Level of a reading, from 1: CO2 1..9 and PM2.5 1..10. Upper limits
// (inclusive): CO2 600, 800, 1000, 1250, 1500, 1750, 2000, 3000 ppm; PM2.5 5,
// 9, 20, 35.4, 45, 55.4, 100, 125.4, 225.4 ug/m3. 0 for an invalid reading.
int co2_level(int ppm);
int pm25_level(float ugm3);

// The bar for the LED mode. CO2 and PM2.5 light one pixel per level, nine at
// most, in the color of the reading's air quality category. GO IAQS lights
// 11 - score pixels in the color of the score's category. Off, or no valid
// reading for the mode: every pixel off.
Frame frame(LedMode mode, const Measures &readings);

// Each channel scaled to percent (0..100) of its value.
Frame scaled(const Frame &frame, int percent);

} // namespace led_levels

#endif // OOA_LED_LEVELS_H
