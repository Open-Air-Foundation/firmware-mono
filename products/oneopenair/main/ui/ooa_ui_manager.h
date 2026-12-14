/**
 * AirGradient OneOpenAir — UI manager
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef OOA_UI_MANAGER_H
#define OOA_UI_MANAGER_H

#include <cstddef>
#include <cstdint>

#include "display/ooa_display_types.h"
#include "ooa_corrections.h"
#include "ooa_events.h"
#include "ooa_trend.h"
#include "ooa_ui_model.h"

class UIManager {
public:
  // Each trend point covers 1/Trend::POINTS of its plot span.
  static constexpr uint64_t bucket_ms(int plot_span) {
    return PLOT_SPAN_MINUTES[plot_span] * 60ull * 1000 / Trend::POINTS;
  }

  // A copy of the active settings: the Settings page edits it, and snapshots
  // take their units, plot span and corrections from it. The owner refreshes it
  // before each update and touch, and after it accepts or rejects a change.
  // A Home view the settings no longer show returns to Summary.
  void set_settings(const SettingsData &settings);
  // The readings the screens show: with display_compensated_values set, the
  // settings' corrections applied to raw_readings, else raw_readings.
  Measures shown_readings(const Measures &raw_readings) const;
  const SettingsData &settings() const;

  // Shown on the System view.
  void set_device_info(const DeviceInfo &device);

  // Adds a raw published sensor average to the trend of every plot span.
  // Buckets whose time has passed are closed first, as gaps when they had no
  // samples.
  void add_sample(const SensorData &sample, uint64_t now_ms);

  // The current Home view or the Settings page, and how to draw it. redraw
  // None: a sensor update, shown at the display's refresh interval. Otherwise
  // the reply to an input, shown at once with the matching refresh. With
  // display_compensated_values set, the settings' corrections are applied to
  // the snapshot and to each trend point on demand. Summary remembers the
  // column of the GO IAQS score across updates.
  DisplayUpdate build_update(const Measures &raw_readings, uint64_t now_ms,
                             ui_model::Redraw redraw = ui_model::Redraw::None);

  // Turns a touch action into a UI input and applies it to the UI state.
  // Left and right act when pressed; the middle pad's short press is Middle
  // and its long press Hold.
  ui_model::Result handle_touch(const TouchEvent &touch);

  const ui_model::State &state() const { return _state; }

private:
  enum class Metric : uint8_t { Co2, Pm25, Temp, Rh, Pm03Count, Count };
  static constexpr size_t METRIC_COUNT = static_cast<size_t>(Metric::Count);

  static constexpr size_t PLOT_SPANS = PLOT_SPAN_MINUTES.size();

  const Trend &trend(Metric metric, int plot_span) const {
    return _trends[static_cast<size_t>(metric)][plot_span];
  }
  void add_to_trends(Metric metric, float value);
  void close_buckets(uint64_t now_ms);
  int16_t make_plot_point(Metric metric, int plot_span, int index, float scale) const;
  Plot make_plot(Metric metric, int plot_span) const;
  // Summary data while the LED bar shows GO IAQS; updates _iaqs_slot.
  SummaryData make_summary(const Measures &readings);
  ScoreData make_score(const Measures &readings) const;

  ui_model::State _state;
  DeviceInfo _device;
  Trend _trends[METRIC_COUNT][PLOT_SPANS];
  uint64_t _bucket_end_ms[PLOT_SPANS] = {};
  int _iaqs_slot = ui_model::SLOT_NONE; // Summary column of the GO IAQS score
};

#endif // OOA_UI_MANAGER_H
