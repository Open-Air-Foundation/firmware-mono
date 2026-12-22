/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "go_touch_diag_view.h"

#include <cstdio>

namespace {

constexpr int W = 128;
constexpr int X0 = 6;
constexpr int X1 = 122; // exclusive
constexpr int CONTENT = X1 - X0;
constexpr uint8_t INK = 0;
constexpr uint8_t PAPER = 1;

void text(u8g2_t *u, const uint8_t *font, int x, int y, const char *s) {
  u8g2_SetFont(u, font);
  u8g2_DrawStr(u, static_cast<u8g2_uint_t>(x), static_cast<u8g2_uint_t>(y), s);
}

void centered(u8g2_t *u, const uint8_t *font, int cx, int y, const char *s) {
  u8g2_SetFont(u, font);
  text(u, font, cx - static_cast<int>(u8g2_GetStrWidth(u, s)) / 2, y, s);
}

void right(u8g2_t *u, const uint8_t *font, int x_end, int y, const char *s) {
  u8g2_SetFont(u, font);
  text(u, font, x_end - 1 - static_cast<int>(u8g2_GetStrWidth(u, s)), y, s);
}

void rule(u8g2_t *u, int y) { u8g2_DrawHLine(u, X0, y, CONTENT); }

/// White text on a black bar.
void banner(u8g2_t *u, const uint8_t *font, int y, int h, int baseline, const char *s) {
  u8g2_DrawBox(u, X0, y, CONTENT, h);
  u8g2_SetDrawColor(u, PAPER);
  centered(u, font, W / 2, baseline, s);
  u8g2_SetDrawColor(u, INK);
}

/// One cell per gain, 128x on the left: crossed out = rejected, solid = the
/// one in use, empty = not needed yet.
void gain_ladder(u8g2_t *u, const TouchDiagView &v, int y) {
  constexpr int PITCH = 15;
  constexpr int CELL = 11;
  for (int i = 0; i < TOUCH_DIAG_GAIN_COUNT; ++i) {
    const int x = X0 + i * PITCH;
    if (i == v.sense) {
      u8g2_DrawBox(u, x, y, CELL, CELL);
      continue;
    }
    u8g2_DrawFrame(u, x, y, CELL, CELL);
    if (v.history[i] != TouchGainVerdict::Untested) {
      u8g2_DrawLine(u, x + 2, y + 2, x + CELL - 3, y + CELL - 3);
      u8g2_DrawLine(u, x + 2, y + CELL - 3, x + CELL - 3, y + 2);
    }
  }
  text(u, u8g2_font_helvR08_tr, X0, y + 22, "128x");
  right(u, u8g2_font_helvR08_tr, X1, y + 22, "1x");
}

void draw_hands_off(u8g2_t *u, const TouchDiagView &v) {
  char buf[32];
  banner(u, u8g2_font_helvB14_tf, 26, 28, 47, "HANDS OFF");
  centered(u, u8g2_font_helvR08_tr, W / 2, 70, "Keep clear of the pads");
  centered(u, u8g2_font_helvR08_tr, W / 2, 82, "until asked to press");

  centered(u, u8g2_font_helvB08_tf, W / 2, 108, "Trying gain");
  snprintf(buf, sizeof(buf), "%dx", touch_diag_mult(v.sense));
  centered(u, u8g2_font_logisoso32_tr, W / 2, 148, buf);

  if (v.sense > 0) {
    rule(u, 164);
    snprintf(buf, sizeof(buf), "%dx rejected:", touch_diag_mult(v.sense - 1));
    centered(u, u8g2_font_helvR08_tr, W / 2, 180, buf);
    centered(u, u8g2_font_helvB08_tf, W / 2, 193, touch_verdict_text(v.history[v.sense - 1]));
  }
}

void draw_press(u8g2_t *u, const TouchDiagView &v) {
  char buf[32];
  centered(u, u8g2_font_helvB12_tf, W / 2, 36, "Press & hold");
  banner(u, u8g2_font_logisoso32_tr, 44, 48, 84, v.pad_name[v.target]);
  centered(u, u8g2_font_helvR08_tr, W / 2, 106, "about 2 s, then let go");

  // One column per pad, one box per press.
  constexpr int COL = CONTENT / 3;
  for (int i = 0; i < 3; ++i) {
    const int cx = X0 + COL * i + COL / 2;
    centered(u, i == v.target ? u8g2_font_helvB08_tf : u8g2_font_helvR08_tr, cx, 128,
             v.pad_name[i]);
    for (int n = 0; n < TOUCH_DIAG_PRESSES_PER_PAD; ++n) {
      const int x = cx - 14 + n * 10;
      if (n < v.presses[i]) {
        u8g2_DrawBox(u, x, 134, 8, 8);
      } else {
        u8g2_DrawFrame(u, x, 134, 8, 8);
      }
    }
  }

  rule(u, 152);
  if (v.last_pad < 0) {
    snprintf(buf, sizeof(buf), "Gain %dx", touch_diag_mult(v.sense));
    centered(u, u8g2_font_helvB12_tf, W / 2, 180, buf);
    return;
  }
  snprintf(buf, sizeof(buf), "Last: %s", v.pad_name[v.last_pad]);
  text(u, u8g2_font_helvR08_tr, X0, 166, buf);
  snprintf(buf, sizeof(buf), "%+d", v.last_peak);
  right(u, u8g2_font_helvB08_tf, X1, 166, buf);
  u8g2_DrawFrame(u, X0, 171, CONTENT, 10);
  const int fill = v.last_peak > 0 ? v.last_peak * (CONTENT - 4) / 127 : 0;
  if (fill > 0) {
    u8g2_DrawBox(u, X0 + 2, 173, fill, 6);
  }
  if (v.last_note[0] != '\0') {
    centered(u, u8g2_font_helvB08_tf, W / 2, 195, v.last_note);
  } else {
    snprintf(buf, sizeof(buf), "Gain %dx", touch_diag_mult(v.sense));
    centered(u, u8g2_font_helvR08_tr, W / 2, 195, buf);
  }
}

void draw_results(u8g2_t *u, const TouchDiagView &v) {
  const TouchDiagStage &s = *v.stage;
  const bool ok = s.verdict == TouchGainVerdict::Ok;
  char buf[32];

  banner(u, u8g2_font_helvB14_tf, 22, 22, 39,
         !ok                         ? "FAIL"
         : touch_diag_needs_check(s) ? "CHECK"
                                     : "PASS");
  if (ok) {
    constexpr int LEFT = X0 + CONTENT / 4;
    constexpr int RIGHT = X0 + CONTENT * 3 / 4;
    centered(u, u8g2_font_helvR08_tr, LEFT, 58, "Gain");
    centered(u, u8g2_font_helvR08_tr, RIGHT, 58, "Threshold");
    snprintf(buf, sizeof(buf), "%dx", touch_diag_mult(s.sense));
    centered(u, u8g2_font_logisoso32_tr, LEFT, 95, buf);
    snprintf(buf, sizeof(buf), "%d", touch_diag_threshold(s));
    centered(u, u8g2_font_logisoso32_tr, RIGHT, 95, buf);
  } else {
    snprintf(buf, sizeof(buf), "Stopped at %dx:", touch_diag_mult(s.sense));
    centered(u, u8g2_font_helvR08_tr, W / 2, 66, buf);
    centered(u, u8g2_font_helvB08_tf, W / 2, 80, touch_verdict_text(s.verdict));
  }

  rule(u, 102);
  text(u, u8g2_font_6x10_tr, X0, 113, "Pad    max min thr");
  for (int i = 0; i < 3; ++i) {
    const TouchDiagPad &p = s.pad[i];
    const int y = 125 + i * 11;
    if (p.presses == 0) {
      snprintf(buf, sizeof(buf), "%-6s   -   -   -", v.pad_name[i]);
    } else {
      snprintf(buf, sizeof(buf), "%-6s %3d %3d %3d%s", v.pad_name[i], p.peak, p.low_peak,
               p.low_peak / 2, touch_diag_pad_flagged(p) ? "*" : "");
    }
    text(u, u8g2_font_6x10_tr, X0, y, buf);
  }
  rule(u, 152);
  snprintf(buf, sizeof(buf), "X-talk %d%%", touch_diag_crosstalk_pct(s));
  text(u, u8g2_font_helvR08_tr, X0, 164, buf);
  snprintf(buf, sizeof(buf), "Idle %+d", touch_diag_idle_max(s));
  right(u, u8g2_font_helvR08_tr, X1, 164, buf);

  // The pads untouched at the setting the released firmware runs: at or over
  // its threshold, that firmware sees a press nobody made.
  const bool ghost = v.release_idle >= TOUCH_RELEASE_THRESHOLD;
  text(u, u8g2_font_helvR08_tr, X0, 177, "Idle on 1.4.0");
  snprintf(buf, sizeof(buf), "%+d / %d", v.release_idle, TOUCH_RELEASE_THRESHOLD);
  right(u, u8g2_font_helvR08_tr, X1, 177, buf);
  if (ghost) {
    banner(u, u8g2_font_helvB08_tf, 181, 14, 192, "GHOST ON FW 1.4.0");
  }
  centered(u, u8g2_font_helvB08_tf, W / 2, ghost ? 206 : 194,
           v.saved ? "Saved to Settings"
           : ok    ? "SAVE FAILED"
                   : "Settings not changed");
}

void draw_error(u8g2_t *u, const TouchDiagView &v) {
  banner(u, u8g2_font_helvB14_tf, 70, 28, 91, "STOPPED");
  centered(u, u8g2_font_helvB12_tf, W / 2, 124, v.error_title);
  centered(u, u8g2_font_helvR08_tr, W / 2, 144, v.error_hint);
  centered(u, u8g2_font_helvR08_tr, W / 2, 158, "Settings not changed");
}

} // namespace

