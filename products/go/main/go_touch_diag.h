/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

// go/test/touch-diag branch only.  What the guided touch measurement records
// and how it decides which CAP1203 gain fits the pads.  Pure and host-tested;
// the I2C side is GoHardwareBoard::run_touch_diag(), the panel side is
// go_touch_diag_view.cpp.

#ifndef GO_TOUCH_DIAG_H
#define GO_TOUCH_DIAG_H

#include <cstdint>

/// DELTA_SENSE codes 0 (128x) to 7 (1x), datasheet Table 5-7, p.25.
inline constexpr uint8_t TOUCH_DIAG_GAIN_COUNT = 8;

/// The setting go-v1.1.0 to go-v1.4.0 ship with on every board revision.
inline constexpr uint8_t TOUCH_RELEASE_SENSE = 0;
inline constexpr int TOUCH_RELEASE_THRESHOLD = 64;

/// Every pad is pressed this many times, round-robin.  The threshold has to
/// clear the weakest press, so one per pad is not enough.
inline constexpr uint8_t TOUCH_DIAG_PRESSES_PER_PAD = 3;

/// Highest peak a gain may produce: half of the +127 full scale, so a finger
/// twice as strong as the one in this run still does not clip.  Both rev 2.0
/// enclosures measured so far (44 and 60 at 8x) land on 8x with this.
inline constexpr int TOUCH_DIAG_PEAK_MAX = 63;

/// Presses with a noise flag that reject a gain.  One is allowed: a single
/// glitch would otherwise make two runs on the same board disagree.
inline constexpr uint8_t TOUCH_DIAG_NOISE_LIMIT = 2;

/// Times one pad may lose a press to another before it counts as crosstalk
/// rather than a finger on the wrong pad.
inline constexpr uint8_t TOUCH_DIAG_WRONG_PAD_LIMIT = 3;

/// Counts a threshold has to sit above the untouched reading.
inline constexpr int TOUCH_DIAG_IDLE_MARGIN = 2;

/// Another pad at this share of the pressed pad's peak is called out: at that
/// level a threshold set for one pad also fires on the other.
inline constexpr int TOUCH_DIAG_CROSSTALK_PCT = 40;

enum class TouchGainVerdict : uint8_t {
  Untested,
  Ok,
  IdleHigh,  ///< reads as a press with nothing on the pads
  Saturated, ///< a press pinned the delta at +127
  TooStrong, ///< no clipping yet, but no headroom either
  Noise,     ///< the chip's noise detector blanked samples in several presses
  Stuck,     ///< the reading never came back down
  WrongPad,  ///< another pad kept reading higher than the one asked for
  Weak,      ///< the weakest press does not clear the idle band
  NoPress,   ///< nobody pressed, or the pad does not respond
  NoAnswer,  ///< the chip stopped answering on I2C
};

/// What one pad did during one gain stage.
struct TouchDiagPad {
  int idle_lo = 0;
  int idle_hi = 0;
  int peak = 0;     ///< highest delta this pad reached, over all its presses
  int low_peak = 0; ///< lowest peak it reached: the press a threshold must catch
  int at_peak[3] = {0, 0, 0};
  int worst_other = 0;
  uint8_t worst_other_pad = 0;
  uint8_t presses = 0;
  uint8_t mismatches = 0; ///< presses where another pad beat this one
  uint8_t noisy = 0;      ///< presses with a noise flag in them
  bool saturated = false;
  bool cal_bad = false; ///< trim pinned at a rail, or base count out of range
};

struct TouchDiagStage {
  uint8_t sense = 0;
  bool cal_failed = false; ///< calibration never finished, or ACAL_FAIL
  TouchGainVerdict verdict = TouchGainVerdict::Untested;
  TouchDiagPad pad[3];
};

inline int touch_diag_mult(uint8_t sense) { return 128 >> sense; }

/// Highest reading any pad gave with nothing on it.
inline int touch_diag_idle_max(const TouchDiagStage &s) {
  int hi = s.pad[0].idle_hi;
  for (const TouchDiagPad &p : s.pad) {
    hi = p.idle_hi > hi ? p.idle_hi : hi;
  }
  return hi;
}

/// Is this gain already ruled out by the presses so far?  Untested means no.
inline TouchGainVerdict touch_judge_presses(const TouchDiagStage &s) {
  int peak = 0;
  int noisy = 0;
  bool wrong_pad = false;
  for (const TouchDiagPad &p : s.pad) {
    if (p.saturated) {
      return TouchGainVerdict::Saturated;
    }
    peak = p.peak > peak ? p.peak : peak;
    noisy += p.noisy;
    wrong_pad = wrong_pad || p.mismatches >= TOUCH_DIAG_WRONG_PAD_LIMIT;
  }
  if (peak > TOUCH_DIAG_PEAK_MAX) {
    return TouchGainVerdict::TooStrong;
  }
  if (noisy >= TOUCH_DIAG_NOISE_LIMIT) {
    return TouchGainVerdict::Noise;
  }
  return wrong_pad ? TouchGainVerdict::WrongPad : TouchGainVerdict::Untested;
}

/// Verdict once every pad has all its presses.
inline TouchGainVerdict touch_judge_stage(const TouchDiagStage &s) {
  const TouchGainVerdict ruled_out = touch_judge_presses(s);
  if (ruled_out != TouchGainVerdict::Untested) {
    return ruled_out;
  }
  for (const TouchDiagPad &p : s.pad) {
    if (p.low_peak / 2 <= p.idle_hi + TOUCH_DIAG_IDLE_MARGIN) {
      return TouchGainVerdict::Weak;
    }
  }
  return TouchGainVerdict::Ok;
}

/// Only a reading that is too big or too noisy can be cured by a lower gain.
inline bool touch_should_step_down(TouchGainVerdict v) {
  return v == TouchGainVerdict::IdleHigh || v == TouchGainVerdict::Saturated ||
         v == TouchGainVerdict::TooStrong || v == TouchGainVerdict::Noise ||
         v == TouchGainVerdict::Stuck;
}

/// Half the weakest press over all three pads.
inline int touch_diag_threshold(const TouchDiagStage &s) {
  int low = s.pad[0].low_peak;
  for (const TouchDiagPad &p : s.pad) {
    low = p.low_peak < low ? p.low_peak : low;
  }
  return low / 2;
}

/// Worst share of a pressed pad's peak seen on another pad, capped at 100.
inline int touch_diag_crosstalk_pct(const TouchDiagStage &s) {
  int worst = 0;
  for (const TouchDiagPad &p : s.pad) {
    if (p.worst_other <= 0) {
      continue;
    }
    const int pct = p.worst_other < p.peak ? p.worst_other * 100 / p.peak : 100;
    worst = pct > worst ? pct : worst;
  }
  return worst;
}

inline bool touch_diag_pad_flagged(const TouchDiagPad &p) {
  return p.saturated || p.noisy > 0 || p.mismatches > 0 || p.cal_bad;
}

/// A usable gain was found, but something in the run needs a look at the log.
inline bool touch_diag_needs_check(const TouchDiagStage &s) {
  bool flagged = s.cal_failed || touch_diag_crosstalk_pct(s) >= TOUCH_DIAG_CROSSTALK_PCT;
  for (const TouchDiagPad &p : s.pad) {
    flagged = flagged || touch_diag_pad_flagged(p);
  }
  return flagged;
}

#endif // GO_TOUCH_DIAG_H
