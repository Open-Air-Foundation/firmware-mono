# Display and UI

The Gen 10 display shows eight Home views of the latest published averages
and their history, nine while the LED bar shows GO IAQS. Left and right step
through them in this order and wrap around.

- **Summary.** CO₂ and PM2.5 side by side, then temperature, humidity,
  pressure, and the VOC and NOx indices in a strip of five cells. While the
  LED bar shows GO IAQS, the score, its letter and its category take the
  column of the better reading, which moves to the strip in place of VOC and
  NOx. A missing reading counts as best, and a tie keeps the previous column.
- **Score.** Only while the LED bar shows GO IAQS: the GO IAQS score with
  "/10", its letter and category, the 0–10 scale with the score filled, the
  pollutants with the lowest sub-score and the PM2.5 and CO₂ sub-scores.
  Choosing another LED mode while Score is open returns Home to Summary.
  [GO IAQS](../../../components/airgradient-common/README.md#corrections-and-air-quality)
- **CO₂ and PM2.5 glance.** One reading in large digits, with its air
  quality level in a band at the bottom: the CO₂ category, or the US AQI
  category of PM2.5, from the shared air quality functions.
  "Unhealthy for sensitive groups" is shown as "Unhealthy (sensitive)" to
  fit the band, and a name wider than the value area is centred on the panel.
  [Air quality](../../../components/airgradient-common/include/air_quality.h) ·
  [Level names](../main/ui/ooa_ui_model.cpp)
- **CO₂, PM2.5, temperature and humidity trends.** The plot span (1 h by
  default) as a line, with the range and the current value above it. Before
  the first point the plot shows "Collecting data".
- **System.** Serial number, model, firmware version, uptime, the reason
  for the last reset, and the sensor status: "All OK", or "Check" and the
  sensors without a valid reading (VOC counts once the SGP41 reports a raw
  signal).

A mark row at the top shows which view is open. The
[Simple layout](#simple-layout) draws the same views with fewer labels and
larger figures. Temperatures use the unit chosen in [Settings](#settings). Each value shows `-` until
its first valid average and returns to `-` when the producer reports it as
unavailable. [Sensor producer](sensor_producer.md) ·
[Home layouts](../main/display/screens/ooa_home_screen.cpp)

## From Readings to Pixels

1. At startup, after each sensor event, and after a touch input that changes
   the screen, the orchestrator gives the UI manager a copy of the active
   settings and passes its latest raw readings to
   `UIManager::build_update()`. The UI manager selects the screen of the
   current view, or the Settings screen, adds the readings, the unit, theme
   and layout choices (`DisplayStyle`), the view marks of a Home screen (the view's position
   among the Home views, `ViewMarks`) and the data only that screen shows, and
   returns a
   `DisplayUpdate` by value: the `DisplayValues` snapshot of what to draw and
   the `RefreshRequest` of how and when to draw it. The screen data is a
   `std::variant` holding one kind: the GO IAQS score, its column and the
   figures an alert inverts on Summary, the score and sub-scores of the Score screen, the level name and
   face of a glance screen, the plot of a trend screen, the device details and uptime
   of the System screen, the Settings carousel, or the Calibration page.
   [UI manager](../main/ui/ooa_ui_manager.cpp) · [Display types](../main/display/ooa_display_types.h)
2. The orchestrator submits the update to `DisplayService::update()`.
   The worker copies the latest pending snapshot under a mutex, then releases
   the mutex before drawing. Updates received during a transfer are eligible
   for the next frame. [Display service](../main/display/ooa_display_service.cpp)
3. The worker clears its framebuffer and calls the screen's drawing
   function: `draw_summary_screen()`, `draw_score_screen()`,
   `draw_glance_screen()`,
   `draw_trend_screen()`, `draw_system_screen()` or
   `draw_settings_screen()`. With the Simple layout Summary, Score and the
   glances draw their Simple form instead. It borrows the u8g2 renderer and draws the labels, units and values. The service
   configures the 250 × 122 landscape orientation and passes the complete
   frame to the SSD1680 with the requested refresh.
   [Home layouts](../main/display/screens/ooa_home_screen.cpp) ·
   [Panel interface and driver](../../../components/airgradient-display/README.md)

## Raw and Corrected Readings

The orchestrator retains and logs uncorrected producer readings. The UI manager
uses those readings directly when `display_compensated_values` is false
(the default). When true, it derives a separate display snapshot with corrected
PM2.5, temperature, and humidity. Other fields are unchanged. PM2.5 glance
levels use the displayed value; System sensor status uses the raw readings.
The UI manager reads the corrections from its copy of the settings, which the
orchestrator refreshes before each update; it does not access the settings
service.

Corrections preserve invalid readings. Count-based PM algorithms require
PM0.3 counts as well as valid PM2.5; SPS30 does not provide that count, so
these corrections leave corrected PM2.5 unavailable on that sensor. EPA uses
raw humidity, independently of the displayed humidity correction. The shared
component owns the calculation and fallback rules.
[Supported names](settings.md#named-corrections) ·
[Shared correction behavior](../../../components/airgradient-common/README.md#corrections-and-air-quality)

Each display update uses the current settings, so a correction change takes
effect on the next redraw without changing raw readings or discarding history.
The Settings page does not edit corrections or `display_compensated_values`
and does not request calibration.

## Trend History

The UI manager keeps raw trends of CO₂, PM2.5, PM0.3 particle counts,
temperature, and humidity in RAM for each plot span: 1 h, 24 h and 7 d.
PM0.3 history supplies correction inputs and has no separate Home view.
Each trend holds 180 points, one per bucket of 1/180 of its span (20 s,
8 min and 56 min). Every published average is added to the open bucket of
each span, so changing the span shows history already collected. When a
bucket's time has
passed, it is closed as the mean of its samples, or as a gap when none
arrived; a gap breaks the line. The history starts empty at each boot.
[Trend](../main/ui/ooa_trend.h)

When building a corrected plot, the UI manager corrects each stored point
individually. PM2.5 uses the raw PM0.3 count and humidity from the matching
bucket of the same span. The trends of one span share its bucket clock,
including gaps and ring-buffer rollover. The °F and US AQI units apply after
the corrections. A point that cannot be corrected becomes a gap; changing
the correction or returning to raw display reuses the retained raw history.

A snapshot carries the points as whole numbers in the shown unit
(temperature with one decimal, in °F when chosen; PM2.5 as US AQI when
chosen), oldest first. The axis limits are the range rounded out to
multiples of a step per reading: 100 ppm, 5 µg/m³ or 10 AQI, 1 °C or 2 °F,
and 5 %. [UI manager](../main/ui/ooa_ui_manager.cpp)

## Refresh Policy

`RefreshPolicy` decides when the worker draws and which refresh it uses.
It has no hardware or RTOS calls; the display service calls it under its
mutex. [Refresh policy](../main/display/ooa_refresh_policy.h)

Each update requests a refresh: partial (differential, no flash), fast (one
flash) or full (clears afterimages). Sensor updates ask for partial and are
drawn at most once per display refresh interval (5 s by default, set in
[Settings](#settings)); updates during that interval share the next
frame. An immediate request skips the wait; a view change is immediate and
asks for fast, a change on the Settings screen asks for partial. Requests
merged before the worker draws keep the strongest refresh of their kind, and
an immediate request keeps its own refresh even when an interval update is
pending.

The policy makes a refresh full for the first image, after a failed
refresh, and when 3 minutes have passed since the last full one, which
clears afterimages. A failed
refresh is logged and retried after the interval using the latest snapshot.
A partial refresh sends the whole frame as its region.

## Touch Input

The touch service reports each pad as pressed, then as a short press when
released within 1 s, or as a long press once it has been held 1 s.
[Touch service](touch.md) The UI manager turns these actions into UI
inputs: **Left** and **Right** act when pressed; the middle pad
(`TouchPad::Select`) acts on its short press, a **middle tap**, or, while
still held, on its long press, a **middle hold**. The UI model applies the
input to the UI state and reports which refresh the screen needs, if any,
and whether a setting changed. On Home, a middle tap opens Settings and a
middle hold returns to Summary with a full refresh.
[UI manager](../main/ui/ooa_ui_manager.cpp) · [UI model](../main/ui/ooa_ui_model.h)

## Settings

Settings is a carousel; left and right scroll it and wrap around, and the
centre item is filled. The title reads "Settings", or "Settings > Display"
inside a group, and the top right shows the centre item's position. The pad
legend names left and right, with a dot for the middle pad. The
[Simple layout](#simple-layout) shortens the title and the legend.

The main carousel holds Exit, Display and Maintenance. A middle tap on Exit
returns Home, and on a group opens it at its first item, "Settings",
which returns to the main carousel at that group. In the Display group, a
middle tap steps the centre item to its next value, except Layout, which
opens a Confirm page first. A middle hold returns
Home from any item, and Settings opens again at Exit.
[Settings layout](../main/display/screens/ooa_settings_screen.cpp)

The Maintenance group holds these items:

- **CO₂ calibration** opens a Confirm page ("Calibrate CO2?", "Put it
  outdoors; it starts after 60 s."). Yes opens the Calibration page, which
  counts down 60 s, then shows Calibrating until the sensor reports
  Calibrated, Failed or Not available. A middle tap returns to the group and
  a middle hold returns Home; during the countdown either cancels it, and
  after the request the calibration goes on. S8 calibrates to 400 ppm.
  [Manual CO₂ calibration](sensor_producer.md#manual-co₂-calibration)
- **CO₂ ABC** steps the automatic baseline calibration period: 1, 8, 30, 90
  or 180 days, or Off. The orchestrator requests each saved change from the
  sensor producer. A period set elsewhere shows as "Custom".
  [Automatic baseline calibration](sensor_producer.md#automatic-baseline-calibration)
- **Touch test** opens a page with a cell per pad that counts its touches
  from zero. A middle hold returns to the Maintenance group.
- **Reset settings** opens a Confirm page. Yes restores every setting to
  its default through `Settings::reset()`, in every control mode.
  [Persistent settings](settings.md#reset-and-storage-failures)

A Confirm page shows the question, what the action does, and No and Yes
buttons with No chosen first. Left chooses No, right Yes, and a middle tap
applies the choice and returns to the group. A middle hold returns Home
without a change. Layout asks "Switch to Simple layout?" ("Less text, larger
figures.") or "Switch to Full layout?" ("Names and units on every view.").

Screen navigation: an arrow labelled with an item is a middle tap on that
item. Left and right only scroll or choose, so they are left out.

```mermaid
flowchart TD
    Home --> Settings
    Settings -- Exit or middle hold --> Home
    Settings -- Display --> Display["Settings > Display"]
    Settings -- Maintenance --> Maintenance["Settings > Maintenance"]
    Display -- Settings --> Settings
    Display -- middle hold --> Home
    Display -- Layout --> ConfirmLayout["Confirm"]
    ConfirmLayout -- No or Yes --> Display
    ConfirmLayout -- middle hold --> Home
    Maintenance -- Settings --> Settings
    Maintenance -- middle hold --> Home
    Maintenance -- CO2 calibration --> ConfirmCalibration["Confirm"]
    ConfirmCalibration -- No --> Maintenance
    ConfirmCalibration -- Yes --> Calibration
    ConfirmCalibration -- middle hold --> Home
    Calibration -- back or cancel --> Maintenance
    Calibration -- middle hold --> Home
    Maintenance -- Touch test --> TouchTest["Touch test"]
    TouchTest -- middle hold --> Maintenance
    Maintenance -- Reset settings --> ConfirmReset["Confirm"]
    ConfirmReset -- No or Yes --> Maintenance
    ConfirmReset -- middle hold --> Home
```

| Item | Field | Values | Default |
|---|---|---|---|
| Theme | `display_theme` | Light, Dark | Light |
| Layout | `display_layout` | Full, Simple (after a Confirm page) | Full |
| Frontlight | `display_brightness` | Off, Low, Med, High (0, 33, 67, 100 %: about 0, 5, 10, 15 % duty) | High |
| LED bar | `led_mode` | Off, CO₂, PM2.5, GO IAQS ([RGB bar](led.md#levels)) | CO₂ |
| LED brightness | `led_bar_brightness` | Low, Med, High, Max (20, 50, 75, 100 %) | Max |
| Pad LEDs | `pad_led_timeout` | Always on, 10 s, 30 s, 60 s ([pad LEDs](touch.md#pad-leds)) | Always on |
| Unhealthy alert | `unhealthy_alert` | On, Off ([alert](#air-quality-alert)) | On |
| Temperature | `temperature_unit` | °C, °F | °C |
| PM2.5 unit | `pm_standard` | µg/m³, US AQI | µg/m³ |
| Display refresh | `display_refresh_interval` | 5, 15, 30, 60 s | 5 s |
| Plot span | `plot_span` | 1 h, 24 h, 7 d | 1 h |

The page edits a copy of the settings in effect. Each change is a local
update through `Settings`, which checks configuration control and saves it.
A refused or failed update leaves the page showing the value in effect. A
frontlight or LED brightness that is not one of the four levels, for example
one set by the cloud, shows as "Custom"; a middle tap then moves to the next
level above it. Each plot span keeps its own trend history, so changing the span
shows the history already collected for it.
[Persistent settings](settings.md) · [Choices](../main/ooa_settings.h)

## Air Quality Alert

With Unhealthy alert On, a CO₂ or PM2.5 reading that turns unhealthy while
Home is open starts an alert: CO₂ above 1500 ppm, or PM2.5 at US AQI
Unhealthy or worse, the levels with the unhappy faces. Home switches to
Summary with a fast refresh, and the figure column of that metric blinks,
inverted and normal in turn, every 0.6 s with partial refreshes. When the
metric sits in the reading strip because the GO IAQS score took its column,
the whole area under the marks blinks unless the other metric's column
does. Another metric that turns unhealthy joins the blinking. The alert ends
10 s after the last rise with a full refresh, which clears the afterimages,
back on the view that was open. A touch ends it at once, back on that view,
and the input then applies there. A metric that stays unhealthy does not
start a new alert; it alerts again after it has been healthy. A missing
reading keeps its last state.
[UI manager](../main/ui/ooa_ui_manager.cpp) · [UI model](../main/ui/ooa_ui_model.h)

## Simple Layout

The Simple layout keeps the views and their order and draws them with fewer
labels and larger figures. A layout change asks for a fast refresh.

- **Summary.** CO₂ and PM2.5 in 38 px under a small name and unit, a rule,
  then temperature, humidity (after a drop) and pressure with their units,
  and VOC over NOx in small type. A GO IAQS score takes the half of the
  better reading, which moves to the row in place of VOC and NOx.
- **Score.** The score in 58 px with "/10", the category and letter, the
  Good, Moderate and Unhealthy bands as a bar with a marker over the score,
  and the main cause.
- **CO₂ and PM2.5 glance.** A face for the level at the left, one per
  category from the best, and the reading in 50 px, or 38 px when it does
  not fit, under its name and unit.
- **Settings, Confirm and Touch test.** The title is the path in small type
  ("Settings > Display"), left out on the main carousel. On Settings, side
  slots show the item name only; on Settings and Confirm, the pad legend
  shows the symbols only.

The trends and System look the same in both layouts.
[Home layouts](../main/display/screens/ooa_home_screen.cpp) ·
[Faces](../main/display/screens/ooa_faces.cpp) ·
[Settings layout](../main/display/screens/ooa_settings_screen.cpp)

## Dark Theme

With the Dark theme, the screens are drawn as in the Light theme, and the
display service then inverts the visible pixels, so the panel shows white ink
on black. The RAM padding beyond the 122 visible columns stays white. Header
bars on Summary become a 1 px rule along their bottom, with a 2 px rule along
the top of the reading strip, and the glance level sits under a rule instead
of in a filled band, so no large white areas appear. Changing the theme asks
for a full refresh, as every pixel flips. The display service sets the panel
border to the paper colour, black or white, which the panel applies from the
next full or fast refresh.
[Display service](../main/display/ooa_display_service.cpp) ·
[Panel border](../../../components/airgradient-display/README.md) ·
[Home layouts](../main/display/screens/ooa_home_screen.cpp)

## Frontlight

The board initializes the frontlight at 0% duty. The orchestrator applies
the saved `display_brightness` at startup, which defaults to 100%, and again
after it changes. [Persistent settings](settings.md)

`set_frontlight_brightness(percent)` accepts 0–100. The driver maps this
range linearly to 0–15% duty on GPIO3 using active-high PWM at 5 kHz.
Zero turns the light off. At 100% brightness, the output uses 153 of 1024
ticks per period (14.94% duty). Brightness changes take effect independently
of panel refresh. An unavailable frontlight, an out-of-range value, or a failed write
returns `false`. A frontlight initialization failure still allows the panel
to start. [LEDC frontlight](../main/display/ooa_ledc_frontlight.cpp)

[Display service tests](../tests/ooa_display_service.tests.cpp) cover layout,
refresh batching, refresh modes, failure recovery, and independent brightness control.
[Settings tests](../tests/ooa_settings.tests.cpp) cover defaults, saving
and loading, and values that keep their default.
[Refresh policy tests](../tests/ooa_refresh_policy.tests.cpp) cover the interval,
merging, immediate requests, and when a refresh becomes full.
[UI manager tests](../tests/ooa_ui_manager.tests.cpp) check that each
snapshot preserves its own copy of the readings, that touch actions become
the expected inputs, that glance updates carry their level and refresh,
that trend and System snapshots carry their points and device details, and
that the Settings, Touch test and Confirm snapshots carry their pages. They
also cover a separate trend per plot span and trends in °F and US AQI.
[Trend tests](../tests/ooa_trend.tests.cpp) cover bucket means, gaps and the
oldest point dropping out.
[UI model tests](../tests/ooa_ui_model.tests.cpp) cover view navigation,
Settings navigation and value changes, Touch test, Confirm, the System
sensor status, and the CO₂ and PM2.5 levels.
[Correction integration tests](../tests/ooa_orchestrator.tests.cpp) cover raw
and corrected snapshots, runtime correction changes, invalid inputs, and
history preservation. UI manager tests also cover per-point PM correction,
matching historical humidity, aligned PM count history after rollover, and
corrections applied before the °F conversion.
