# AirGradient OneOpenAir Architecture

OneOpenAir shares its application logic across models. The board selects
the hardware at startup. During operation, producers publish typed events
and the orchestrator coordinates how services respond.

## System Structure

### Service Ownership

| Owner | What It Owns | Responsibility |
|---|---|---|
| [Application entry point](main/main.cpp) | Board, application event queue, settings, sensor producer, orchestrator | Composes the application and runs the event loop. |
| [Board](docs/board.md) | Buses, peripheral drivers, NVS settings store, display, touch and LED service instances, watchdog timer | Identifies the model, configures its wiring, and lends initialized drivers to services. |
| [Settings](docs/settings.md) | Active settings and defaults | Restores and logs settings at boot, checks write ownership, and persists accepted changes through the board’s store. |
| [SensorProducer](main/sensor/ooa_sensor_producer.cpp) | Sampling task, command queue, per-sensor timers, averaging windows, and optional gas sampler | Applies startup sensor settings, handles queued runtime requests through the sensor interfaces, and publishes averaged measurements. [Sensor acquisition and commands](docs/sensor_producer.md) |
| [TouchService](main/touch/ooa_touch_service.cpp) | Touch task, interrupt handler, wake queue, last reported pad states and press times, pad LED timeout and the time of the last touch | Reads the CAP1133 and publishes each pad's press, short press on release, and long press once held 1 s. Darkens the pad LEDs after the timeout without a touch. [Touch](docs/touch.md) |
| [Orchestrator](docs/orchestrator.md) | Latest raw readings, UI manager and the CO₂ calibration countdown | Passes startup sensor configuration, dispatches events, logs readings and touch actions, passes touch actions and the active settings to the UI manager, saves and applies settings changed on the device, requests a changed CO₂ ABC period and a confirmed CO₂ calibration, submits display updates and the frames the UI manager times, passes the LED bar of the saved LED mode to the LED service, and services the watchdog. |
| [UIManager](main/ui/ooa_ui_manager.cpp) | UI state: current page and Home view, Settings group and item, Touch test counts, the Confirm item and choice, the CO₂ calibration phase, the air quality alert, a copy of the active settings, raw trend history per plot span, device details and the Summary column of the GO IAQS score | Turns touch actions into UI inputs, applies them to the UI state, records raw published averages in the trends, and builds the display update of the current view or the Settings page (its values and refresh request) on the orchestrator task, deriving corrected readings and trend points on demand from the settings. [Display and UI](docs/display.md) |
| [DisplayService](main/display/ooa_display_service.cpp) | Display task, pending snapshot, u8g2 renderer, framebuffer and refresh policy | Calls the selected screen’s drawing function in the Full or Simple layout, inverts the frame and blackens the panel border for the dark theme, drives the borrowed panel with the refresh `RefreshPolicy` chooses, and applies frontlight brightness. [Display and UI](docs/display.md) |
| [LedService](main/led/ooa_led_service.cpp) | RGB bar task, pending frame and the frame on the bar | Scales each air quality frame to the LED brightness and writes it, or an indication color, through the borrowed LED bar driver. [RGB bar](docs/led.md) |

## Boot and Lifecycle

1. `app_main()` constructs the board and calls `Board::init()`. The board
   checks the model identity before configuring any product pins. A supported
   board initializes its hardware and exposes the available services.
   [Board identification and initialization](docs/board.md)
2. The entry point creates the application event queue. If allocation fails,
   startup ends here. Otherwise it constructs `Settings` with the board’s
   store and loads the effective configuration before starting any workers.
   [Persistent settings](docs/settings.md)
3. The entry point constructs the sensor producer and passes the queue,
   services, and the settings to the orchestrator, together with the board's
   device details for the System view.
   [Application entry point](main/main.cpp)
4. The orchestrator applies the restored frontlight brightness and display
   refresh interval, starts the workers, and submits the initial screen using
   the active settings. It passes the saved ABC period and both gas learning
   offsets together to the sensor producer. That worker applies them before
   sampling and logs startup results without emitting command completion
   events. The orchestrator runs the event loop on the ESP-IDF main task.
   [Orchestrator startup](docs/orchestrator.md#startup)

## Runtime Interactions and Data Flow

```mermaid
flowchart LR
    Gas[SGP41 gas sampler] -->|Timestamped raw signals and indices| Sensor[SensorProducer]
    Sensor -->|SensorDataReady| Queue[Event queue]
    Sensor -->|Runtime command results| Queue
    Touch[TouchService] -->|TouchChanged| Queue
    Queue --> Main[Orchestrator]
    Main -->|Readings, touch actions, and command results| Log[Serial log]
    Main -->|Raw readings, settings, and touch actions| UI[UIManager]
    UI -->|DisplayUpdate and shown readings| Main
    Main -->|Submit snapshot| Display[Display worker]
    Main -->|Show LED frame| LED[RGB bar worker]
```

Each sensor event carries one sensor’s averaged fields by value.
The orchestrator merges them into the latest raw readings so the UI can build
a screen from sensors sampled at different times. Correction functions derive
separate values for the display, leaving raw readings and history available
when settings change. The display
worker refreshes the panel asynchronously, leaving the orchestrator free to
handle touch events and feed the watchdog. [Sensor producer](docs/sensor_producer.md)
· [Event handling](docs/orchestrator.md#event-handling) · [Display and UI](docs/display.md)

Runtime CO₂ calibration, ABC, and gas learning requests enter the sensor
producer's FIFO command queue. The producer performs them on its task and
reports completion through the application event queue. Saved settings and
command execution are separate operations. The device Settings page connects
CO₂ calibration and the ABC period; the local-server and cloud integration is
not implemented.
[Runtime requests](docs/sensor_producer.md#runtime-requests-and-results) ·
[Settings ownership](docs/settings.md#updating-settings)
