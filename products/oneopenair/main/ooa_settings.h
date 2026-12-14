/**
 * AirGradient OneOpenAir — Persistent product settings
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef OOA_SETTINGS_H
#define OOA_SETTINGS_H

#include "config_store.h"
#include "ooa_corrections.h"
#include "ooa_types.h"

#include <array>
#include <string>

// Choices offered on the device Settings page.
// Percent of the frontlight range; 100 is 15% PWM duty.
inline constexpr std::array<int, 4> FRONTLIGHT_LEVELS{0, 33, 67, 100};
// Percent of full LED bar brightness.
inline constexpr std::array<int, 4> LED_BAR_LEVELS{20, 50, 75, 100};
inline constexpr std::array<int, 4> DISPLAY_REFRESH_SECONDS{5, 15, 30, 60};
inline constexpr std::array<int, 3> PLOT_SPAN_MINUTES{60, 24 * 60, 7 * 24 * 60};
// Seconds without a touch before the pad LEDs go dark; 0 keeps them lit.
inline constexpr std::array<int, 4> PAD_LED_TIMEOUT_SECONDS{0, 10, 30, 60};
// S8 automatic baseline calibration periods in days; 0 is off.
inline constexpr std::array<int, 6> CO2_ABC_DAYS{1, 8, 30, 90, 180, 0};

struct SettingsData {
  std::string country = "TH";
  TemperatureUnit temperature_unit = TemperatureUnit::Celsius;
  PmStandard pm_standard = PmStandard::ugm3;
  int display_brightness = 100;
  bool display_compensated_values = false;
  LedMode led_mode = LedMode::Co2;
  int led_bar_brightness = 100;
  int display_refresh_interval = 5; // Seconds, one of DISPLAY_REFRESH_SECONDS.
  int plot_span = 60;               // Minutes, one of PLOT_SPAN_MINUTES.
  DisplayTheme display_theme = DisplayTheme::Light;
  DisplayLayout display_layout = DisplayLayout::Full;
  bool unhealthy_alert = true; // Blink CO2 or PM2.5 on Summary when it turns unhealthy.
  int pad_led_timeout = 0;     // Seconds, one of PAD_LED_TIMEOUT_SECONDS.

  int co2_abc_days = 8;          // Zero disables automatic baseline calibration.
  int tvoc_learning_offset = 12; // Hours.
  int nox_learning_offset = 12;  // Hours.
  bool extended_pm_measures = false;
  CorrectionSettings corrections{};

  bool offline_mode = false;
  bool cloud_connection = true;
  bool post_data_to_cloud = true;
  ConfigurationControl configuration_control = ConfigurationControl::Both;
  std::string http_domain;
  std::string mqtt_broker_url;

  bool operator==(const SettingsData &) const = default;
};

enum class SettingsSource { Local, Cloud };
enum class SettingsUpdateResult { Applied, Unchanged, Forbidden, Invalid, StorageError };

// For logs, for example "Forbidden".
const char *settings_update_result_name(SettingsUpdateResult result);

// Boot and runtime configuration are accessed from the same task.
class Settings {
public:
  explicit Settings(ConfigStore &store);
  Settings(const Settings &) = delete;
  Settings &operator=(const Settings &) = delete;

  // Restore available fields over defaults during startup.
  // Incomplete or invalid correction groups stay disabled.
  ConfigStoreResult load();
  // Write all default values, including keys already at their defaults in memory.
  SettingsUpdateResult reset();
  const SettingsData &data() const;
  bool equals(const SettingsData &target) const;
  void print() const;

  // Start with a copy of data() and edit the desired values.
  // Writes changed fields and complete changed correction groups.
  // Derives each correction enum from its name before comparing or persisting the target.
  SettingsUpdateResult update(SettingsSource source, const SettingsData &target);

  // Device interaction and provisioning write these independently of configuration ownership.
  SettingsUpdateResult set_offline_mode(bool enabled);
  SettingsUpdateResult set_cloud_connection(bool enabled);

private:
  SettingsUpdateResult persist(const SettingsData &target, bool write_all = false);

  ConfigStore &_store;
  SettingsData _data;
};

#endif // OOA_SETTINGS_H
