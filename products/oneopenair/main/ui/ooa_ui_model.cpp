/**
 * AirGradient OneOpenAir — UI model
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "ooa_ui_model.h"

#include <cstdio>
#include <cstring>

#include "services/sensor_manager.h"

namespace ui_model {
namespace {

constexpr std::array<const char *, FRONTLIGHT_LEVELS.size()> FRONTLIGHT_NAMES{"Off", "Low", "Med",
                                                                              "High"};
constexpr std::array<const char *, DISPLAY_REFRESH_SECONDS.size()> REFRESH_NAMES{"5 s", "15 s",
                                                                                 "30 s", "60 s"};
constexpr std::array<const char *, PLOT_SPAN_MINUTES.size()> PLOT_SPAN_NAMES{"1 h", "24 h", "7 d"};
constexpr std::array<const char *, LED_BAR_LEVELS.size()> LED_BAR_LEVEL_NAMES{"Low", "Med", "High",
                                                                              "Max"};
constexpr std::array<const char *, PAD_LED_TIMEOUT_SECONDS.size()> PAD_LED_NAMES{
    "Always on", "10 s", "30 s", "60 s"};
constexpr std::array<const char *, CO2_ABC_DAYS.size()> ABC_NAMES{"1 day",   "8 days",   "30 days",
                                                                  "90 days", "180 days", "Off"};
// LED modes in the order the LED bar item steps through them.
constexpr std::array<LedMode, 4> LED_MODE_ORDER{LedMode::Off, LedMode::Co2, LedMode::Pm,
                                                LedMode::Iaqs};

constexpr std::array<Item, 3> MAIN_ITEMS{Item::Exit, Item::Display, Item::Maintenance};
constexpr std::array<Item, 12> DISPLAY_ITEMS{Item::Back,       Item::Theme,   Item::Layout,
                                             Item::Frontlight, Item::LedMode, Item::LedBrightness,
                                             Item::PadLeds,    Item::Alert,   Item::TempUnit,
                                             Item::PmUnit,     Item::Refresh, Item::PlotSpan};
constexpr std::array<Item, 5> MAINTENANCE_ITEMS{Item::Back, Item::Co2Calibration, Item::Co2Abc,
                                                Item::TouchTest, Item::ResetSettings};

template <size_t N> int index_of(const std::array<Item, N> &items, Item item) {
  for (size_t i = 0; i < N; ++i) {
    if (items[i] == item) {
      return static_cast<int>(i);
    }
  }
  return 0;
}

LedMode next_led_mode(LedMode mode) {
  for (size_t i = 0; i < LED_MODE_ORDER.size(); ++i) {
    if (LED_MODE_ORDER[i] == mode) {
      return LED_MODE_ORDER[(i + 1) % LED_MODE_ORDER.size()];
    }
  }
  return LED_MODE_ORDER[0];
}

const char *led_mode_name(LedMode mode) {
  switch (mode) {
  case LedMode::Co2:
    return "CO2";
  case LedMode::Pm:
    return "PM2.5";
  case LedMode::Iaqs:
    return "GO IAQS";
  case LedMode::Off:
    break;
  }
  return "Off";
}

// The next view shown offset steps (1 or -1) from view, wrapping around.
View step_view(View view, int offset, const SettingsData &settings) {
  int next = static_cast<int>(view);
  do {
    next = (next + offset + VIEW_COUNT) % VIEW_COUNT;
  } while (!view_shown(static_cast<View>(next), settings));
  return static_cast<View>(next);
}

// Index of value in choices, or -1.
template <size_t N> int choice_index(int value, const std::array<int, N> &choices) {
  for (size_t i = 0; i < N; ++i) {
    if (choices[i] == value) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

// b after a, a after anything else.
template <typename T> T other(T value, T a, T b) { return value == a ? b : a; }

// The smallest choice above value; the first choice after the largest. The
// choices are in ascending order.
template <size_t N> int next_choice(int value, const std::array<int, N> &choices) {
  for (const int choice : choices) {
    if (choice > value) {
      return choice;
    }
  }
  return choices[0];
}

// The choice after value in list order, wrapping around; the first choice
// when value is not one of them.
template <size_t N> int next_in_order(int value, const std::array<int, N> &choices) {
  const int index = choice_index(value, choices);
  return choices[static_cast<size_t>(index + 1) % N];
}

// Name of value in names, or fallback when value is not one of the choices.
template <size_t N>
const char *choice_name(int value, const std::array<int, N> &choices,
                        const std::array<const char *, N> &names, const char *fallback) {
  const int index = choice_index(value, choices);
  return index < 0 ? fallback : names[static_cast<size_t>(index)];
}

Result handle_home(State &state, Input input) {
  switch (input) {
  case Input::Left:
    state.view = step_view(state.view, -1, state.settings);
    return {Redraw::Fast};
  case Input::Right:
    state.view = step_view(state.view, 1, state.settings);
    return {Redraw::Fast};
  case Input::Middle:
    state.page = Page::Settings;
    state.group = Group::Main;
    state.item = 0;
    return {Redraw::Fast};
  case Input::Hold:
    state.view = View::Summary;
    return {Redraw::Full};
  }
  return {};
}

// Touch test counter of a pad: left, middle, right.
int touch_test_pad(Input input) {
  switch (input) {
  case Input::Left:
    return 0;
  case Input::Middle:
    return 1;
  default:
    return 2;
  }
}

Result handle_touch_test(State &state, Input input) {
  if (input == Input::Hold) {
    state.page = Page::Settings;
    return {Redraw::Fast};
  }
  ++state.touch_counts[touch_test_pad(input)];
  return {Redraw::Partial};
}

Result handle_confirm(State &state, Input input) {
  switch (input) {
  case Input::Left:
  case Input::Right:
    state.confirm_yes = input == Input::Right;
    return {Redraw::Partial};
  case Input::Hold:
    state.page = Page::Home;
    return {Redraw::Fast};
  case Input::Middle:
    break;
  }
  state.page = Page::Settings;
  Result r{Redraw::Fast};
  if (!state.confirm_yes) {
    return r;
  }
  if (state.confirm_item == Item::ResetSettings) {
    r.reset_settings = true;
  } else if (state.confirm_item == Item::Layout) {
    DisplayLayout &layout = state.settings.display_layout;
    layout = other(layout, DisplayLayout::Full, DisplayLayout::Simple);
    r.settings_changed = true;
  } else if (state.confirm_item == Item::Co2Calibration) {
    state.page = Page::Calibration;
    state.calibration = CalibrationPhase::Waiting;
    r.calibration = CalibrationAction::Start;
  }
  return r;
}

Result handle_calibration(State &state, Input input) {
  Result r;
  switch (input) {
  case Input::Left:
  case Input::Right:
    return r;
  case Input::Middle:
    state.page = Page::Settings;
    break;
  case Input::Hold:
    state.page = Page::Home;
    break;
  }
  r.redraw = Redraw::Fast;
  if (state.calibration == CalibrationPhase::Waiting) {
    r.calibration = CalibrationAction::Cancel;
  }
  return r;
}

// Opens the group of the centre main item at its first item.
void open_group(State &state) {
  Group group = Group::Maintenance;
  if (item_at(state.group, state.item) == Item::Display) {
    group = Group::Display;
  }
  state.group = group;
  state.item = 0;
}

// Returns to the main items, on the item that opened the group.
void close_group(State &state) {
  Item opener = Item::Maintenance;
  if (state.group == Group::Display) {
    opener = Item::Display;
  }
  state.item = index_of(MAIN_ITEMS, opener);
  state.group = Group::Main;
}

void open_touch_test(State &state) {
  state.page = Page::TouchTest;
  for (int &count : state.touch_counts) {
    count = 0;
  }
}

// Asks about the centre item, with No chosen first.
void open_confirm(State &state) {
  state.page = Page::Confirm;
  state.confirm_item = item_at(state.group, state.item);
  state.confirm_yes = false;
}

// Steps a Display item to its next value. A LED mode without the open view
// returns Home to Summary.
void step_value(State &state, Item item) {
  SettingsData &s = state.settings;
  switch (item) {
  case Item::Theme:
    s.display_theme = other(s.display_theme, DisplayTheme::Light, DisplayTheme::Dark);
    break;
  case Item::Frontlight:
    s.display_brightness = next_choice(s.display_brightness, FRONTLIGHT_LEVELS);
    break;
  case Item::LedMode:
    s.led_mode = next_led_mode(s.led_mode);
    break;
  case Item::LedBrightness:
    s.led_bar_brightness = next_choice(s.led_bar_brightness, LED_BAR_LEVELS);
    break;
  case Item::TempUnit:
    s.temperature_unit =
        other(s.temperature_unit, TemperatureUnit::Celsius, TemperatureUnit::Fahrenheit);
    break;
  case Item::PmUnit:
    s.pm_standard = other(s.pm_standard, PmStandard::ugm3, PmStandard::UsAqi);
    break;
  case Item::Refresh:
    s.display_refresh_interval = next_choice(s.display_refresh_interval, DISPLAY_REFRESH_SECONDS);
    break;
  case Item::PlotSpan:
    s.plot_span = next_choice(s.plot_span, PLOT_SPAN_MINUTES);
    break;
  case Item::Alert:
    s.unhealthy_alert = !s.unhealthy_alert;
    break;
  case Item::PadLeds:
    s.pad_led_timeout = next_choice(s.pad_led_timeout, PAD_LED_TIMEOUT_SECONDS);
    break;
  case Item::Co2Abc:
    s.co2_abc_days = next_in_order(s.co2_abc_days, CO2_ABC_DAYS);
    break;
  default:
    return;
  }
  if (!view_shown(state.view, s)) {
    state.view = View::Summary;
  }
}

Result handle_settings(State &state, Input input) {
  switch (input) {
  case Input::Left:
    state.item = wrap_item(state.group, state.item, -1);
    return {Redraw::Partial};
  case Input::Right:
    state.item = wrap_item(state.group, state.item, 1);
    return {Redraw::Partial};
  case Input::Hold:
    state.page = Page::Home;
    return {Redraw::Fast};
  case Input::Middle:
    break;
  }
  const Item item = item_at(state.group, state.item);
  switch (item) {
  case Item::Exit:
    state.page = Page::Home;
    return {Redraw::Fast};
  case Item::Display:
  case Item::Maintenance:
    open_group(state);
    return {Redraw::Fast};
  case Item::Back:
    close_group(state);
    return {Redraw::Fast};
  case Item::TouchTest:
    open_touch_test(state);
    return {Redraw::Fast};
  case Item::ResetSettings:
  case Item::Layout:
  case Item::Co2Calibration:
    open_confirm(state);
    return {Redraw::Fast};
  case Item::Theme:
    step_value(state, item);
    // Every pixel flips; a partial refresh would leave afterimages.
    return {Redraw::Full, true};
  default:
    break;
  }
  step_value(state, item);
  return {Redraw::Partial, true};
}

} // namespace

Result handle(State &state, Input input) {
  switch (state.page) {
  case Page::Home:
    return handle_home(state, input);
  case Page::Settings:
    return handle_settings(state, input);
  case Page::TouchTest:
    return handle_touch_test(state, input);
  case Page::Confirm:
    return handle_confirm(state, input);
  case Page::Calibration:
    return handle_calibration(state, input);
  }
  return {};
}

void sensor_status(char *out, size_t size, const Measures &readings) {
  const struct {
    bool ok;
    const char *name;
  } sensors[] = {
      {readings.co2.is_valid(), "CO2"},
      {readings.pm_a.is_pm_25_valid(), "PM2.5"},
      {readings.temp_hum_a.is_valid(), "T/RH"},
      {readings.tvoc_nox.is_tvoc_raw_valid(), "VOC"},
      {readings.pressure.is_pressure_valid(), "hPa"},
  };
  std::snprintf(out, size, "All OK");
  bool first = true;
  for (const auto &sensor : sensors) {
    if (sensor.ok) {
      continue;
    }
    const size_t used = first ? 0 : std::strlen(out);
    std::snprintf(out + used, size - used, first ? "Check %s" : ", %s", sensor.name);
    first = false;
  }
}

int item_count(Group group) {
  switch (group) {
  case Group::Display:
    return static_cast<int>(DISPLAY_ITEMS.size());
  case Group::Maintenance:
    return static_cast<int>(MAINTENANCE_ITEMS.size());
  case Group::Main:
    break;
  }
  return static_cast<int>(MAIN_ITEMS.size());
}

Item item_at(Group group, int index) {
  const auto i = static_cast<size_t>(wrap_item(group, index, 0));
  switch (group) {
  case Group::Display:
    return DISPLAY_ITEMS[i];
  case Group::Maintenance:
    return MAINTENANCE_ITEMS[i];
  case Group::Main:
    break;
  }
  return MAIN_ITEMS[i];
}

int wrap_item(Group group, int index, int offset) {
  const int count = item_count(group);
  return ((index + offset) % count + count) % count;
}

const char *group_name(Group group) {
  switch (group) {
  case Group::Display:
    return "Display";
  case Group::Maintenance:
    return "Maintenance";
  case Group::Main:
    break;
  }
  return "";
}

const char *confirm_question(Item item, const SettingsData &settings) {
  const bool simple = settings.display_layout == DisplayLayout::Simple;
  switch (item) {
  case Item::ResetSettings:
    return "Reset settings?";
  case Item::Layout:
    return simple ? "Switch to Full layout?" : "Switch to Simple layout?";
  case Item::Co2Calibration:
    return "Calibrate CO2?";
  default:
    return "";
  }
}

const char *confirm_detail(Item item, const SettingsData &settings) {
  const bool simple = settings.display_layout == DisplayLayout::Simple;
  switch (item) {
  case Item::ResetSettings:
    return "Restores every setting to its default.";
  case Item::Layout:
    return simple ? "Names and units on every view." : "Less text, larger figures.";
  case Item::Co2Calibration:
    return "Put it outdoors; it starts after 60 s.";
  default:
    return "";
  }
}

const char *item_name(Item item) {
  switch (item) {
  case Item::Theme:
    return "Theme";
  case Item::Layout:
    return "Layout";
  case Item::Frontlight:
    return "Frontlight";
  case Item::LedMode:
    return "LED bar";
  case Item::LedBrightness:
    return "LED brightness";
  case Item::TempUnit:
    return "Temperature";
  case Item::PmUnit:
    return "PM2.5 unit";
  case Item::Refresh:
    return "Display refresh";
  case Item::PlotSpan:
    return "Plot span";
  case Item::Display:
    return "Display";
  case Item::Maintenance:
    return "Maintenance";
  case Item::Back:
    return "Settings";
  case Item::Alert:
    return "Unhealthy alert";
  case Item::PadLeds:
    return "Pad LEDs";
  case Item::TouchTest:
    return "Touch test";
  case Item::Co2Calibration:
    return "CO2 calibration";
  case Item::Co2Abc:
    return "CO2 ABC";
  case Item::ResetSettings:
    return "Reset settings";
  case Item::Exit:
    break;
  }
  return "Exit";
}

const char *item_value(Item item, const SettingsData &settings) {
  switch (item) {
  case Item::Frontlight:
    return choice_name(settings.display_brightness, FRONTLIGHT_LEVELS, FRONTLIGHT_NAMES, "Custom");
  case Item::Theme:
    return settings.display_theme == DisplayTheme::Dark ? "Dark" : "Light";
  case Item::Layout:
    return settings.display_layout == DisplayLayout::Simple ? "Simple" : "Full";
  case Item::LedMode:
    return led_mode_name(settings.led_mode);
  case Item::LedBrightness:
    return choice_name(settings.led_bar_brightness, LED_BAR_LEVELS, LED_BAR_LEVEL_NAMES, "Custom");
  case Item::TempUnit:
    return settings.temperature_unit == TemperatureUnit::Fahrenheit ? "\xc2\xb0"
                                                                      "F"
                                                                    : "\xc2\xb0"
                                                                      "C";
  case Item::PmUnit:
    return settings.pm_standard == PmStandard::UsAqi ? "US AQI" : "\xc2\xb5g/m\xc2\xb3";
  case Item::Refresh:
    return choice_name(settings.display_refresh_interval, DISPLAY_REFRESH_SECONDS, REFRESH_NAMES,
                       "");
  case Item::PlotSpan:
    return choice_name(settings.plot_span, PLOT_SPAN_MINUTES, PLOT_SPAN_NAMES, "");
  case Item::Alert:
    return settings.unhealthy_alert ? "On" : "Off";
  case Item::PadLeds:
    return choice_name(settings.pad_led_timeout, PAD_LED_TIMEOUT_SECONDS, PAD_LED_NAMES, "");
  case Item::Co2Abc:
    return choice_name(settings.co2_abc_days, CO2_ABC_DAYS, ABC_NAMES, "Custom");
  case Item::TouchTest:
  case Item::Co2Calibration:
    return "Open";
  case Item::Exit:
  case Item::Display:
  case Item::Maintenance:
  case Item::Back:
  case Item::ResetSettings:
    break;
  }
  return "";
}

bool view_shown(View view, const SettingsData &settings) {
  return view != View::Score || settings.led_mode == LedMode::Iaqs;
}

int shown_view_count(const SettingsData &settings) {
  int count = 0;
  for (int v = 0; v < VIEW_COUNT; ++v) {
    count += view_shown(static_cast<View>(v), settings) ? 1 : 0;
  }
  return count;
}

int view_position(View view, const SettingsData &settings) {
  int position = 0;
  for (int v = 0; v < static_cast<int>(view); ++v) {
    position += view_shown(static_cast<View>(v), settings) ? 1 : 0;
  }
  return position;
}

GoIaqs goiaqs(const Measures &readings) {
  GoIaqs iaqs;
  if (readings.pm_a.is_pm_25_valid()) {
    iaqs.pm25 = air_quality::pm25_to_goiaqs(readings.pm_a.pm_25);
  }
  if (readings.co2.is_valid()) {
    iaqs.co2 = air_quality::co2_to_goiaqs(readings.co2.co2);
  }
  const int subs[] = {iaqs.pm25, iaqs.co2};
  iaqs.score = air_quality::goiaqs_score(subs, 2);
  return iaqs;
}

int goiaqs_summary_slot(const GoIaqs &iaqs, int previous) {
  constexpr int MISSING = air_quality::INVALID_GOIAQS;
  if (iaqs.pm25 == MISSING && iaqs.co2 == MISSING) {
    return SLOT_NONE;
  }
  if (iaqs.co2 == MISSING || (iaqs.pm25 != MISSING && iaqs.co2 > iaqs.pm25)) {
    return SLOT_CO2;
  }
  if (iaqs.pm25 == MISSING || iaqs.pm25 > iaqs.co2) {
    return SLOT_PM25;
  }
  return previous != SLOT_NONE ? previous : SLOT_PM25;
}

int plot_span_index(int minutes) {
  const int index = choice_index(minutes, PLOT_SPAN_MINUTES);
  return index < 0 ? 0 : index;
}

CalibrationPhase calibration_result(uint8_t co2_cal_result) {
  switch (static_cast<Co2CalibrationResult>(co2_cal_result)) {
  case Co2CalibrationResult::Success:
    return CalibrationPhase::Done;
  case Co2CalibrationResult::Unsupported:
    return CalibrationPhase::Unsupported;
  default:
    return CalibrationPhase::Failed;
  }
}

namespace {

// Records unhealthy in last; true when it turned unhealthy.
bool turned_unhealthy(bool &last, bool unhealthy) {
  const bool rose = unhealthy && !last;
  last = unhealthy;
  return rose;
}

} // namespace

uint8_t unhealthy_rises(UnhealthyLevels &levels, const Measures &readings) {
  uint8_t rises = 0;
  if (readings.co2.is_valid()) {
    const auto category = air_quality::co2_to_category(readings.co2.co2);
    if (turned_unhealthy(levels.co2, category >= air_quality::Co2Category::ToBeAvoided)) {
      rises |= ALERT_CO2;
    }
  }
  if (readings.pm_a.is_pm_25_valid()) {
    const int aqi = air_quality::pm25_to_us_aqi(readings.pm_a.pm_25);
    const auto category = air_quality::us_aqi_to_category(aqi);
    if (turned_unhealthy(levels.pm25, category >= air_quality::UsAqiCategory::Unhealthy)) {
      rises |= ALERT_PM25;
    }
  }
  return rises;
}

const char *level_name(air_quality::Co2Category category) {
  using air_quality::Co2Category;
  switch (category) {
  case Co2Category::Excellent:
    return "Excellent";
  case Co2Category::Acceptable:
    return "Acceptable";
  case Co2Category::NotIdeal:
    return "Not ideal";
  case Co2Category::ToBeAvoided:
    return "To be avoided";
  case Co2Category::Unhealthy:
    return "Unhealthy";
  case Co2Category::VeryUnhealthy:
    return "Very unhealthy";
  case Co2Category::Invalid:
    break;
  }
  return "";
}

const char *level_name(air_quality::GoIaqsCategory category) {
  using air_quality::GoIaqsCategory;
  switch (category) {
  case GoIaqsCategory::Good:
    return "Good";
  case GoIaqsCategory::Moderate:
    return "Moderate";
  case GoIaqsCategory::Unhealthy:
    return "Unhealthy";
  case GoIaqsCategory::Invalid:
    break;
  }
  return "";
}

const char *level_name(air_quality::UsAqiCategory category) {
  using air_quality::UsAqiCategory;
  switch (category) {
  case UsAqiCategory::Good:
    return "Good";
  case UsAqiCategory::Moderate:
    return "Moderate";
  case UsAqiCategory::UnhealthySensitive:
    return "Unhealthy (sensitive)";
  case UsAqiCategory::Unhealthy:
    return "Unhealthy";
  case UsAqiCategory::VeryUnhealthy:
    return "Very unhealthy";
  case UsAqiCategory::Hazardous:
    return "Hazardous";
  case UsAqiCategory::Invalid:
    break;
  }
  return "";
}

} // namespace ui_model
