/**
 * AirGradient OneOpenAir — Orchestrator interface
 *
 * Declares the event loop and the services it coordinates.
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef OOA_ORCHESTRATOR_H
#define OOA_ORCHESTRATOR_H

#include "rtos.h"
#include "ui/ooa_ui_manager.h"

struct SensorData;
class Settings;

class DisplayService;
class LedService;
class PeriodicTimer;
class SensorProducer;
class TouchService;

class Orchestrator {
public:
  struct Services {
    SensorProducer &sensor_producer;
    TouchService &touch_service;
    LedService &led_service;
    DisplayService &display_service;
    PeriodicTimer &watchdog;
  };

  // The services and settings must outlive the orchestrator.
  Orchestrator(RtosQueueHandle events, Services services, Settings &settings);
  Orchestrator(const Orchestrator &) = delete;
  Orchestrator &operator=(const Orchestrator &) = delete;

  // Shown on the System view.
  void set_device_info(const DeviceInfo &device);
  bool start();
  [[noreturn]] void run();
  bool process_next_event();

private:
  void record_sensor_reading(const SensorData &reading);
  void handle_sensor_data(const SensorData &data);
  void handle_touch(const TouchEvent &touch);
  // Saves the settings the touch changed and sends a changed CO2 ABC period
  // to the sensor producer.
  void save_settings(const ui_model::Result &result);
  // Starts or cancels the calibration countdown.
  void handle_calibration(ui_model::CalibrationAction action);
  void start_calibration_countdown();
  void cancel_calibration_countdown();
  void handle_calibration_done(uint8_t result);
  // Requests the CO2 calibration once its countdown ends, and redraws the
  // alert and the countdown when due.
  void run_due_work(uint64_t now_ms);
  uint64_t next_due_ms() const;
  void update_display(ui_model::Redraw redraw = ui_model::Redraw::None);
  // Applies the saved settings that drive services: frontlight, refresh
  // interval, pad LED timeout and the LED bar.
  void apply_settings();
  // Shows the LED bar of the saved LED mode and brightness for the latest
  // readings.
  void update_led();

  Measures _raw_readings{};
  UIManager _ui_manager;
  RtosQueueHandle _events;
  Services _svc;
  Settings &_settings;
  uint64_t _calibration_due_ms = 0; // 0: no countdown
};

#endif // OOA_ORCHESTRATOR_H
