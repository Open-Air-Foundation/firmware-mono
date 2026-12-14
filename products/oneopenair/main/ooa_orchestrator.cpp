/**
 * AirGradient OneOpenAir — Event loop
 *
 * Dispatches sensor events and services the watchdog deadline.
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "ooa_orchestrator.h"

#include <algorithm>

#include "ag_log.h"
#include "display/ooa_display_service.h"
#include "ooa_events.h"
#include "ooa_settings.h"
#include "led/ooa_led_service.h"
#include "periodic_timer.h"
#include "sensor/ooa_sensor_producer.h"
#include "touch/ooa_touch_service.h"

namespace {

// Milliseconds from now_ms to due_ms: 0 once due, UINT32_MAX when farther.
uint32_t ms_until(uint64_t due_ms, uint64_t now_ms) {
  if (due_ms <= now_ms) {
    return 0;
  }
  return static_cast<uint32_t>(std::min<uint64_t>(due_ms - now_ms, UINT32_MAX));
}
constexpr char TAG[] = "Orchestrator";
constexpr char SENSOR_LOG_TAG[] = "OneOpenAir";

} // namespace

Orchestrator::Orchestrator(RtosQueueHandle events, Services services, Settings &settings)
    : _events(events), _svc(services), _settings(settings) {}

void Orchestrator::record_sensor_reading(const SensorData &reading) {
  switch (reading.type) {
  case SensorType::CO2:
    _raw_readings.co2 = reading.co2;
    AG_LOGI(SENSOR_LOG_TAG, "CO2: %d ppm", reading.co2.co2);
    break;
  case SensorType::PM:
    _raw_readings.pm_a = reading.pm;
    AG_LOGI(SENSOR_LOG_TAG, "PM1 / PM2.5 / PM10: %.1f / %.1f / %.1f ug/m3", reading.pm.pm_01,
            reading.pm.pm_25, reading.pm.pm_10);
    break;
  case SensorType::Gas:
    _raw_readings.tvoc_nox = reading.gas;
    AG_LOGI(SENSOR_LOG_TAG, "Gas raw VOC / NOx: %d / %d, VOC / NOx indices: %d / %d",
            reading.gas.tvoc_raw, reading.gas.nox_raw, reading.gas.tvoc_index,
            reading.gas.nox_index);
    break;
  case SensorType::TempHum:
    _raw_readings.temp_hum_a = reading.temp_hum;
    AG_LOGI(SENSOR_LOG_TAG, "Temperature: %.2f C, humidity: %.2f %%", reading.temp_hum.temperature,
            reading.temp_hum.humidity);
    break;
  case SensorType::Pressure:
    _raw_readings.pressure = reading.pressure;
    AG_LOGI(SENSOR_LOG_TAG, "Pressure: %.2f hPa", reading.pressure.pressure);
    break;
  }
}

void Orchestrator::update_display(ui_model::Redraw redraw) {
  // Settings can change outside the Settings page, so each update starts from
  // the stored values.
  _ui_manager.set_settings(_settings.data());
  const auto update = _ui_manager.build_update(_raw_readings, RTOS::get_time_ms(), redraw);
  _svc.display_service.update(update);
}

void Orchestrator::apply_settings() {
  const SettingsData &data = _settings.data();
  _svc.display_service.set_frontlight_brightness(static_cast<uint8_t>(data.display_brightness));
  _svc.display_service.set_refresh_interval_ms(
      static_cast<uint32_t>(data.display_refresh_interval) * 1000u);
  _svc.touch_service.set_pad_led_timeout_ms(static_cast<uint32_t>(data.pad_led_timeout) * 1000u);
  update_led();
}

void Orchestrator::update_led() {
  // The bar follows the readings the display shows.
  const SettingsData &data = _settings.data();
  _ui_manager.set_settings(data);
  const Measures readings = _ui_manager.shown_readings(_raw_readings);
  _svc.led_service.show(led_levels::frame(data.led_mode, readings), data.led_bar_brightness);
}

bool Orchestrator::start() {
  const auto &settings = _settings.data();
  _ui_manager.set_settings(settings);
  apply_settings();

  if (!_svc.display_service.start()) {
    AG_LOGW(TAG, "Failed to start display service task");
  } else {
    update_display();
  }
  if (!_svc.led_service.start()) {
    AG_LOGW(TAG, "Failed to start LED service task");
  } else {
    update_led();
  }
  if (!_svc.touch_service.start(_events)) {
    AG_LOGW(TAG, "Failed to start touch service");
  }
  const SensorProducer::Config sensor_config{
      .co2_abc_days = settings.co2_abc_days,
      .tvoc_learning_offset = settings.tvoc_learning_offset,
      .nox_learning_offset = settings.nox_learning_offset,
  };
  return _svc.sensor_producer.start(sensor_config);
}

void Orchestrator::run() {
  for (;;) {
    process_next_event();
  }
}

void Orchestrator::handle_sensor_data(const SensorData &data) {
  record_sensor_reading(data);
  const uint64_t now_ms = RTOS::get_time_ms();
  _ui_manager.add_sample(data, now_ms);
  _ui_manager.set_settings(_settings.data());
  _ui_manager.check_alert(_raw_readings, now_ms);
  update_display();
  update_led();
}

void Orchestrator::set_device_info(const DeviceInfo &device) {
  _ui_manager.set_device_info(device);
}

void Orchestrator::handle_touch(const TouchEvent &touch) {
  AG_LOGI(TAG, "Touch %s %s", touch_pad_name(touch.pad), touch_action_name(touch.action));
  // The Settings page edits the values in effect, including changes from
  // other sources.
  _ui_manager.set_settings(_settings.data());
  const ui_model::Result result = _ui_manager.handle_touch(touch);
  if (result.settings_changed || result.reset_settings) {
    save_settings(result);
  }
  handle_calibration(result.calibration);
  if (result.redraw != ui_model::Redraw::None) {
    update_display(result.redraw);
  }
}

void Orchestrator::save_settings(const ui_model::Result &result) {
  const int abc_days = _settings.data().co2_abc_days;
  SettingsUpdateResult saved;
  if (result.reset_settings) {
    saved = _settings.reset();
  } else {
    saved = _settings.update(SettingsSource::Local, _ui_manager.settings());
  }
  if (saved == SettingsUpdateResult::Applied) {
    apply_settings();
  } else if (saved != SettingsUpdateResult::Unchanged) {
    AG_LOGW(TAG, "Settings change not saved (%s)", settings_update_result_name(saved));
  }
  const int new_abc_days = _settings.data().co2_abc_days;
  if (new_abc_days != abc_days && !_svc.sensor_producer.request_co2_abc_period(new_abc_days)) {
    AG_LOGW(TAG, "CO2 ABC period request not queued");
  }
  // A refused change is not shown.
  _ui_manager.set_settings(_settings.data());
}

void Orchestrator::handle_calibration(ui_model::CalibrationAction action) {
  switch (action) {
  case ui_model::CalibrationAction::Start:
    start_calibration_countdown();
    break;
  case ui_model::CalibrationAction::Cancel:
    cancel_calibration_countdown();
    break;
  case ui_model::CalibrationAction::None:
    break;
  }
}

void Orchestrator::start_calibration_countdown() {
  _calibration_due_ms = RTOS::get_time_ms() + ui_model::CALIBRATION_DELAY_MS;
  _ui_manager.set_calibration(CalibrationPhase::Waiting, _calibration_due_ms);
  AG_LOGI(TAG, "CO2 calibration starts in %u s",
          static_cast<unsigned>(ui_model::CALIBRATION_DELAY_MS / 1000));
}

void Orchestrator::cancel_calibration_countdown() {
  _calibration_due_ms = 0;
  AG_LOGI(TAG, "CO2 calibration cancelled");
}

void Orchestrator::handle_calibration_done(uint8_t result) {
  AG_LOGI(TAG, "CO2 calibration completed: result=%u", static_cast<unsigned>(result));
  _ui_manager.set_calibration(ui_model::calibration_result(result));
  if (_ui_manager.state().page == ui_model::Page::Calibration) {
    update_display(ui_model::Redraw::Partial);
  }
}

uint64_t Orchestrator::next_due_ms() const {
  uint64_t next = _ui_manager.next_tick_ms();
  if (_calibration_due_ms != 0) {
    next = std::min(next, _calibration_due_ms);
  }
  return next;
}

void Orchestrator::run_due_work(uint64_t now_ms) {
  bool redraw = now_ms >= _ui_manager.next_tick_ms();
  if (_calibration_due_ms != 0 && now_ms >= _calibration_due_ms) {
    _calibration_due_ms = 0;
    CalibrationPhase phase = CalibrationPhase::Running;
    if (!_svc.sensor_producer.request_co2_calibration()) {
      AG_LOGW(TAG, "CO2 calibration request not queued");
      phase = CalibrationPhase::Failed;
    }
    _ui_manager.set_calibration(phase);
    redraw = redraw || _ui_manager.state().page == ui_model::Page::Calibration;
  }
  if (redraw) {
    update_display(ui_model::Redraw::Partial);
  }
}

bool Orchestrator::process_next_event() {
  const uint64_t now_ms = RTOS::get_time_ms();
  const uint32_t timeout_ms =
      std::min(_svc.watchdog.remaining_ms(now_ms), ms_until(next_due_ms(), now_ms));
  Event event{};
  const bool received = RTOS::queue_receive(_events, &event, timeout_ms);
  if (received) {
    switch (event.type) {
    case EventType::SensorDataReady:
      handle_sensor_data(event.sensor_data);
      break;
    case EventType::TouchChanged:
      handle_touch(event.touch);
      break;
    case EventType::Co2CalibrationDone:
      handle_calibration_done(event.co2_cal_result);
      break;
    case EventType::Co2AbcPeriodDone:
      AG_LOGI(TAG, "CO2 ABC period completed: result=%u",
              static_cast<unsigned>(event.co2_abc_result));
      break;
    case EventType::TvocNoxLearningOffsetDone:
      AG_LOGI(TAG, "TVOC/NOx learning offsets completed: result=%u",
              static_cast<unsigned>(event.tvoc_nox_learning_offset_result));
      break;
    }
  }
  run_due_work(RTOS::get_time_ms());
  _svc.watchdog.run_if_due(RTOS::get_time_ms());
  return received;
}
