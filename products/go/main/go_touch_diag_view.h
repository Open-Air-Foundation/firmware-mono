/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

// The guided touch tuning (Settings → Touch Sensor → Auto Tune) on the
// 128 x 250 panel.

#ifndef GO_TOUCH_DIAG_VIEW_H
#define GO_TOUCH_DIAG_VIEW_H

#include "go_touch_diag.h"
#include "u8g2.h"

struct TouchDiagView {
  enum class Page : uint8_t { HandsOff, Press, Results, Error };

  Page page = Page::HandsOff;
  const char *board = "";
  const char *pad_name[3] = {"?", "?", "?"};

  /// Outcome of every gain tried so far, indexed by DELTA_SENSE code.
  TouchGainVerdict history[TOUCH_DIAG_GAIN_COUNT] = {};
  uint8_t sense = 0;

  // Press page
  uint8_t target = 0;
  uint8_t presses[3] = {0, 0, 0};
  int8_t last_pad = -1; ///< -1 until the first press at this gain
  int last_peak = 0;
  const char *last_note = "";

  // Results page
  const TouchDiagStage *stage = nullptr;
  bool saved = false;   ///< this result is now the device setting
  int release_idle = 0; ///< highest untouched reading at the release gain

  // Error page
  const char *error_title = "";
  const char *error_hint = "";
};

/// Why a gain was rejected, short enough for one line of the panel.
const char *touch_verdict_text(TouchGainVerdict v);

void draw_touch_diag(u8g2_t *u, const TouchDiagView &v);

#endif // GO_TOUCH_DIAG_VIEW_H
