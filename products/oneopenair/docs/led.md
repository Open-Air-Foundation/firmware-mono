# RGB Bar Service

The LED bar shows the air quality of the LED mode chosen in
[Settings](display.md#settings): CO₂, PM2.5 or GO IAQS, or nothing when it is
Off. The orchestrator builds the bar from the readings the display shows,
corrected when the display shows corrected values, after each sensor event,
at startup and after a settings change, and passes it to the LED service
with the saved brightness. [Orchestrator](orchestrator.md#event-handling)

## Levels

`led_levels::frame()` returns the color of each of the 11 pixels for a mode
and the readings. It has no hardware calls. Pixels light from the last one
down. [LED levels](../main/led/ooa_led_levels.cpp)

| Mode | Pixels lit | Color |
|---|---|---|
| CO₂ | One per level, levels 1–9 | CO₂ category |
| PM2.5 | One per level, levels 1–10, nine at most | US AQI category of PM2.5 |
| GO IAQS | 11 − score: 1 for a score of 10, 11 for 0 | GO IAQS category |
| Off | None | — |

| Level | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|---|---|---|---|
| CO₂ up to (ppm) | 600 | 800 | 1000 | 1250 | 1500 | 1750 | 2000 | 3000 | above | — |
| PM2.5 up to (µg/m³) | 5 | 9 | 20 | 35.4 | 45 | 55.4 | 100 | 125.4 | 225.4 | above |

The colors and the GO IAQS score come from the shared air quality functions.
The top level (CO₂ above 3000 ppm, PM2.5 above 225.4 µg/m³) lights nine
pixels purple and red in turn, as on ONE Gen 9.
The bar is dark while the mode has no valid reading; GO IAQS needs CO₂ or
PM2.5. [Air quality](../../../components/airgradient-common/README.md#corrections-and-air-quality)

## Worker

`LedService::show(frame, brightness_percent)` scales each channel to the
brightness, stores the frame under a mutex and notifies the worker. The
worker writes the latest frame through the board's `LedBar` interface,
unless the bar already shows the same scaled frame. A failed write is logged
and the next frame is written in full. `show(LedIndication::WifiConnected)`
fills the bar green; the indication is reserved for Wi-Fi integration and the
next frame replaces it. If the bar or worker is unavailable, requests have no
effect. The Gen 10 RMT driver writes the 11 GRB pixels.
[LED service](../main/led/ooa_led_service.cpp) ·
[RMT driver](../main/led/ooa_rmt_led_bar.cpp)

[LED level tests](../tests/ooa_led_levels.tests.cpp) cover the levels,
colors, pixel counts and scaling.
[LED service tests](../tests/ooa_led_service.tests.cpp) cover notification
handling, repeated frames, failed writes and unavailable hardware.
