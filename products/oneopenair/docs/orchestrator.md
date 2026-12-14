# Orchestrator

The orchestrator runs on the ESP-IDF main task. It owns the latest raw readings
and the UI manager, and borrows the application event queue, services,
watchdog timer, and the settings for the lifetime of the loop. [Interface](../main/ooa_orchestrator.h)
· [Implementation](../main/ooa_orchestrator.cpp)

## Startup

Before `start()`, the entry point passes the board's device details with
`set_device_info()`; the UI manager shows them on the System view.
[Display and UI](display.md)

`start()` reads `display_brightness`, `display_refresh_interval` and
`pad_led_timeout` from the restored settings, applies them to the frontlight,
the display service and the touch service, and starts the display service. If display startup succeeds, it submits an
initial snapshot. It then starts the LED service, which shows the bar of the
saved LED mode once started, the touch service, and the sensor producer, in
that order. The producer receives a single startup
configuration containing the saved CO₂ ABC period and both gas learning offsets.
It applies them on its own task before sampling, with outcomes logged there
and no completion events sent to the orchestrator.
[Sensor startup](sensor_producer.md#startup-configuration)

A worker startup failure is logged. The entry point still calls `run()` so the
available services can continue. [Persistent settings](settings.md) ·
[Application entry point](../main/main.cpp)

## Event Handling

`process_next_event()` dispatches sensor and touch events and logs runtime
sensor command results.

- **`SensorDataReady`.** The orchestrator stores the producer’s averaged
  raw fields for the tagged sensor. A CO₂ event replaces the previous CO₂
  value, including when the producer publishes it as unavailable. A gas
  event logs both averaged raw signals and both averaged indices.
  The orchestrator adds the raw event to the UI manager's trend history,
  gives it a copy of the active settings, lets it check the readings for an
  [air quality alert](display.md#air-quality-alert), and passes the readings
  to build a snapshot. Corrections are computed
  by the UI manager on demand. The orchestrator submits the resulting update
  to the display service. It then passes the LED bar of the saved LED mode
  and brightness to the LED service, for the readings the display shows.
  [Sensor producer](sensor_producer.md) · [Display and UI](display.md) · [RGB bar](led.md)
- **`TouchChanged`.** The orchestrator logs the named pad and its action,
  then passes the event to the UI manager. When the input changes the screen,
  it submits a new snapshot to the display service. When it changes a
  setting, the orchestrator requests the change from `Settings` as a local
  update; a confirmed Reset settings calls `Settings::reset()` instead.
  An applied change is applied to the frontlight, the display refresh
  interval, the pad LED timeout and the LED bar; a refused or failed one is
  logged and the Settings page shows the value in effect. When the saved CO₂
  ABC period changes, the orchestrator requests it from the sensor producer.
  A confirmed CO₂ calibration starts a 60 s countdown; leaving the
  Calibration page during it cancels the countdown.
  [Settings](display.md#settings) ·
  [Persistent settings](settings.md#updating-settings)
  The touch service has already translated the physical channel into a pad
  before the event reaches the queue.
  [Touch service](touch.md) · [Touch input](display.md#touch-input)
- **`Co2CalibrationDone`.** The orchestrator logs the result and passes it to
  the UI manager, which shows Calibrated, Failed or Not available on the
  Calibration page.
- **`Co2AbcPeriodDone` and `TvocNoxLearningOffsetDone`.** The orchestrator
  logs the numeric result. No screen or network response shows them.
  [Request and result contract](sensor_producer.md#runtime-requests-and-results)

The orchestrator copies the active settings to the UI manager whenever it
builds a display update, so changes from any source reach the next redraw.
It does not poll for setting changes. Apart from the CO₂ ABC period changed
on the device, it enqueues no sensor command after a settings write.
[Updating settings](settings.md#updating-settings)

## Watchdog and Timed Work

`process_next_event()` waits for one event with a timeout equal to the time
remaining until the next watchdog feed, or until the next timed work when
that comes first: the end of the CO₂ calibration countdown, or the next frame
the UI manager asks for (an alert blink or end, a second of the countdown on
screen). After every receive, whether it handled an event or the wait timed
out, it runs the work that is due and then checks the timer. At the end of
the countdown it requests the calibration from the sensor producer; a
request that is not queued shows Failed. This keeps the
watchdog serviced both when the queue is idle and when events arrive
continuously. The timer callback on the board pulses the hardware.
[Event loop tests](../tests/ooa_orchestrator.tests.cpp) · [Board](board.md)
