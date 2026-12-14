/**
 * AirGradient OneOpenAir — UI manager
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "ooa_ui_manager.h"

#include <algorithm>
#include <cmath>

namespace {

// Plot settings per trend view: decimals kept in Plot::points and the axis
// step in shown units.
struct PlotFormat {
  uint8_t decimals;
  uint16_t axis_step;
};
constexpr uint64_t MS_PER_MINUTE = 60 * 1000;
constexpr PlotFormat CO2_PLOT{0, 100};
constexpr PlotFormat PM25_PLOT{0, 5};
constexpr PlotFormat AQI_PLOT{0, 10};
constexpr PlotFormat TEMP_PLOT{1, 1};
constexpr PlotFormat TEMP_F_PLOT{1, 2};
constexpr PlotFormat RH_PLOT{0, 5};

Screen screen_for(ui_model::View view) {
  switch (view) {
  case ui_model::View::Co2:
    return Screen::Co2Glance;
  case ui_model::View::Pm25:
    return Screen::Pm25Glance;
  case ui_model::View::Co2Trend:
    return Screen::Co2Trend;
  case ui_model::View::Pm25Trend:
    return Screen::Pm25Trend;
  case ui_model::View::TempTrend:
    return Screen::TempTrend;
  case ui_model::View::RhTrend:
    return Screen::RhTrend;
  case ui_model::View::System:
    return Screen::System;
  case ui_model::View::Score:
    return Screen::Score;
  case ui_model::View::Summary:
  case ui_model::View::Count:
    break;
  }
  return Screen::Summary;
}

// Level name and face of the CO2 or PM2.5 glance view; none for an invalid
// reading. The faces follow the categories in order, the best first.
GlanceData make_glance(ui_model::View view, const Measures &readings) {
  GlanceData glance;
  switch (view) {
  case ui_model::View::Co2:
    if (readings.co2.is_valid()) {
      const auto category = air_quality::co2_to_category(readings.co2.co2);
      glance.level = ui_model::level_name(category);
      glance.face = static_cast<int>(category) - 1;
    }
    break;
  case ui_model::View::Pm25:
    if (readings.pm_a.is_pm_25_valid()) {
      const int aqi = air_quality::pm25_to_us_aqi(readings.pm_a.pm_25);
      const auto category = air_quality::us_aqi_to_category(aqi);
      glance.level = ui_model::level_name(category);
      glance.face = static_cast<int>(category) - 1;
    }
    break;
  default:
    break;
  }
  return glance;
}

float to_fahrenheit(float celsius) { return celsius * 9.0f / 5.0f + 32.0f; }

SystemData make_system(const DeviceInfo &device, const Measures &raw_readings, uint64_t now_ms) {
  SystemData system{device, static_cast<uint32_t>(now_ms / MS_PER_MINUTE)};
  ui_model::sensor_status(system.sensors, sizeof(system.sensors), raw_readings);
  return system;
}

TouchTestData make_touch_test(const ui_model::State &state) {
  TouchTestData touch_test;
  for (int pad = 0; pad < TouchTestData::PADS; ++pad) {
    touch_test.counts[pad] = state.touch_counts[pad];
  }
  return touch_test;
}

ConfirmData make_confirm(const ui_model::State &state) {
  return {ui_model::group_name(state.group), ui_model::item_name(state.confirm_item),
          ui_model::confirm_question(state.confirm_item, state.settings),
          ui_model::confirm_detail(state.confirm_item, state.settings), state.confirm_yes};
}

SettingsCarousel make_carousel(const ui_model::State &state) {
  SettingsCarousel carousel;
  carousel.position = static_cast<uint8_t>(state.item);
  carousel.count = static_cast<uint8_t>(ui_model::item_count(state.group));
  carousel.group = ui_model::group_name(state.group);
  for (int slot = 0; slot < SettingsCarousel::SLOTS; ++slot) {
    const ui_model::Item item = ui_model::item_at(state.group, state.item + slot - 1);
    carousel.names[slot] = ui_model::item_name(item);
    carousel.values[slot] = ui_model::item_value(item, state.settings);
  }
  return carousel;
}

} // namespace

void UIManager::close_buckets(uint64_t now_ms) {
  for (size_t span = 0; span < PLOT_SPANS; ++span) {
    uint64_t &end_ms = _bucket_end_ms[span];
    const uint64_t length = bucket_ms(static_cast<int>(span));
    if (end_ms == 0) {
      end_ms = now_ms + length;
      continue;
    }
    // After a long pause, at most one span of gaps is needed.
    int closed = 0;
    while (now_ms >= end_ms && closed < Trend::POINTS) {
      for (auto &metric_trends : _trends) {
        metric_trends[span].close_bucket();
      }
      end_ms += length;
      ++closed;
    }
    if (now_ms >= end_ms) {
      end_ms = now_ms + length;
    }
  }
}

void UIManager::add_to_trends(Metric metric, float value) {
  for (Trend &trend : _trends[static_cast<size_t>(metric)]) {
    trend.add(value);
  }
}

void UIManager::set_settings(const SettingsData &settings) {
  _state.settings = settings;
  if (!ui_model::view_shown(_state.view, settings)) {
    _state.view = ui_model::View::Summary;
  }
}

const SettingsData &UIManager::settings() const { return _state.settings; }

void UIManager::set_device_info(const DeviceInfo &device) { _device = device; }

void UIManager::add_sample(const SensorData &sample, uint64_t now_ms) {
  close_buckets(now_ms);
  switch (sample.type) {
  case SensorType::CO2:
    if (sample.co2.is_valid()) {
      add_to_trends(Metric::Co2, static_cast<float>(sample.co2.co2));
    }
    break;
  case SensorType::PM:
    if (sample.pm.is_pm_25_valid() && std::isfinite(sample.pm.pm_25)) {
      add_to_trends(Metric::Pm25, sample.pm.pm_25);
    }
    if (sample.pm.is_pm_03_pc_valid() && std::isfinite(sample.pm.pm_03_pc)) {
      add_to_trends(Metric::Pm03Count, sample.pm.pm_03_pc);
    }
    break;
  case SensorType::TempHum:
    if (sample.temp_hum.is_temp_valid()) {
      add_to_trends(Metric::Temp, sample.temp_hum.temperature);
    }
    if (sample.temp_hum.is_hum_valid()) {
      add_to_trends(Metric::Rh, sample.temp_hum.humidity);
    }
    break;
  case SensorType::Gas:
  case SensorType::Pressure:
    break;
  }
}

int16_t UIManager::make_plot_point(Metric metric, int plot_span, int index, float scale) const {
  const SettingsData &settings = _state.settings;
  const CorrectionSettings &corrections = settings.corrections;
  float value;
  if (!trend(metric, plot_span).at(index, value)) {
    return Plot::GAP;
  }
  if (settings.display_compensated_values) {
    if (metric == Metric::Pm25) {
      PMData pm{.pm_25 = value};
      TempHumData ambient;
      float input;
      // The trends of one span share its bucket clock, including gaps and
      // ring-buffer rollover.
      if (trend(Metric::Pm03Count, plot_span).at(index, input)) {
        pm.pm_03_pc = input;
      }
      if (trend(Metric::Rh, plot_span).at(index, input)) {
        ambient.humidity = input;
      }
      pm.pm_25 = apply_pm25_correction(pm, ambient, corrections.pm25.correction);
      if (!pm.is_pm_25_valid()) {
        return Plot::GAP;
      }
      value = pm.pm_25;
    } else if (metric == Metric::Temp || metric == Metric::Rh) {
      const bool is_temperature = metric == Metric::Temp;
      TempHumData raw;
      if (is_temperature) {
        raw.temperature = value;
      } else {
        raw.humidity = value;
      }
      const auto corrected = apply_temp_hum_corrections(raw, corrections.temperature.correction,
                                                        corrections.humidity.correction);
      if (is_temperature) {
        if (!corrected.is_temp_valid()) {
          return Plot::GAP;
        }
        value = corrected.temperature;
      } else {
        if (!corrected.is_hum_valid()) {
          return Plot::GAP;
        }
        value = corrected.humidity;
      }
    }
  }
  // The trends hold °C and µg/m³; the unit settings apply after corrections.
  if (metric == Metric::Temp && settings.temperature_unit == TemperatureUnit::Fahrenheit) {
    value = to_fahrenheit(value);
  } else if (metric == Metric::Pm25 && settings.pm_standard == PmStandard::UsAqi) {
    value = static_cast<float>(air_quality::pm25_to_us_aqi(value));
  }
  const float rounded = std::round(value * scale);
  if (std::isfinite(rounded) && rounded > Plot::GAP && rounded <= INT16_MAX) {
    return static_cast<int16_t>(rounded);
  }
  return Plot::GAP;
}

Plot UIManager::make_plot(Metric metric, int plot_span) const {
  PlotFormat format{};
  switch (metric) {
  case Metric::Co2:
    format = CO2_PLOT;
    break;
  case Metric::Pm25:
    format = _state.settings.pm_standard == PmStandard::UsAqi ? AQI_PLOT : PM25_PLOT;
    break;
  case Metric::Temp:
    format =
        _state.settings.temperature_unit == TemperatureUnit::Fahrenheit ? TEMP_F_PLOT : TEMP_PLOT;
    break;
  case Metric::Rh:
    format = RH_PLOT;
    break;
  case Metric::Pm03Count:
  case Metric::Count:
    return {};
  }
  Plot plot;
  plot.decimals = format.decimals;
  plot.axis_step = format.axis_step;
  plot.span_min = static_cast<uint16_t>(PLOT_SPAN_MINUTES[static_cast<size_t>(plot_span)]);
  const auto &history = trend(metric, plot_span);
  plot.count = static_cast<uint8_t>(history.size());
  const float scale = std::pow(10.0f, format.decimals);
  for (int i = 0; i < plot.count; ++i) {
    plot.points[i] = make_plot_point(metric, plot_span, i, scale);
  }
  return plot;
}

Measures UIManager::shown_readings(const Measures &raw_readings) const {
  const SettingsData &settings = _state.settings;
  if (settings.display_compensated_values) {
    return apply_corrections(raw_readings, settings.corrections);
  }
  return raw_readings;
}

SummaryData UIManager::make_summary(const Measures &readings, uint64_t now_ms) {
  SummaryData summary;
  const bool inverted_frame = (now_ms - _alert.start_ms) / ALERT_BLINK_MS % 2 == 0;
  if (_alert.metrics != 0 && inverted_frame) {
    summary.alert_inverted = _alert.metrics;
  }
  if (_state.settings.led_mode != LedMode::Iaqs) {
    _iaqs_slot = ui_model::SLOT_NONE;
    return summary;
  }
  const ui_model::GoIaqs iaqs = ui_model::goiaqs(readings);
  _iaqs_slot = ui_model::goiaqs_summary_slot(iaqs, _iaqs_slot);
  summary.iaqs_score = iaqs.score;
  summary.iaqs_slot = _iaqs_slot;
  return summary;
}

CalibrationData UIManager::make_calibration(uint64_t now_ms) {
  CalibrationData data{_state.calibration, 0};
  _countdown_next_ms = UINT64_MAX;
  if (data.phase != CalibrationPhase::Waiting || _calibration_due_ms <= now_ms) {
    return data;
  }
  const uint64_t left_ms = _calibration_due_ms - now_ms;
  data.seconds_left = static_cast<int>((left_ms + 999) / 1000);
  // The figure changes when the time left reaches the next whole second.
  _countdown_next_ms = now_ms + (left_ms - 1) % 1000 + 1;
  return data;
}

void UIManager::check_alert(const Measures &raw_readings, uint64_t now_ms) {
  const uint8_t rises = ui_model::unhealthy_rises(_unhealthy, shown_readings(raw_readings));
  if (rises == 0 || !_state.settings.unhealthy_alert || _state.page != ui_model::Page::Home) {
    return;
  }
  if (_alert.metrics == 0) {
    _alert.start_ms = now_ms;
    _alert.shown = false;
    _alert.return_view = _state.view;
    _state.view = ui_model::View::Summary;
  }
  _alert.metrics |= rises;
  _alert.end_ms = now_ms + ALERT_MS;
}

ui_model::Redraw UIManager::advance_alert(uint64_t now_ms) {
  if (_alert.metrics == 0) {
    return ui_model::Redraw::None;
  }
  if (now_ms >= _alert.end_ms) {
    _alert.metrics = 0;
    _alert.next_ms = UINT64_MAX;
    _state.view = _alert.return_view;
    // Blinking with partial refreshes leaves afterimages.
    return ui_model::Redraw::Full;
  }
  const uint64_t frame = (now_ms - _alert.start_ms) / ALERT_BLINK_MS;
  _alert.next_ms = std::min(_alert.start_ms + (frame + 1) * ALERT_BLINK_MS, _alert.end_ms);
  if (!_alert.shown) {
    _alert.shown = true;
    return ui_model::Redraw::Fast; // the view may have switched to Summary
  }
  return ui_model::Redraw::Partial;
}

void UIManager::set_calibration(CalibrationPhase phase, uint64_t due_ms) {
  _state.calibration = phase;
  _calibration_due_ms = due_ms;
}

uint64_t UIManager::next_tick_ms() const {
  uint64_t next = _alert.next_ms;
  if (_state.page == ui_model::Page::Calibration) {
    next = std::min(next, _countdown_next_ms);
  }
  return next;
}

ScoreData UIManager::make_score(const Measures &readings) const {
  const ui_model::GoIaqs iaqs = ui_model::goiaqs(readings);
  return ScoreData{iaqs.score, iaqs.pm25, iaqs.co2};
}

DisplayUpdate UIManager::build_update(const Measures &raw_readings, uint64_t now_ms,
                                      ui_model::Redraw redraw) {
  DisplayUpdate update{};
  DisplayValues &values = update.values;
  const SettingsData &settings = _state.settings;
  redraw = std::max(redraw, advance_alert(now_ms));
  const int span = ui_model::plot_span_index(settings.plot_span);
  values.screen = screen_for(_state.view);
  values.readings = shown_readings(raw_readings);
  values.style.fahrenheit = settings.temperature_unit == TemperatureUnit::Fahrenheit;
  values.style.us_aqi = settings.pm_standard == PmStandard::UsAqi;
  values.style.dark = settings.display_theme == DisplayTheme::Dark;
  values.style.simple = settings.display_layout == DisplayLayout::Simple;
  if (_state.page == ui_model::Page::Settings) {
    values.screen = Screen::Settings;
  } else if (_state.page == ui_model::Page::TouchTest) {
    values.screen = Screen::TouchTest;
  } else if (_state.page == ui_model::Page::Confirm) {
    values.screen = Screen::Confirm;
  } else if (_state.page == ui_model::Page::Calibration) {
    values.screen = Screen::Calibration;
  } else {
    values.marks = {static_cast<uint8_t>(ui_model::view_position(_state.view, settings)),
                    static_cast<uint8_t>(ui_model::shown_view_count(settings))};
  }
  switch (values.screen) {
  case Screen::Co2Glance:
  case Screen::Pm25Glance:
    values.data = make_glance(_state.view, values.readings);
    break;
  case Screen::Co2Trend:
    values.data = TrendData{make_plot(Metric::Co2, span)};
    break;
  case Screen::Pm25Trend:
    values.data = TrendData{make_plot(Metric::Pm25, span)};
    break;
  case Screen::TempTrend:
    values.data = TrendData{make_plot(Metric::Temp, span)};
    break;
  case Screen::RhTrend:
    values.data = TrendData{make_plot(Metric::Rh, span)};
    break;
  case Screen::System:
    values.data = make_system(_device, raw_readings, now_ms);
    break;
  case Screen::Settings:
    values.data = make_carousel(_state);
    break;
  case Screen::TouchTest:
    values.data = make_touch_test(_state);
    break;
  case Screen::Confirm:
    values.data = make_confirm(_state);
    break;
  case Screen::Summary:
    values.data = make_summary(values.readings, now_ms);
    break;
  case Screen::Calibration:
    values.data = make_calibration(now_ms);
    break;
  case Screen::Score:
    values.data = make_score(values.readings);
    break;
  }
  switch (redraw) {
  case ui_model::Redraw::None:
    break;
  case ui_model::Redraw::Partial:
    update.refresh = {Refresh::Partial, true};
    break;
  case ui_model::Redraw::Fast:
    update.refresh = {Refresh::Fast, true};
    break;
  case ui_model::Redraw::Full:
    update.refresh = {Refresh::Full, true};
    break;
  }
  return update;
}

ui_model::Result UIManager::handle_touch(const TouchEvent &touch) {
  if (_alert.metrics == 0) {
    return apply_touch(touch);
  }
  _alert.metrics = 0;
  _alert.next_ms = UINT64_MAX;
  _state.view = _alert.return_view;
  ui_model::Result result = apply_touch(touch);
  // The blinking leaves afterimages.
  result.redraw = std::max(result.redraw, ui_model::Redraw::Fast);
  return result;
}

ui_model::Result UIManager::apply_touch(const TouchEvent &touch) {
  switch (touch.action) {
  case TouchAction::Pressed:
    if (touch.pad == TouchPad::Left) {
      return ui_model::handle(_state, ui_model::Input::Left);
    }
    if (touch.pad == TouchPad::Right) {
      return ui_model::handle(_state, ui_model::Input::Right);
    }
    break;
  case TouchAction::ShortPress:
    if (touch.pad == TouchPad::Select) {
      return ui_model::handle(_state, ui_model::Input::Middle);
    }
    break;
  case TouchAction::LongPress:
    if (touch.pad == TouchPad::Select) {
      return ui_model::handle(_state, ui_model::Input::Hold);
    }
    break;
  }
  return {};
}
