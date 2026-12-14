/**
 * AirGradient OneOpenAir — UI manager tests
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstdio>
#include <limits>
#include <string>
#include <variant>

#include "ui/ooa_ui_manager.h"

TEST_CASE("The UI manager builds independent Summary snapshots", "[oneopenair][ui_manager]") {
  UIManager ui;
  Measures readings{};
  const DisplayUpdate startup_update = ui.build_update(readings, 0);
  const DisplayValues &startup = startup_update.values;
  CHECK(startup.screen == Screen::Summary);
  CHECK(startup.marks.current == 0);
  CHECK(startup.marks.count == ui_model::shown_view_count(SettingsData{}));
  CHECK(startup_update.refresh.refresh == Refresh::Partial);
  CHECK_FALSE(startup_update.refresh.immediate);
  CHECK_FALSE(startup.readings.co2.is_valid());

  readings.co2.co2 = 640;
  readings.temp_hum_a.humidity = 40.0f;
  const DisplayValues sample = ui.build_update(readings, 0).values;
  readings.co2 = {};
  CHECK(sample.screen == Screen::Summary);
  CHECK(sample.readings.co2.co2 == 640);
  CHECK(sample.readings.temp_hum_a.humidity == 40.0f);
  CHECK_FALSE(sample.readings.temp_hum_a.is_temp_valid());
  CHECK_FALSE(startup.readings.temp_hum_a.is_hum_valid());
}

TEST_CASE("The UI manager turns touch actions into UI inputs", "[oneopenair][ui_manager]") {
  using ui_model::View;
  UIManager ui;
  REQUIRE(ui.state().view == View::Summary);

  // Left and right act on press; their release does nothing.
  ui_model::Result r = ui.handle_touch({TouchPad::Right, TouchAction::Pressed});
  CHECK(r.redraw == ui_model::Redraw::Fast);
  CHECK(ui.state().view == View::Co2);
  r = ui.handle_touch({TouchPad::Right, TouchAction::ShortPress});
  CHECK(r.redraw == ui_model::Redraw::None);
  ui.handle_touch({TouchPad::Left, TouchAction::Pressed});
  CHECK(ui.state().view == View::Summary);

  // The middle pad acts on its short or long press, not on the press itself:
  // a short press opens Settings, a long press returns Home.
  r = ui.handle_touch({TouchPad::Select, TouchAction::Pressed});
  CHECK(r.redraw == ui_model::Redraw::None);
  r = ui.handle_touch({TouchPad::Select, TouchAction::ShortPress});
  CHECK(r.redraw == ui_model::Redraw::Fast);
  CHECK(ui.state().page == ui_model::Page::Settings);
  r = ui.handle_touch({TouchPad::Select, TouchAction::LongPress});
  CHECK(r.redraw == ui_model::Redraw::Fast);
  CHECK(ui.state().page == ui_model::Page::Home);
  CHECK(ui.state().view == View::Summary);
}

TEST_CASE("Glance snapshots name the view, its level and the refresh", "[oneopenair][ui_manager]") {
  UIManager ui;
  Measures readings{};
  readings.co2.co2 = 900;
  readings.pm_a.pm_25 = 30.0f;

  ui.handle_touch({TouchPad::Right, TouchAction::Pressed});
  DisplayUpdate update = ui.build_update(readings, 0, ui_model::Redraw::Fast);
  CHECK(update.values.screen == Screen::Co2Glance);
  CHECK(update.values.marks.current == 1);
  CHECK(std::string(std::get<GlanceData>(update.values.data).level) == "Acceptable");
  CHECK(update.refresh.refresh == Refresh::Fast);
  CHECK(update.refresh.immediate);

  ui.handle_touch({TouchPad::Right, TouchAction::Pressed});
  update = ui.build_update(readings, 0, ui_model::Redraw::Partial);
  CHECK(update.values.screen == Screen::Pm25Glance);
  CHECK(update.values.marks.current == 2);
  CHECK(std::string(std::get<GlanceData>(update.values.data).level) == "Moderate");
  CHECK(update.refresh.refresh == Refresh::Partial);

  // Without a valid reading there is no level; a sensor update waits for the
  // refresh interval.
  readings.pm_a.pm_25 = MeasuresInvalid::PM;
  update = ui.build_update(readings, 0);
  CHECK(std::string(std::get<GlanceData>(update.values.data).level).empty());
  CHECK(update.refresh.refresh == Refresh::Partial);
  CHECK_FALSE(update.refresh.immediate);
}

namespace {
SensorData co2_sample(int ppm) {
  SensorData sample{};
  sample.type = SensorType::CO2;
  sample.co2.co2 = ppm;
  return sample;
}

void show(UIManager &ui, ui_model::View view) {
  while (ui.state().view != view) {
    ui.handle_touch({TouchPad::Right, TouchAction::Pressed});
  }
}
// Applies the correction settings, then builds the snapshot.
DisplayUpdate build_corrected(UIManager &ui, const Measures &readings,
                              const CorrectionSettings &corrections, bool compensated,
                              uint64_t now_ms) {
  SettingsData settings = ui.settings();
  settings.corrections = corrections;
  settings.display_compensated_values = compensated;
  ui.set_settings(settings);
  return ui.build_update(readings, now_ms);
}
} // namespace

TEST_CASE("Trend snapshots hold one point per closed bucket", "[oneopenair][ui_manager]") {
  constexpr uint64_t BUCKET = UIManager::bucket_ms(0);
  UIManager ui;
  show(ui, ui_model::View::Co2Trend);

  DisplayValues values = ui.build_update({}, 0).values;
  CHECK(values.screen == Screen::Co2Trend);
  CHECK(std::get<TrendData>(values.data).plot.count == 0);
  CHECK(std::get<TrendData>(values.data).plot.span_min == 60);

  // The first sample opens a bucket; it becomes a point once BUCKET_MS has passed.
  ui.add_sample(co2_sample(600), 0);
  ui.add_sample(co2_sample(700), BUCKET / 2);
  CHECK(std::get<TrendData>(ui.build_update({}, BUCKET / 2).values.data).plot.count == 0);
  // A bucket without samples is a gap.
  ui.add_sample(co2_sample(900), 2 * BUCKET);
  ui.add_sample(co2_sample(1000), 3 * BUCKET);
  values = ui.build_update({}, 3 * BUCKET).values;
  REQUIRE(std::get<TrendData>(values.data).plot.count == 3);
  CHECK(std::get<TrendData>(values.data).plot.points[0] == 650);
  CHECK(std::get<TrendData>(values.data).plot.points[1] == Plot::GAP);
  CHECK(std::get<TrendData>(values.data).plot.points[2] == 900);
  CHECK(std::get<TrendData>(values.data).plot.axis_step == 100);

  // A pause longer than the span leaves at most one span of gaps.
  ui.add_sample(co2_sample(500), 1000 * BUCKET);
  values = ui.build_update({}, 1000 * BUCKET).values;
  CHECK(std::get<TrendData>(values.data).plot.count == Plot::POINTS);
  CHECK(std::get<TrendData>(values.data).plot.points[Plot::POINTS - 1] == Plot::GAP);
}

TEST_CASE("Temperature trends keep one decimal", "[oneopenair][ui_manager]") {
  UIManager ui;
  show(ui, ui_model::View::TempTrend);
  SensorData sample{};
  sample.type = SensorType::TempHum;
  sample.temp_hum.temperature = 23.46f;
  sample.temp_hum.humidity = 40.0f;
  ui.add_sample(sample, 0);
  ui.add_sample(sample, UIManager::bucket_ms(0));
  const DisplayValues values = ui.build_update({}, UIManager::bucket_ms(0)).values;
  CHECK(values.screen == Screen::TempTrend);
  CHECK(std::get<TrendData>(values.data).plot.decimals == 1);
  REQUIRE(std::get<TrendData>(values.data).plot.count == 1);
  CHECK(std::get<TrendData>(values.data).plot.points[0] == 235);
}

TEST_CASE("The System snapshot carries the device and uptime", "[oneopenair][ui_manager]") {
  UIManager ui;
  DeviceInfo device;
  std::snprintf(device.serial, sizeof(device.serial), "%s", "abc123");
  device.model = "I-10PSL-DE";
  device.last_reset = "Power on";
  ui.set_device_info(device);
  show(ui, ui_model::View::System);
  const DisplayValues values = ui.build_update({}, 125 * 60 * 1000).values;
  CHECK(values.screen == Screen::System);
  CHECK(values.marks.current == ui_model::shown_view_count(SettingsData{}) - 1);
  CHECK(std::string(std::get<SystemData>(values.data).device.serial) == "abc123");
  CHECK(std::string(std::get<SystemData>(values.data).device.model) == "I-10PSL-DE");
  CHECK(std::get<SystemData>(values.data).uptime_min == 125);
  CHECK(std::string(std::get<SystemData>(values.data).sensors) ==
        "Check CO2, PM2.5, T/RH, VOC, hPa");
}

TEST_CASE("Trend points beyond the plot range stay gaps", "[oneopenair][ui_manager]") {
  const auto value =
      GENERATE(32767.0f, 32767.4f, 32767.6f, 40000.0f, std::numeric_limits<float>::max());
  UIManager ui;
  show(ui, ui_model::View::Pm25Trend);
  const SensorData sample{.type = SensorType::PM, .pm = {.pm_25 = value}};
  ui.add_sample(sample, 0);
  ui.add_sample(sample, UIManager::bucket_ms(0));
  const auto update = ui.build_update({}, UIManager::bucket_ms(0));
  const auto &plot = std::get<TrendData>(update.values.data).plot;
  REQUIRE(plot.count == 1);
  CHECK(plot.points[0] == (value <= 32767.4f ? INT16_MAX : Plot::GAP));
}

TEST_CASE("PM trends apply count corrections separately to each raw history point",
          "[oneopenair][ui_manager][corrections]") {
  UIManager ui;
  show(ui, ui_model::View::Pm25Trend);
  constexpr auto BUCKET = UIManager::bucket_ms(0);
  ui.add_sample({.type = SensorType::PM, .pm = {.pm_25 = 100.0f, .pm_03_pc = 1000.0f}}, 0);
  ui.add_sample({.type = SensorType::PM, .pm = {.pm_25 = 100.0f, .pm_03_pc = 2000.0f}}, BUCKET);
  ui.add_sample({.type = SensorType::PM, .pm = {.pm_25 = 10.0f}}, 2 * BUCKET);
  ui.add_sample({.type = SensorType::PM, .pm = {.pm_03_pc = 1000.0f}}, 3 * BUCKET);
  ui.add_sample({.type = SensorType::Pressure}, 4 * BUCKET);

  CorrectionSettings corrections;
  corrections.pm25.correction = {.algorithm = Pm25CorrectionAlgorithm::Pms5003Batch,
                                 .scaling_factor = 0.02f,
                                 .intercept = 1.0f};
  auto update = build_corrected(ui, {}, corrections, true, 4 * BUCKET);
  auto plot = std::get<TrendData>(update.values.data).plot;
  REQUIRE(plot.count == 4);
  CHECK(plot.points[0] == 21);
  CHECK(plot.points[1] == 100); // This point's count-based candidate exceeds the batch threshold.
  CHECK(plot.points[2] == Plot::GAP);
  CHECK(plot.points[3] == Plot::GAP);

  corrections.pm25.correction.algorithm = Pm25CorrectionAlgorithm::CustomViaPm03Count;
  update = build_corrected(ui, {}, corrections, true, 4 * BUCKET);
  plot = std::get<TrendData>(update.values.data).plot;
  REQUIRE(plot.count == 4);
  CHECK(plot.points[0] == 21);
  CHECK(plot.points[1] == 41);
  CHECK(plot.points[2] == Plot::GAP);
  CHECK(plot.points[3] == Plot::GAP);

  update = build_corrected(ui, {}, corrections, false, 4 * BUCKET);
  plot = std::get<TrendData>(update.values.data).plot;
  REQUIRE(plot.count == 4);
  CHECK(plot.points[0] == 100);
  CHECK(plot.points[1] == 100);
  CHECK(plot.points[2] == 10);
  CHECK(plot.points[3] == Plot::GAP);
}

TEST_CASE("EPA trends use the raw humidity from the matching history point",
          "[oneopenair][ui_manager][corrections]") {
  UIManager ui;
  show(ui, ui_model::View::Pm25Trend);
  constexpr auto BUCKET = UIManager::bucket_ms(0);
  ui.add_sample({.type = SensorType::PM, .pm = {.pm_25 = 20.0f}}, 0);
  ui.add_sample({.type = SensorType::TempHum, .temp_hum = {.humidity = 50.0f}}, 0);
  ui.add_sample({.type = SensorType::PM, .pm = {.pm_25 = 20.0f}}, BUCKET);
  ui.add_sample({.type = SensorType::TempHum, .temp_hum = {.humidity = 70.0f}}, BUCKET);
  ui.add_sample({.type = SensorType::PM, .pm = {.pm_25 = 20.0f}}, 2 * BUCKET);
  ui.add_sample({.type = SensorType::Pressure}, 3 * BUCKET);

  Measures latest;
  latest.temp_hum_a.humidity = 0.0f;
  CorrectionSettings corrections;
  corrections.pm25.correction.algorithm = Pm25CorrectionAlgorithm::Epa2021;
  corrections.humidity.correction = {.algorithm = LinearCorrectionAlgorithm::Custom,
                                     .scaling_factor = 0.5f};
  const auto update = build_corrected(ui, latest, corrections, true, 3 * BUCKET);
  const auto &plot = std::get<TrendData>(update.values.data).plot;
  REQUIRE(plot.count == 3);
  CHECK(plot.points[0] == 12);
  CHECK(plot.points[1] == 10);
  CHECK(plot.points[2] == 20); // No historical humidity: shared EPA raw-PM fallback.
}

TEST_CASE("PM mass and count histories stay aligned after rollover",
          "[oneopenair][ui_manager][corrections]") {
  UIManager ui;
  show(ui, ui_model::View::Pm25Trend);
  constexpr auto BUCKET = UIManager::bucket_ms(0);
  for (int i = 0; i <= Trend::POINTS; ++i) {
    ui.add_sample(
        {.type = SensorType::PM, .pm = {.pm_25 = 200.0f, .pm_03_pc = static_cast<float>(i + 1)}},
        i * BUCKET);
  }
  ui.add_sample({.type = SensorType::Pressure}, (Trend::POINTS + 1) * BUCKET);
  CorrectionSettings corrections;
  corrections.pm25.correction.algorithm = Pm25CorrectionAlgorithm::CustomViaPm03Count;
  const auto update = build_corrected(ui, {}, corrections, true, (Trend::POINTS + 1) * BUCKET);
  const auto &plot = std::get<TrendData>(update.values.data).plot;
  REQUIRE(plot.count == Trend::POINTS);
  for (int i = 0; i < plot.count; ++i) {
    CHECK(plot.points[i] == i + 2);
  }
}

TEST_CASE("Temperature trends apply corrections before the unit",
          "[oneopenair][ui_manager][corrections]") {
  UIManager ui;
  show(ui, ui_model::View::TempTrend);
  const SensorData sample{.type = SensorType::TempHum, .temp_hum = {.temperature = 20.0f}};
  ui.add_sample(sample, 0);
  ui.add_sample(sample, UIManager::bucket_ms(0));
  SettingsData settings;
  settings.temperature_unit = TemperatureUnit::Fahrenheit;
  ui.set_settings(settings);
  CorrectionSettings corrections;
  corrections.temperature.correction = {
      .algorithm = LinearCorrectionAlgorithm::Custom, .scaling_factor = 1.0f, .intercept = 5.0f};
  const auto update = build_corrected(ui, {}, corrections, true, UIManager::bucket_ms(0));
  const auto &plot = std::get<TrendData>(update.values.data).plot;
  REQUIRE(plot.count == 1);
  CHECK(plot.points[0] == 770); // (20 + 5) °C = 77.0 °F
}

TEST_CASE("The Settings snapshot carries the carousel", "[oneopenair][ui_manager]") {
  UIManager ui;
  ui.handle_touch({TouchPad::Select, TouchAction::ShortPress});
  ui.handle_touch({TouchPad::Right, TouchAction::Pressed});
  ui.handle_touch({TouchPad::Select, TouchAction::ShortPress}); // open Display
  ui.handle_touch({TouchPad::Right, TouchAction::Pressed});
  ui.handle_touch({TouchPad::Right, TouchAction::Pressed});
  const DisplayUpdate update = ui.build_update({}, 0, ui_model::Redraw::Partial);
  const DisplayValues &values = update.values;
  CHECK(values.screen == Screen::Settings);
  CHECK(std::get<SettingsCarousel>(values.data).position == 2);
  CHECK(std::get<SettingsCarousel>(values.data).count == 12);
  CHECK(std::string(std::get<SettingsCarousel>(values.data).group) == "Display");
  CHECK(std::string(std::get<SettingsCarousel>(values.data).names[0]) == "Theme");
  CHECK(std::string(std::get<SettingsCarousel>(values.data).values[0]) == "Light");
  CHECK(std::string(std::get<SettingsCarousel>(values.data).names[1]) == "Layout");
  CHECK(std::string(std::get<SettingsCarousel>(values.data).values[1]) == "Full");
  CHECK(std::string(std::get<SettingsCarousel>(values.data).names[2]) == "Frontlight");
  CHECK(update.refresh.refresh == Refresh::Partial);
  CHECK(update.refresh.immediate);
}

TEST_CASE("The main Settings carousel has no group and Back is named Settings",
          "[oneopenair][ui_manager]") {
  UIManager ui;
  ui.handle_touch({TouchPad::Select, TouchAction::ShortPress});
  SettingsCarousel main = std::get<SettingsCarousel>(ui.build_update({}, 0).values.data);
  CHECK(std::string(main.group).empty());
  CHECK(main.count == 3);
  CHECK(std::string(main.names[0]) == "Maintenance");
  CHECK(std::string(main.names[1]) == "Exit");
  CHECK(std::string(main.names[2]) == "Display");

  ui.handle_touch({TouchPad::Left, TouchAction::Pressed});
  ui.handle_touch({TouchPad::Select, TouchAction::ShortPress}); // open Maintenance
  main = std::get<SettingsCarousel>(ui.build_update({}, 0).values.data);
  CHECK(std::string(main.group) == "Maintenance");
  CHECK(std::string(main.names[1]) == "Settings");
  CHECK(std::string(main.names[2]) == "CO2 calibration");
}

TEST_CASE("Touch test and Confirm snapshots carry their pages", "[oneopenair][ui_manager]") {
  UIManager ui;
  ui.handle_touch({TouchPad::Select, TouchAction::ShortPress});
  ui.handle_touch({TouchPad::Left, TouchAction::Pressed});
  ui.handle_touch({TouchPad::Select, TouchAction::ShortPress}); // open Maintenance
  ui.handle_touch({TouchPad::Right, TouchAction::Pressed});
  ui.handle_touch({TouchPad::Right, TouchAction::Pressed});
  ui.handle_touch({TouchPad::Right, TouchAction::Pressed});
  ui.handle_touch({TouchPad::Select, TouchAction::ShortPress}); // open Touch test
  ui.handle_touch({TouchPad::Left, TouchAction::Pressed});
  ui.handle_touch({TouchPad::Right, TouchAction::Pressed});
  ui.handle_touch({TouchPad::Right, TouchAction::Pressed});
  DisplayValues values = ui.build_update({}, 0).values;
  REQUIRE(values.screen == Screen::TouchTest);
  CHECK(std::get<TouchTestData>(values.data).counts[0] == 1);
  CHECK(std::get<TouchTestData>(values.data).counts[1] == 0);
  CHECK(std::get<TouchTestData>(values.data).counts[2] == 2);

  ui.handle_touch({TouchPad::Select, TouchAction::LongPress}); // back to Maintenance
  ui.handle_touch({TouchPad::Right, TouchAction::Pressed});
  ui.handle_touch({TouchPad::Select, TouchAction::ShortPress}); // open Reset settings
  ui.handle_touch({TouchPad::Right, TouchAction::Pressed});     // choose Yes
  values = ui.build_update({}, 0).values;
  REQUIRE(values.screen == Screen::Confirm);
  const ConfirmData &confirm = std::get<ConfirmData>(values.data);
  CHECK(std::string(confirm.group) == "Maintenance");
  CHECK(std::string(confirm.item) == "Reset settings");
  CHECK(std::string(confirm.question) == "Reset settings?");
  CHECK(confirm.yes);
}

TEST_CASE("Each plot span keeps its own trend", "[oneopenair][ui_manager]") {
  UIManager ui;
  show(ui, ui_model::View::Co2Trend);
  const uint64_t day_bucket = UIManager::bucket_ms(1);
  for (uint64_t t = 0; t <= day_bucket; t += UIManager::bucket_ms(0)) {
    ui.add_sample(co2_sample(800), t);
  }
  ui.add_sample(co2_sample(800), day_bucket);
  CHECK(std::get<TrendData>(ui.build_update({}, day_bucket).values.data).plot.count > 1);

  SettingsData settings;
  settings.plot_span = 24 * 60;
  ui.set_settings(settings);
  const DisplayValues day = ui.build_update({}, day_bucket).values;
  CHECK(std::get<TrendData>(day.data).plot.span_min == 24 * 60);
  REQUIRE(std::get<TrendData>(day.data).plot.count == 1);
  CHECK(std::get<TrendData>(day.data).plot.points[0] == 800);
}

TEST_CASE("Temperature trends follow the temperature unit", "[oneopenair][ui_manager]") {
  UIManager ui;
  show(ui, ui_model::View::TempTrend);
  SensorData sample{};
  sample.type = SensorType::TempHum;
  sample.temp_hum.temperature = 20.0f;
  sample.temp_hum.humidity = 40.0f;
  ui.add_sample(sample, 0);
  ui.add_sample(sample, UIManager::bucket_ms(0));
  SettingsData settings;
  settings.temperature_unit = TemperatureUnit::Fahrenheit;
  ui.set_settings(settings);
  const DisplayValues values = ui.build_update({}, UIManager::bucket_ms(0)).values;
  CHECK(values.style.fahrenheit);
  REQUIRE(std::get<TrendData>(values.data).plot.count == 1);
  CHECK(std::get<TrendData>(values.data).plot.points[0] == 680);
  CHECK(std::get<TrendData>(values.data).plot.axis_step == 2);
}

TEST_CASE("PM2.5 trends follow the PM2.5 unit", "[oneopenair][ui_manager]") {
  UIManager ui;
  show(ui, ui_model::View::Pm25Trend);
  SensorData sample{};
  sample.type = SensorType::PM;
  sample.pm.pm_25 = 35.0f;
  ui.add_sample(sample, 0);
  ui.add_sample(sample, UIManager::bucket_ms(0));
  SettingsData settings;
  settings.pm_standard = PmStandard::UsAqi;
  ui.set_settings(settings);
  const DisplayValues values = ui.build_update({}, UIManager::bucket_ms(0)).values;
  CHECK(values.style.us_aqi);
  REQUIRE(std::get<TrendData>(values.data).plot.count == 1);
  CHECK(std::get<TrendData>(values.data).plot.points[0] == air_quality::pm25_to_us_aqi(35.0f));
  CHECK(std::get<TrendData>(values.data).plot.axis_step == 10);
}

TEST_CASE("Summary and Score snapshots carry the GO IAQS score", "[oneopenair][ui_manager]") {
  UIManager ui;
  Measures readings{};
  readings.co2 = CO2Data{1100}; // sub-score 6
  readings.pm_a.pm_25 = 5.0f;   // sub-score 9
  DisplayUpdate update = ui.build_update(readings, 0);
  REQUIRE(std::holds_alternative<SummaryData>(update.values.data));
  CHECK(std::get<SummaryData>(update.values.data).iaqs_slot == ui_model::SLOT_NONE);
  CHECK(update.values.marks.count == ui_model::VIEW_COUNT - 1);

  SettingsData settings;
  settings.led_mode = LedMode::Iaqs;
  ui.set_settings(settings);
  update = ui.build_update(readings, 0);
  CHECK(update.values.marks.count == ui_model::VIEW_COUNT);
  const auto &summary = std::get<SummaryData>(update.values.data);
  CHECK(summary.iaqs_score == 6);
  CHECK(summary.iaqs_slot == ui_model::SLOT_PM25);

  ui.handle_touch({TouchPad::Right, TouchAction::Pressed});
  update = ui.build_update(readings, 0);
  CHECK(update.values.screen == Screen::Score);
  CHECK(update.values.marks.current == 1);
  const auto &score = std::get<ScoreData>(update.values.data);
  CHECK(score.score == 6);
  CHECK(score.pm25 == 9);
  CHECK(score.co2 == 6);

  // Settings that no longer show Score return Home to Summary.
  settings.led_mode = LedMode::Co2;
  ui.set_settings(settings);
  CHECK(ui.state().view == ui_model::View::Summary);
}

namespace {
Measures co2_reading(int ppm) {
  Measures m{};
  m.co2 = CO2Data{ppm};
  return m;
}
} // namespace

TEST_CASE("An unhealthy rise blinks Summary, then returns to the open view",
          "[oneopenair][ui_manager]") {
  using ui_model::Redraw;
  UIManager ui;
  ui.handle_touch({TouchPad::Right, TouchAction::Pressed}); // CO2 glance
  const ui_model::View open = ui.state().view;
  REQUIRE(open == ui_model::View::Co2);
  CHECK(ui.next_tick_ms() == UINT64_MAX);

  const Measures bad = co2_reading(2500);
  ui.check_alert(bad, 1000);
  CHECK(ui.state().view == ui_model::View::Summary);
  DisplayUpdate update = ui.build_update(bad, 1000);
  CHECK(update.values.screen == Screen::Summary);
  CHECK(std::get<SummaryData>(update.values.data).alert_inverted == ui_model::ALERT_CO2);
  CHECK(update.refresh.refresh == Refresh::Fast);
  CHECK(update.refresh.immediate);
  CHECK(ui.next_tick_ms() == 1000 + UIManager::ALERT_BLINK_MS);

  update = ui.build_update(bad, 1000 + UIManager::ALERT_BLINK_MS);
  CHECK(std::get<SummaryData>(update.values.data).alert_inverted == 0);
  CHECK(update.refresh.refresh == Refresh::Partial);
  CHECK(update.refresh.immediate);

  // Still unhealthy: no new rise, so the alert ends on time.
  ui.check_alert(bad, 5000);
  update = ui.build_update(bad, 1000 + UIManager::ALERT_MS);
  CHECK(update.values.screen == Screen::Co2Glance);
  CHECK(update.refresh.refresh == Refresh::Full);
  CHECK(ui.state().view == open);
  CHECK(ui.next_tick_ms() == UINT64_MAX);
}

TEST_CASE("No alert while it is off or away from Home, and a touch ends one",
          "[oneopenair][ui_manager]") {
  UIManager ui;
  SettingsData off;
  off.unhealthy_alert = false;
  ui.set_settings(off);
  ui.check_alert(co2_reading(2500), 0);
  CHECK(ui.next_tick_ms() == UINT64_MAX);
  ui.build_update(co2_reading(2500), 0);
  CHECK(ui.next_tick_ms() == UINT64_MAX);

  UIManager settings_open;
  settings_open.handle_touch({TouchPad::Select, TouchAction::ShortPress});
  settings_open.check_alert(co2_reading(2500), 0);
  settings_open.build_update(co2_reading(2500), 0);
  CHECK(settings_open.next_tick_ms() == UINT64_MAX);

  UIManager touched;
  touched.handle_touch({TouchPad::Right, TouchAction::Pressed}); // CO2 glance
  touched.check_alert(co2_reading(2500), 0);
  touched.build_update(co2_reading(2500), 0);
  // Right from the CO2 glance, the view that was open, after the alert ends.
  const ui_model::Result result = touched.handle_touch({TouchPad::Right, TouchAction::Pressed});
  CHECK(touched.state().view == ui_model::View::Pm25);
  CHECK(result.redraw == ui_model::Redraw::Fast);
  CHECK(touched.next_tick_ms() == UINT64_MAX);
}

TEST_CASE("The Calibration page counts down each second until the request",
          "[oneopenair][ui_manager]") {
  UIManager ui;
  ui.handle_touch({TouchPad::Select, TouchAction::ShortPress});
  ui.handle_touch({TouchPad::Left, TouchAction::Pressed});
  ui.handle_touch({TouchPad::Select, TouchAction::ShortPress}); // Maintenance
  ui.handle_touch({TouchPad::Right, TouchAction::Pressed});
  ui.handle_touch({TouchPad::Select, TouchAction::ShortPress}); // Confirm
  ui.handle_touch({TouchPad::Right, TouchAction::Pressed});
  const ui_model::Result result = ui.handle_touch({TouchPad::Select, TouchAction::ShortPress});
  REQUIRE(result.calibration == ui_model::CalibrationAction::Start);
  ui.set_calibration(CalibrationPhase::Waiting, 1000 + ui_model::CALIBRATION_DELAY_MS);

  DisplayValues values = ui.build_update({}, 1000).values;
  REQUIRE(values.screen == Screen::Calibration);
  CHECK(std::get<CalibrationData>(values.data).phase == CalibrationPhase::Waiting);
  CHECK(std::get<CalibrationData>(values.data).seconds_left == 60);
  CHECK(ui.next_tick_ms() == 2000);
  values = ui.build_update({}, 2500).values;
  CHECK(std::get<CalibrationData>(values.data).seconds_left == 59);
  CHECK(ui.next_tick_ms() == 3000);

  ui.set_calibration(CalibrationPhase::Done);
  values = ui.build_update({}, 70000).values;
  CHECK(std::get<CalibrationData>(values.data).phase == CalibrationPhase::Done);
  CHECK(ui.next_tick_ms() == UINT64_MAX);
}
