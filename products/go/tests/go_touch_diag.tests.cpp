/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include <catch2/catch_test_macros.hpp>

#include "go_touch_diag.h"

namespace {

TouchDiagPad pad(int peak, int low, int idle_hi = 0, int worst_other = 0) {
  TouchDiagPad p;
  p.peak = peak;
  p.low_peak = low;
  p.idle_hi = idle_hi;
  p.worst_other = worst_other;
  p.presses = TOUCH_DIAG_PRESSES_PER_PAD;
  return p;
}

// The rev 2.0 enclosure as measured at 8x on 2026-10-09.
TouchDiagStage bench_8x() {
  TouchDiagStage s;
  s.sense = 4;
  s.pad[0] = pad(44, 38);
  s.pad[1] = pad(41, 36);
  s.pad[2] = pad(39, 38);
  return s;
}

} // namespace

TEST_CASE("touch diag: the rev 2.0 bench run passes at 8x with threshold 18", "[touch_diag]") {
  const TouchDiagStage s = bench_8x();
  CHECK(touch_diag_mult(s.sense) == 8);
  CHECK(touch_judge_presses(s) == TouchGainVerdict::Untested);
  CHECK(touch_judge_stage(s) == TouchGainVerdict::Ok);
  CHECK(touch_diag_threshold(s) == 18);
  CHECK_FALSE(touch_diag_needs_check(s));
}

TEST_CASE("touch diag: a gain without headroom is rejected mid-stage", "[touch_diag]") {
  TouchDiagStage s = bench_8x();
  s.pad[0].peak = TOUCH_DIAG_PEAK_MAX;
  CHECK(touch_judge_presses(s) == TouchGainVerdict::Untested);
  s.pad[0].peak = TOUCH_DIAG_PEAK_MAX + 1;
  CHECK(touch_judge_presses(s) == TouchGainVerdict::TooStrong);
  s.pad[2].saturated = true;
  CHECK(touch_judge_presses(s) == TouchGainVerdict::Saturated);
}

TEST_CASE("touch diag: one noisy press is flagged, two reject the gain", "[touch_diag]") {
  TouchDiagStage s = bench_8x();
  s.pad[0].noisy = 1;
  CHECK(touch_judge_stage(s) == TouchGainVerdict::Ok);
  CHECK(touch_diag_needs_check(s));
  s.pad[2].noisy = 1;
  CHECK(touch_judge_stage(s) == TouchGainVerdict::Noise);
}

TEST_CASE("touch diag: a finger on the wrong pad is forgiven until it repeats", "[touch_diag]") {
  TouchDiagStage s = bench_8x();
  s.pad[1].mismatches = TOUCH_DIAG_WRONG_PAD_LIMIT - 1;
  CHECK(touch_judge_stage(s) == TouchGainVerdict::Ok);
  CHECK(touch_diag_needs_check(s));
  s.pad[1].mismatches = TOUCH_DIAG_WRONG_PAD_LIMIT;
  CHECK(touch_judge_stage(s) == TouchGainVerdict::WrongPad);
}

TEST_CASE("touch diag: a threshold must clear that pad's own idle reading", "[touch_diag]") {
  TouchDiagStage s = bench_8x();
  s.pad[1] = pad(12, 10, 3); // threshold 5, needs more than 3 + 2
  CHECK(touch_judge_stage(s) == TouchGainVerdict::Weak);
  s.pad[1].idle_hi = 2;
  CHECK(touch_judge_stage(s) == TouchGainVerdict::Ok);
}

TEST_CASE("touch diag: only readings a lower gain can cure step down", "[touch_diag]") {
  CHECK(touch_should_step_down(TouchGainVerdict::IdleHigh));
  CHECK(touch_should_step_down(TouchGainVerdict::Saturated));
  CHECK(touch_should_step_down(TouchGainVerdict::TooStrong));
  CHECK(touch_should_step_down(TouchGainVerdict::Noise));
  CHECK(touch_should_step_down(TouchGainVerdict::Stuck));
  CHECK_FALSE(touch_should_step_down(TouchGainVerdict::Ok));
  CHECK_FALSE(touch_should_step_down(TouchGainVerdict::Weak));
  CHECK_FALSE(touch_should_step_down(TouchGainVerdict::WrongPad));
  CHECK_FALSE(touch_should_step_down(TouchGainVerdict::NoPress));
  CHECK_FALSE(touch_should_step_down(TouchGainVerdict::NoAnswer));
}

TEST_CASE("touch diag: idle and crosstalk report the worst pad", "[touch_diag]") {
  TouchDiagStage s = bench_8x();
  s.pad[0].idle_hi = -3;
  s.pad[1].idle_hi = -1;
  s.pad[2].idle_hi = -2;
  CHECK(touch_diag_idle_max(s) == -1);
  s.pad[2].worst_other = 16; // 41 % of 39
  CHECK(touch_diag_crosstalk_pct(s) == 41);
  CHECK(touch_diag_needs_check(s));
}
