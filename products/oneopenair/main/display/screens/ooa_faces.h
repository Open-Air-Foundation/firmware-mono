/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef OOA_FACES_H
#define OOA_FACES_H

#include "u8g2.h"

namespace faces {

// Air quality faces for the Simple glance views, 1-bit bitmaps:
// 0 Good, 1 Moderate, 2 Unhealthy for sensitive groups, 3 Unhealthy,
// 4 Very unhealthy, 5 Hazardous.
constexpr int FACE_COUNT = 6;
constexpr int FACE_SIZE = 80; // bitmap width and height in pixels

// Draws face in the current draw colour, centred on (cx, cy). A face outside
// 0 to FACE_COUNT - 1 draws nothing.
void draw_face(u8g2_t &renderer, int cx, int cy, int face);

} // namespace faces

#endif // OOA_FACES_H
