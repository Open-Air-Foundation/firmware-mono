/**
 * AirGradient OneOpenAir — UI model
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef OOA_UI_MODEL_H
#define OOA_UI_MODEL_H

#include <cstddef>
#include <cstdint>

#include "air_quality.h"
#include "measures_types.h"
#include "ooa_settings.h"

// Screen state and input handling, free of hardware so it can be host-tested.
namespace ui_model {

// Middle and Hold: a short and a long press of the middle pad.
enum class Input : uint8_t { Left, Middle, Right, Hold };

// Home views, in scroll order.
enum class View : uint8_t {
  Summary, // CO2 and PM2.5 side by side, the other readings below
  Score,   // GO IAQS score, shown only while the LED bar shows GO IAQS
  Co2,     // CO2 alone with its air quality level
  Pm25,    // PM2.5 alone with its air quality level
  Co2Trend,
  Pm25Trend,
  TempTrend,
  RhTrend,
  System, // serial number, model, firmware, uptime and last reset
  Count
};
inline constexpr int VIEW_COUNT = static_cast<int>(View::Count);

// The page on the screen. Touch test, Confirm and Calibration open from Settings.
enum class Page : uint8_t { Home, Settings, TouchTest, Confirm, Calibration };

// Settings carousels: the main items, and the items of each group.
enum class Group : uint8_t { Main, Display, Maintenance };

// Settings items. Display and Maintenance open their group; Back returns from
// a group to the main items.
enum class Item : uint8_t {
  Exit,
  Display,
  Maintenance,
  Back,
  Theme,  // Light or Dark
  Layout, // Full or Simple, after a Confirm page
  Frontlight,
  LedMode,       // what the LED bar shows: Off, CO2, PM2.5 or GO IAQS
  LedBrightness, // LED bar brightness
  TempUnit,
  PmUnit,
  Refresh,
  PlotSpan,
  Alert,          // blink CO2 or PM2.5 on Summary when it turns unhealthy
  PadLeds,        // pad LED timeout
  TouchTest,      // counts the touches of each pad
  Co2Calibration, // baseline calibration to 400 ppm, after a Confirm page
  Co2Abc,         // automatic baseline calibration period
  ResetSettings,  // restores the default settings, after a Confirm page
};

// What the orchestrator does with the calibration after an input.
enum class CalibrationAction : uint8_t { None, Start, Cancel };

inline constexpr int PAD_COUNT = 3; // left, middle, right

// How the panel should be updated after an input.
enum class Redraw : uint8_t { None, Partial, Fast, Full };

struct State {
  Page page = Page::Home;
  View view = View::Summary;        // Home view, kept while Settings is open
  Group group = Group::Main;        // Settings carousel on the screen
  int item = 0;                     // index of the centre item in the group's carousel
  SettingsData settings;            // copy edited by the Settings page
  int touch_counts[PAD_COUNT] = {}; // Touch test: touches since the page opened
  Item confirm_item = Item::Exit;   // the action the Confirm page asks about
  bool confirm_yes = false;         // Yes chosen on the Confirm page, else No
  CalibrationPhase calibration = CalibrationPhase::Waiting; // shown on the Calibration page
};

struct Result {
  Redraw redraw = Redraw::None;
  bool settings_changed = false;
  bool reset_settings = false; // Reset settings confirmed
  CalibrationAction calibration = CalibrationAction::None;
};

// Applies one input to the state.
// Home: left and right step through the views shown and wrap around; middle opens
// Settings at Exit; Hold goes back to Summary with a full refresh.
// Settings: left and right scroll the carousel and wrap around. Middle on
// Exit returns Home, on a group opens it at Back, on Back returns to the main
// items at that group, on Touch test opens it, on Reset settings or Layout
// opens its Confirm page, and on a setting steps it to its next value. Hold
// returns Home. Reset settings, Layout and CO2 calibration open a Confirm page.
// Touch test: each pad input counts a touch; Hold returns to Settings.
// Confirm: left chooses No, right Yes; middle applies the choice and returns
// to Settings; Hold returns Home. Yes on Layout switches it and asks for a
// fast refresh. Yes on CO2 calibration opens the Calibration page, Waiting,
// and starts the countdown.
// Calibration: middle returns to Settings and Hold returns Home; either
// cancels a calibration still Waiting. Left and right do nothing.
Result handle(State &state, Input input);

// Whether a Home view is in the scroll order: Score only while the LED bar
// shows GO IAQS, the others always.
bool view_shown(View view, const SettingsData &settings);
// Number of views shown, and the position of view among them (from 0).
int shown_view_count(const SettingsData &settings);
int view_position(View view, const SettingsData &settings);

// Name of an air quality category, for example "Moderate"; "" for Invalid.
const char *level_name(air_quality::Co2Category category);
const char *level_name(air_quality::UsAqiCategory category);
const char *level_name(air_quality::GoIaqsCategory category);

// GO IAQS sub-scores of the valid PM2.5 and CO2 readings and the overall
// score; air_quality::INVALID_GOIAQS where missing.
struct GoIaqs {
  int pm25 = air_quality::INVALID_GOIAQS;
  int co2 = air_quality::INVALID_GOIAQS;
  int score = air_quality::INVALID_GOIAQS;
};
GoIaqs goiaqs(const Measures &readings);

// Summary column the GO IAQS score takes: SLOT_CO2 or SLOT_PM25, whichever
// sub-score is better (a missing one counts as best); on a tie the previous
// slot, else PM2.5. SLOT_NONE when both are missing. The reading it replaces
// moves to the strip below.
inline constexpr int SLOT_NONE = -1;
inline constexpr int SLOT_CO2 = 0;
inline constexpr int SLOT_PM25 = 1;
int goiaqs_summary_slot(const GoIaqs &iaqs, int previous);

// Sensor status for the System view: "All OK", or "Check " and the sensors
// without a valid reading, for example "Check CO2, PM2.5". VOC counts as
// valid once the SGP41 reports a raw signal, before its index is ready.
void sensor_status(char *out, size_t size, const Measures &readings);

// Number of items in a group's carousel, and the item at index (wrapped).
int item_count(Group group);
Item item_at(Group group, int index);
// Index offset steps from index, wrapped into the group's carousel.
int wrap_item(Group group, int index, int offset);
// Group name shown after "Settings" in the title; "" for the main items.
const char *group_name(Group group);

// Item name, for example "Frontlight", and its current value text, for
// example "Med" or "30 s". Exit, groups and Back have no value: "".
const char *item_name(Item item);
const char *item_value(Item item, const SettingsData &settings);

// Question and detail line of the Confirm page for item.
const char *confirm_question(Item item, const SettingsData &settings);
const char *confirm_detail(Item item, const SettingsData &settings);

// Index of minutes in PLOT_SPAN_MINUTES; 0 when it is not a choice.
int plot_span_index(int minutes);

// Seconds from the CO2 calibration's Yes to its request, to take the monitor
// outdoors.
inline constexpr uint32_t CALIBRATION_DELAY_MS = 60 * 1000;

// Calibration phase for a Co2CalibrationDone result: Done, Unsupported, or
// Failed for anything else.
CalibrationPhase calibration_result(uint8_t co2_cal_result);

// Air quality alert: bits for the metrics whose figure blinks.
inline constexpr uint8_t ALERT_CO2 = 1u << 0;
inline constexpr uint8_t ALERT_PM25 = 1u << 1;

// Whether CO2 and PM2.5 were last seen unhealthy: CO2 above 1500 ppm, PM2.5 at
// US AQI Unhealthy or worse, the first levels with the unhappy faces.
struct UnhealthyLevels {
  bool co2 = false;
  bool pm25 = false;
};

// Records the readings in levels; a missing reading keeps its last state.
// Returns the ALERT_ bits of the metrics that turned unhealthy.
uint8_t unhealthy_rises(UnhealthyLevels &levels, const Measures &readings);

} // namespace ui_model

#endif // OOA_UI_MODEL_H