const char *touch_verdict_text(TouchGainVerdict v) {
  switch (v) {
  case TouchGainVerdict::IdleHigh:
    return "reads untouched";
  case TouchGainVerdict::Saturated:
    return "maxed out at 127";
  case TouchGainVerdict::TooStrong:
    return "too strong";
  case TouchGainVerdict::Noise:
    return "too noisy";
  case TouchGainVerdict::Stuck:
    return "stuck pressed";
  case TouchGainVerdict::WrongPad:
    return "pads mixed up";
  case TouchGainVerdict::Weak:
    return "signal too weak";
  case TouchGainVerdict::NoPress:
    return "no press seen";
  case TouchGainVerdict::NoAnswer:
    return "chip not answering";
  case TouchGainVerdict::Ok:
  case TouchGainVerdict::Untested:
    break;
  }
  return "";
}

void draw_touch_diag(u8g2_t *u, const TouchDiagView &v) {
  u8g2_SetDrawColor(u, INK);
  text(u, u8g2_font_helvB08_tf, X0, 13, "TOUCH TUNING");
  right(u, u8g2_font_helvR08_tr, X1, 13, v.board);
  rule(u, 17);
  centered(u, u8g2_font_helvR08_tr, W / 2, 247, "Power button: exit");

  switch (v.page) {
  case TouchDiagView::Page::HandsOff:
    draw_hands_off(u, v);
    break;
  case TouchDiagView::Page::Press:
    draw_press(u, v);
    break;
  case TouchDiagView::Page::Results:
    draw_results(u, v);
    break;
  case TouchDiagView::Page::Error:
    draw_error(u, v);
    return;
  }
  gain_ladder(u, v, 212);
}
