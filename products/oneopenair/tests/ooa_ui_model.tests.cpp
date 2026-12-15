/**
 * AirGradient OneOpenAir — UI model tests
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include <catch2/catch_test_macros.hpp>

#include <string>

#include <string>

#include "ui/ooa_ui_model.h"

using ui_model::Input;
using ui_model::Page;
using ui_model::Redraw;
using ui_model::View;

TEST_CASE("Home: left and right step through the views and wrap around", "[oneopenair][ui_model]") {
  ui_model::State state;
  REQUIRE(state.view == View::Summary);

  const View order[] = {View::Co2,       View::Pm25,    View::Co2Trend, View::Pm25Trend,
                        View::TempTrend, View::RhTrend, View::System,   View::Summary};
  for (const View view : order) {
    CHECK(ui_model::handle(state, Input::Right).redraw == Redraw::Fast);
    CHECK(state.view == view);
  }

  CHECK(ui_model::handle(state, Input::Left).redraw == Redraw::Fast);
  CHECK(state.view == View::System);
  ui_model::handle(state, Input::Right);
  CHECK(state.view == View::Summary);
}

TEST_CASE("Home: hold goes back to Summary with a full refresh", "[oneopenair][ui_model]") {
  ui_model::State state;
  ui_model::handle(state, Input::Right);
  CHECK(ui_model::handle(state, Input::Hold).redraw == Redraw::Full);
  CHECK(state.view == View::Summary);
}

TEST_CASE("Settings: middle opens the carousel at Exit and closes it there",
          "[oneopenair][ui_model]") {
  ui_model::State state;
  ui_model::handle(state, Input::Right);
  CHECK(ui_model::handle(state, Input::Middle).redraw == Redraw::Fast);
  CHECK(state.page == Page::Settings);
  CHECK(state.item == 0);

  // Left and right scroll and wrap around without changing a value.
  CHECK(ui_model::handle(state, Input::Left).redraw == Redraw::Partial);
  CHECK(state.item == ui_model::item_count(ui_model::Group::Main) - 1);
  ui_model::handle(state, Input::Right);
  CHECK(state.item == 0);

  const ui_model::Result exit = ui_model::handle(state, Input::Middle);
  CHECK(exit.redraw == Redraw::Fast);
  CHECK_FALSE(exit.settings_changed);
  CHECK(state.page == Page::Home);
  CHECK(state.view == View::Co2); // the Home view is kept

  ui_model::handle(state, Input::Middle);
  CHECK(ui_model::handle(state, Input::Hold).redraw == Redraw::Fast);
  CHECK(state.page == Page::Home);
}

TEST_CASE("Settings: groups open at Back and Back returns to the group's item",
          "[oneopenair][ui_model]") {
  using ui_model::Group;
  using ui_model::Item;
  ui_model::State state;
  ui_model::handle(state, Input::Middle);
  CHECK(std::string(ui_model::group_name(state.group)).empty());
  ui_model::handle(state, Input::Right);
  REQUIRE(ui_model::item_at(state.group, state.item) == Item::Display);

  const ui_model::Result open = ui_model::handle(state, Input::Middle);
  CHECK(open.redraw == Redraw::Fast);
  CHECK_FALSE(open.settings_changed);
  CHECK(state.group == Group::Display);
  CHECK(ui_model::item_at(state.group, state.item) == Item::Back);
  CHECK(std::string(ui_model::group_name(state.group)) == "Display");
  CHECK(ui_model::item_count(Group::Display) == 12);

  ui_model::handle(state, Input::Middle);
  CHECK(state.group == Group::Main);
  CHECK(ui_model::item_at(state.group, state.item) == Item::Display);

  // Settings opens again at the main items after a hold from a group.
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Hold);
  ui_model::handle(state, Input::Middle);
  CHECK(state.group == Group::Main);
  CHECK(state.item == 0);
}

TEST_CASE("Maintenance: Touch test counts touches and Hold returns to the group",
          "[oneopenair][ui_model]") {
  using ui_model::Group;
  using ui_model::Item;
  ui_model::State state;
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Left);
  REQUIRE(ui_model::item_at(state.group, state.item) == Item::Maintenance);
  ui_model::handle(state, Input::Middle);
  CHECK(state.group == Group::Maintenance);
  CHECK(std::string(ui_model::group_name(state.group)) == "Maintenance");
  ui_model::handle(state, Input::Right);
  ui_model::handle(state, Input::Right);
  ui_model::handle(state, Input::Right);
  REQUIRE(ui_model::item_at(state.group, state.item) == Item::TouchTest);
  CHECK(std::string(ui_model::item_value(Item::TouchTest, state.settings)) == "Open");

  CHECK(ui_model::handle(state, Input::Middle).redraw == Redraw::Fast);
  CHECK(state.page == Page::TouchTest);
  CHECK(ui_model::handle(state, Input::Left).redraw == Redraw::Partial);
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Right);
  CHECK(state.touch_counts[0] == 1);
  CHECK(state.touch_counts[1] == 2);
  CHECK(state.touch_counts[2] == 1);

  CHECK(ui_model::handle(state, Input::Hold).redraw == Redraw::Fast);
  CHECK(state.page == Page::Settings);
  CHECK(ui_model::item_at(state.group, state.item) == Item::TouchTest);

  // Opening it again starts from zero.
  ui_model::handle(state, Input::Middle);
  CHECK(state.touch_counts[1] == 0);
  ui_model::handle(state, Input::Hold);

  // Back returns to the main items at Maintenance.
  ui_model::handle(state, Input::Right);
  ui_model::handle(state, Input::Right);
  REQUIRE(ui_model::item_at(state.group, state.item) == Item::Back);
  ui_model::handle(state, Input::Middle);
  CHECK(state.group == Group::Main);
  CHECK(ui_model::item_at(state.group, state.item) == Item::Maintenance);
}

TEST_CASE("Maintenance: Reset settings asks first and resets only on Yes",
          "[oneopenair][ui_model]") {
  using ui_model::Item;
  ui_model::State state;
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Left);
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Left);
  REQUIRE(ui_model::item_at(state.group, state.item) == Item::ResetSettings);

  ui_model::handle(state, Input::Middle);
  CHECK(state.page == Page::Confirm);
  CHECK_FALSE(state.confirm_yes); // No is chosen first
  ui_model::Result r = ui_model::handle(state, Input::Middle);
  CHECK(state.page == Page::Settings);
  CHECK_FALSE(r.reset_settings);

  ui_model::handle(state, Input::Middle);
  CHECK(ui_model::handle(state, Input::Right).redraw == Redraw::Partial);
  CHECK(state.confirm_yes);
  ui_model::handle(state, Input::Left);
  CHECK_FALSE(state.confirm_yes);
  ui_model::handle(state, Input::Right);
  r = ui_model::handle(state, Input::Middle);
  CHECK(r.reset_settings);
  CHECK_FALSE(r.settings_changed);
  CHECK(r.redraw == Redraw::Fast);
  CHECK(state.page == Page::Settings);

  // Hold leaves the Confirm page for Home without resetting.
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Right);
  r = ui_model::handle(state, Input::Hold);
  CHECK_FALSE(r.reset_settings);
  CHECK(state.page == Page::Home);
}

TEST_CASE("Settings: middle steps the centre item to its next value", "[oneopenair][ui_model]") {
  using ui_model::Item;
  ui_model::State state;
  ui_model::handle(state, Input::Middle);
  auto select = [&](Item item) {
    while (ui_model::item_at(state.group, state.item) != item) {
      ui_model::handle(state, Input::Right);
    }
  };
  select(Item::Display);
  ui_model::handle(state, Input::Middle);

  select(Item::Frontlight);
  CHECK(std::string(ui_model::item_value(Item::Frontlight, state.settings)) == "High");
  const ui_model::Result r = ui_model::handle(state, Input::Middle);
  CHECK(r.redraw == Redraw::Partial);
  CHECK(r.settings_changed);
  CHECK(std::string(ui_model::item_value(Item::Frontlight, state.settings)) == "Off");
  ui_model::handle(state, Input::Middle);
  CHECK(std::string(ui_model::item_value(Item::Frontlight, state.settings)) == "Low");

  select(Item::TempUnit);
  ui_model::handle(state, Input::Middle);
  CHECK(state.settings.temperature_unit == TemperatureUnit::Fahrenheit);
  CHECK(std::string(ui_model::item_value(Item::TempUnit, state.settings)) == "\xc2\xb0"
                                                                             "F");

  select(Item::PmUnit);
  CHECK(std::string(ui_model::item_value(Item::PmUnit, state.settings)) == "\xc2\xb5g/m\xc2\xb3");
  ui_model::handle(state, Input::Middle);
  CHECK(state.settings.pm_standard == PmStandard::UsAqi);
  CHECK(std::string(ui_model::item_value(Item::PmUnit, state.settings)) == "US AQI");

  select(Item::Refresh);
  CHECK(std::string(ui_model::item_value(Item::Refresh, state.settings)) == "5 s");
  for (size_t i = 0; i < DISPLAY_REFRESH_SECONDS.size(); ++i) {
    ui_model::handle(state, Input::Middle);
  }
  CHECK(std::string(ui_model::item_value(Item::Refresh, state.settings)) == "5 s");

  select(Item::PlotSpan);
  ui_model::handle(state, Input::Middle);
  CHECK(std::string(ui_model::item_value(Item::PlotSpan, state.settings)) == "24 h");
  CHECK(std::string(ui_model::item_value(Item::Exit, state.settings)).empty());
}

TEST_CASE("Sensor status names the sensors without a valid reading", "[oneopenair][ui_model]") {
  Measures readings;
  readings.co2.co2 = 600;
  readings.pm_a.pm_25 = 5.0f;
  readings.temp_hum_a.temperature = 22.0f;
  readings.temp_hum_a.humidity = 40.0f;
  readings.tvoc_nox.tvoc_raw = 30000;
  readings.pressure.pressure = 1013.0f;
  char status[48];
  ui_model::sensor_status(status, sizeof(status), readings);
  CHECK(std::string(status) == "All OK");

  readings.pm_a.pm_25 = MeasuresInvalid::PM;
  ui_model::sensor_status(status, sizeof(status), readings);
  CHECK(std::string(status) == "Check PM2.5");

  readings.pressure.pressure = MeasuresInvalid::PRESSURE;
  ui_model::sensor_status(status, sizeof(status), readings);
  CHECK(std::string(status) == "Check PM2.5, hPa");
}

TEST_CASE("Air quality categories have display names", "[oneopenair][ui_model]") {
  using air_quality::Co2Category;
  using air_quality::UsAqiCategory;
  CHECK(std::string(ui_model::level_name(Co2Category::Excellent)) == "Excellent");
  CHECK(std::string(ui_model::level_name(Co2Category::NotIdeal)) == "Not ideal");
  CHECK(std::string(ui_model::level_name(Co2Category::VeryUnhealthy)) == "Very unhealthy");
  CHECK(std::string(ui_model::level_name(Co2Category::Invalid)).empty());
  CHECK(std::string(ui_model::level_name(UsAqiCategory::Good)) == "Good");
  CHECK(std::string(ui_model::level_name(UsAqiCategory::UnhealthySensitive)) ==
        "Unhealthy (sensitive)");
  CHECK(std::string(ui_model::level_name(UsAqiCategory::Hazardous)) == "Hazardous");
  CHECK(std::string(ui_model::level_name(UsAqiCategory::Invalid)).empty());
}

TEST_CASE("Settings: Theme switches between Light and Dark with a full refresh",
          "[oneopenair][ui_model]") {
  using ui_model::Item;
  ui_model::State state;
  state.page = Page::Settings;
  state.group = ui_model::Group::Display;
  while (ui_model::item_at(state.group, state.item) != Item::Theme) {
    ui_model::handle(state, Input::Right);
  }
  CHECK(std::string(ui_model::item_value(Item::Theme, state.settings)) == "Light");
  const ui_model::Result r = ui_model::handle(state, Input::Middle);
  CHECK(r.redraw == Redraw::Full);
  CHECK(r.settings_changed);
  CHECK(state.settings.display_theme == DisplayTheme::Dark);
  CHECK(std::string(ui_model::item_value(Item::Theme, state.settings)) == "Dark");
  ui_model::handle(state, Input::Middle);
  CHECK(state.settings.display_theme == DisplayTheme::Light);
}

TEST_CASE("Settings: LED bar and LED brightness step through their choices",
          "[oneopenair][ui_model]") {
  using ui_model::Item;
  ui_model::State state;
  state.page = Page::Settings;
  state.group = ui_model::Group::Display;
  auto step = [&](Item item) {
    while (ui_model::item_at(state.group, state.item) != item) {
      ui_model::handle(state, Input::Right);
    }
    const ui_model::Result r = ui_model::handle(state, Input::Middle);
    CHECK(r.settings_changed);
    return std::string(ui_model::item_value(item, state.settings));
  };
  CHECK(std::string(ui_model::item_value(Item::LedMode, state.settings)) == "CO2");
  CHECK(step(Item::LedMode) == "PM2.5");
  CHECK(state.settings.led_mode == LedMode::Pm);
  CHECK(step(Item::LedMode) == "GO IAQS");
  CHECK(step(Item::LedMode) == "Off");
  CHECK(step(Item::LedMode) == "CO2");

  CHECK(std::string(ui_model::item_value(Item::LedBrightness, state.settings)) == "Max");
  CHECK(step(Item::LedBrightness) == "Low");
  CHECK(state.settings.led_bar_brightness == 20);
  CHECK(step(Item::LedBrightness) == "Med");
  CHECK(step(Item::LedBrightness) == "High");
  state.settings.led_bar_brightness = 40;
  CHECK(std::string(ui_model::item_value(Item::LedBrightness, state.settings)) == "Custom");
  CHECK(step(Item::LedBrightness) == "Med");
}

TEST_CASE("Home: Score is shown only while the LED bar shows GO IAQS", "[oneopenair][ui_model]") {
  ui_model::State state;
  CHECK_FALSE(ui_model::view_shown(View::Score, state.settings));
  CHECK(ui_model::shown_view_count(state.settings) == ui_model::VIEW_COUNT - 1);
  ui_model::handle(state, Input::Right);
  CHECK(state.view == View::Co2);
  CHECK(ui_model::view_position(View::Co2, state.settings) == 1);

  state.settings.led_mode = LedMode::Iaqs;
  CHECK(ui_model::shown_view_count(state.settings) == ui_model::VIEW_COUNT);
  CHECK(ui_model::view_position(View::Co2, state.settings) == 2);
  ui_model::handle(state, Input::Left);
  CHECK(state.view == View::Score);
  ui_model::handle(state, Input::Left);
  CHECK(state.view == View::Summary);

  // Changing the LED mode away from GO IAQS leaves the Score view.
  ui_model::handle(state, Input::Right);
  REQUIRE(state.view == View::Score);
  ui_model::handle(state, Input::Middle);
  state.group = ui_model::Group::Display;
  while (ui_model::item_at(state.group, state.item) != ui_model::Item::LedMode) {
    ui_model::handle(state, Input::Right);
  }
  ui_model::handle(state, Input::Middle);
  CHECK(state.settings.led_mode == LedMode::Off);
  CHECK(state.view == View::Summary);
}

TEST_CASE("GO IAQS scores come from the valid readings", "[oneopenair][ui_model]") {
  Measures m{};
  ui_model::GoIaqs iaqs = ui_model::goiaqs(m);
  CHECK(iaqs.score == air_quality::INVALID_GOIAQS);
  m.co2 = CO2Data{1100};
  m.pm_a.pm_25 = 5.0f;
  iaqs = ui_model::goiaqs(m);
  CHECK(iaqs.co2 == 6);
  CHECK(iaqs.pm25 == 9);
  CHECK(iaqs.score == 6);
  CHECK(std::string(ui_model::level_name(air_quality::goiaqs_to_category(6))) == "Moderate");
}

TEST_CASE("The GO IAQS score takes the Summary column of the better reading",
          "[oneopenair][ui_model]") {
  using ui_model::GoIaqs;
  constexpr int NONE = air_quality::INVALID_GOIAQS;
  CHECK(ui_model::goiaqs_summary_slot(GoIaqs{NONE, NONE, NONE}, ui_model::SLOT_CO2) ==
        ui_model::SLOT_NONE);
  CHECK(ui_model::goiaqs_summary_slot(GoIaqs{9, 6, 6}, ui_model::SLOT_NONE) == ui_model::SLOT_PM25);
  CHECK(ui_model::goiaqs_summary_slot(GoIaqs{5, 8, 5}, ui_model::SLOT_NONE) == ui_model::SLOT_CO2);
  // A missing reading counts as best: the score takes its column.
  CHECK(ui_model::goiaqs_summary_slot(GoIaqs{NONE, 8, 8}, ui_model::SLOT_NONE) ==
        ui_model::SLOT_PM25);
  CHECK(ui_model::goiaqs_summary_slot(GoIaqs{8, NONE, 8}, ui_model::SLOT_NONE) ==
        ui_model::SLOT_CO2);
  // A tie keeps the previous column, else PM2.5.
  CHECK(ui_model::goiaqs_summary_slot(GoIaqs{7, 7, 6}, ui_model::SLOT_CO2) == ui_model::SLOT_CO2);
  CHECK(ui_model::goiaqs_summary_slot(GoIaqs{7, 7, 6}, ui_model::SLOT_NONE) == ui_model::SLOT_PM25);
}

TEST_CASE("Display: Layout asks first and switches only on Yes", "[oneopenair][ui_model]") {
  using ui_model::Item;
  ui_model::State state;
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Right);
  ui_model::handle(state, Input::Middle); // Display
  while (ui_model::item_at(state.group, state.item) != Item::Layout) {
    ui_model::handle(state, Input::Right);
  }
  CHECK(std::string(ui_model::item_value(Item::Layout, state.settings)) == "Full");

  ui_model::Result result = ui_model::handle(state, Input::Middle);
  CHECK(state.page == ui_model::Page::Confirm);
  CHECK(state.confirm_item == Item::Layout);
  CHECK_FALSE(state.confirm_yes);
  CHECK(result.redraw == Redraw::Fast);
  CHECK(std::string(ui_model::confirm_question(Item::Layout, state.settings)) ==
        "Switch to Simple layout?");
  CHECK(std::string(ui_model::confirm_detail(Item::Layout, state.settings)) ==
        "Less text, larger figures.");

  // No keeps the layout.
  result = ui_model::handle(state, Input::Middle);
  CHECK(state.page == ui_model::Page::Settings);
  CHECK_FALSE(result.settings_changed);
  CHECK(state.settings.display_layout == DisplayLayout::Full);

  // Yes switches it and asks for a fast refresh.
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Right);
  result = ui_model::handle(state, Input::Middle);
  CHECK(state.page == ui_model::Page::Settings);
  CHECK(result.settings_changed);
  CHECK_FALSE(result.reset_settings);
  CHECK(result.redraw == Redraw::Fast);
  CHECK(state.settings.display_layout == DisplayLayout::Simple);
  CHECK(std::string(ui_model::item_value(Item::Layout, state.settings)) == "Simple");
  CHECK(std::string(ui_model::confirm_question(Item::Layout, state.settings)) ==
        "Switch to Full layout?");
}

TEST_CASE("Display: Pad LEDs and Unhealthy alert step through their values",
          "[oneopenair][ui_model]") {
  using ui_model::Item;
  ui_model::State state;
  CHECK(std::string(ui_model::item_value(Item::PadLeds, state.settings)) == "Always on");
  CHECK(std::string(ui_model::item_value(Item::Alert, state.settings)) == "On");
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Right);
  ui_model::handle(state, Input::Middle); // Display
  while (ui_model::item_at(state.group, state.item) != Item::PadLeds) {
    ui_model::handle(state, Input::Right);
  }
  const char *expected[] = {"10 s", "30 s", "60 s", "Always on"};
  for (const char *value : expected) {
    const ui_model::Result r = ui_model::handle(state, Input::Middle);
    CHECK(r.settings_changed);
    CHECK(r.redraw == Redraw::Partial);
    CHECK(std::string(ui_model::item_value(Item::PadLeds, state.settings)) == value);
  }
  ui_model::handle(state, Input::Right);
  REQUIRE(ui_model::item_at(state.group, state.item) == Item::Alert);
  ui_model::handle(state, Input::Middle);
  CHECK_FALSE(state.settings.unhealthy_alert);
  CHECK(std::string(ui_model::item_value(Item::Alert, state.settings)) == "Off");
}

TEST_CASE("Maintenance: CO2 ABC steps through its periods in order", "[oneopenair][ui_model]") {
  using ui_model::Item;
  ui_model::State state;
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Left);
  ui_model::handle(state, Input::Middle); // Maintenance
  ui_model::handle(state, Input::Right);
  ui_model::handle(state, Input::Right);
  REQUIRE(ui_model::item_at(state.group, state.item) == Item::Co2Abc);
  CHECK(std::string(ui_model::item_value(Item::Co2Abc, state.settings)) == "8 days");
  const char *expected[] = {"30 days", "90 days", "180 days", "Off", "1 day", "8 days"};
  for (const char *value : expected) {
    CHECK(ui_model::handle(state, Input::Middle).settings_changed);
    CHECK(std::string(ui_model::item_value(Item::Co2Abc, state.settings)) == value);
  }
  CHECK(state.settings.co2_abc_days == 8);

  // A period set elsewhere shows as Custom and steps to the first choice.
  state.settings.co2_abc_days = 15;
  CHECK(std::string(ui_model::item_value(Item::Co2Abc, state.settings)) == "Custom");
  ui_model::handle(state, Input::Middle);
  CHECK(state.settings.co2_abc_days == 1);
}

TEST_CASE("Maintenance: CO2 calibration asks first, then counts down until cancelled",
          "[oneopenair][ui_model]") {
  using ui_model::CalibrationAction;
  using ui_model::Item;
  ui_model::State state;
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Left);
  ui_model::handle(state, Input::Middle); // Maintenance
  ui_model::handle(state, Input::Right);
  REQUIRE(ui_model::item_at(state.group, state.item) == Item::Co2Calibration);
  CHECK(std::string(ui_model::item_value(Item::Co2Calibration, state.settings)) == "Open");

  ui_model::handle(state, Input::Middle);
  CHECK(state.page == Page::Confirm);
  CHECK(std::string(ui_model::confirm_question(Item::Co2Calibration, state.settings)) ==
        "Calibrate CO2?");
  // No returns to the group without starting.
  ui_model::Result r = ui_model::handle(state, Input::Middle);
  CHECK(state.page == Page::Settings);
  CHECK(r.calibration == CalibrationAction::None);

  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Right);
  r = ui_model::handle(state, Input::Middle);
  CHECK(state.page == Page::Calibration);
  CHECK(state.calibration == CalibrationPhase::Waiting);
  CHECK(r.calibration == CalibrationAction::Start);
  CHECK(r.redraw == Redraw::Fast);
  CHECK_FALSE(r.settings_changed);

  // Left and right do nothing; middle cancels while it is still waiting.
  CHECK(ui_model::handle(state, Input::Left).redraw == Redraw::None);
  r = ui_model::handle(state, Input::Middle);
  CHECK(state.page == Page::Settings);
  CHECK(ui_model::item_at(state.group, state.item) == Item::Co2Calibration);
  CHECK(r.calibration == CalibrationAction::Cancel);

  // Once requested, leaving does not cancel it; Hold returns Home.
  ui_model::handle(state, Input::Middle);
  ui_model::handle(state, Input::Right);
  ui_model::handle(state, Input::Middle);
  state.calibration = CalibrationPhase::Running;
  r = ui_model::handle(state, Input::Hold);
  CHECK(state.page == Page::Home);
  CHECK(r.calibration == CalibrationAction::None);
}

TEST_CASE("Calibration results map to their phases", "[oneopenair][ui_model]") {
  CHECK(ui_model::calibration_result(0) == CalibrationPhase::Done);
  CHECK(ui_model::calibration_result(1) == CalibrationPhase::Unsupported);
  CHECK(ui_model::calibration_result(2) == CalibrationPhase::Failed);
  CHECK(ui_model::calibration_result(9) == CalibrationPhase::Failed);
}

TEST_CASE("Unhealthy rises report each metric once as it turns unhealthy",
          "[oneopenair][ui_model]") {
  ui_model::UnhealthyLevels levels;
  Measures m{};
  m.co2 = CO2Data{2000}; // To be avoided
  m.pm_a.pm_25 = 50.0f;  // US AQI 137: sensitive groups
  CHECK(ui_model::unhealthy_rises(levels, m) == 0);
  m.co2 = CO2Data{2001}; // Unhealthy
  CHECK(ui_model::unhealthy_rises(levels, m) == ui_model::ALERT_CO2);
  CHECK(ui_model::unhealthy_rises(levels, m) == 0); // still unhealthy: no new rise
  m.pm_a.pm_25 = 60.0f;                             // US AQI 153: unhealthy
  CHECK(ui_model::unhealthy_rises(levels, m) == ui_model::ALERT_PM25);

  // A missing reading keeps the last state.
  Measures missing{};
  CHECK(ui_model::unhealthy_rises(levels, missing) == 0);
  CHECK(levels.co2);
  CHECK(levels.pm25);

  // Back to healthy, then unhealthy again: a new rise.
  m.co2 = CO2Data{900};
  m.pm_a.pm_25 = 5.0f;
  CHECK(ui_model::unhealthy_rises(levels, m) == 0);
  m.co2 = CO2Data{2500};
  m.pm_a.pm_25 = 100.0f;
  CHECK(ui_model::unhealthy_rises(levels, m) == (ui_model::ALERT_CO2 | ui_model::ALERT_PM25));
}
