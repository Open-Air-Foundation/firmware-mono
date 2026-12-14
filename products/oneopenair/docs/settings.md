# Persistent Settings

OneOpenAir keeps its active configuration in `Settings` on the main task.
`SettingsData` supplies the defaults and is the value callers copy when
requesting an update. The board owns the NVS store. At boot, `app_main()`
loads the settings before the orchestrator applies them to the display and
starts the sensor producer.
[Settings interface](../main/ooa_settings.h) · [Application entry point](../main/main.cpp)

## Fields and Storage

Each field has a typed key in the `oneopenair` NVS namespace. The table uses
firmware field names. The shared fields follow the local API v1 vocabulary.
`display_compensated_values`, `display_refresh_interval`, `plot_span`,
`display_theme`, `display_layout`, `unhealthy_alert`, `pad_led_timeout`,
`extended_pm_measures`, and `offline_mode` are product-local. The update
interface is C++ only in this firmware. A local HTTP endpoint and cloud
configuration transport are future integrations.
[v1 configuration catalog](../../../docs/local_http_api.md#read-configuration)

| Field | NVS Key | Default | Accepted Values |
|---|---|---|---|
| `country` | `ctry` | `TH` | Two ASCII letters, either case |
| `temperature_unit` | `tu` | Celsius | Celsius (0), Fahrenheit (1) |
| `pm_standard` | `pms` | `ugm3` | µg/m³ (0), US AQI (1) |
| `display_brightness` | `db` | 100 | 0–100% frontlight brightness |
| `display_compensated_values` | `dcv` | false | Boolean |
| `led_mode` | `lm` | CO₂ | CO₂ (0), PM (1), IAQS (2), off (3) |
| `led_bar_brightness` | `lbb` | 100 | 0–100% |
| `display_refresh_interval` | `dri` | 5 | 5, 15, 30 or 60 seconds |
| `plot_span` | `psp` | 60 | 60, 1440 or 10080 minutes |
| `display_theme` | `dth` | Light | Light (0), Dark (1) |
| `display_layout` | `dly` | Full | Full (0), Simple (1) |
| `unhealthy_alert` | `ual` | true | Blink CO₂ or PM2.5 when it turns unhealthy |
| `pad_led_timeout` | `plt` | 0 | 0 (always lit), 10, 30 or 60 seconds |
| `co2_abc_days` | `cad` | 8 | 0 disables automatic baseline calibration, otherwise 1–200 days |
| `tvoc_learning_offset` | `tlo` | 12 | 1–1000 hours |
| `nox_learning_offset` | `nlo` | 12 | 1–1000 hours |
| `extended_pm_measures` | `epm` | false | Boolean |
| `offline_mode` | `offl` | false | Boolean, set through `set_offline_mode()` |
| `cloud_connection` | `ce` | true | Boolean, set through `set_cloud_connection()` |
| `post_data_to_cloud` | `pdc` | true | Boolean, permits measurement uploads |
| `configuration_control` | `cc` | Both | Cloud (0), Local (1), Both (2) |
| `http_domain` | `hd` | Empty string | Up to 255 bytes, excluding embedded NUL |
| `mqtt_broker_url` | `mbu` | Empty string | Up to 255 bytes, excluding embedded NUL |

The three connectivity preferences are stored independently. For example,
turning cloud connectivity back on preserves a disabled upload preference.
Network service integration will apply those preferences. The display
applies the others: the orchestrator applies the frontlight brightness and
refresh interval, and the UI shows temperatures and PM2.5 in the chosen units
and trends over the chosen plot span. The device Settings page edits five of
the fields, and its Maintenance group can reset all of them.
[Display behavior](display.md#settings)

### Named Corrections

`corrections` contains separate PM2.5, temperature, and humidity settings.
Each stores the algorithm name as a string alongside the shared calculation
parameters. The string is authoritative: loading and updating settings derive
the calculation enum from it. Enum values are not persisted. This preserves
batch identifiers for later configuration responses.
[Correction settings and resolver](../main/ooa_corrections.h) ·
[Local API v1 correction shape](../../../docs/local_http_api.md#correction-object)

The following fields are relative to `SettingsData::corrections`.

| Field | NVS Key | Default | Accepted Values |
|---|---|---|---|
| `pm25.algorithm` | `mc_pa` | `none` | Supported PM name below |
| `pm25.correction.scaling_factor` | `mc_ps` | 1 | Finite float |
| `pm25.correction.intercept` | `mc_pi` | 0 | Finite float |
| `pm25.correction.use_epa2021` | `mc_pe` | false | Boolean |
| `temperature.algorithm` | `mc_ta` | `none` | `none`, `custom` |
| `temperature.correction.scaling_factor` | `mc_ts` | 1 | Finite float |
| `temperature.correction.intercept` | `mc_ti` | 0 | Finite float |
| `humidity.algorithm` | `mc_ha` | `none` | `none`, `custom` |
| `humidity.correction.scaling_factor` | `mc_hs` | 1 | Finite float |
| `humidity.correction.intercept` | `mc_hi` | 0 | Finite float |

PM names are case-sensitive and resolve as follows.

| Setting Name | Shared Calculation Algorithm |
|---|---|
| `none` | `None` |
| `epa_2021` | `Epa2021` |
| `custom` | `CustomViaPm03Count` |
| `factory_calibration` | `FactoryCalibrationViaPm03Count` |
| `custom_via_pm25_raw` | `CustomViaPm25Raw` |
| Any name beginning with `slr_`, without an embedded NUL | `Pms5003Batch` |

For Indoor, `factory_calibration` and `custom` use PM0.3 particle counts.
The existing shared `FactoryCalibration` enum used by Go retains its PM2.5
mass-based meaning. The batch prefix selects the calculation; the supplied
scale and intercept provide its coefficients, with no firmware lookup by
batch identifier. Temperature and humidity `custom` settings select their
independent linear calculations. Unsupported names and nonfinite coefficients
are rejected, including coefficients on disabled corrections.
[Shared calculations, units, and validity](../../../components/airgradient-common/README.md#corrections-and-air-quality) ·
[Name resolution](../main/ooa_corrections.cpp)

## Boot Restore and Diagnostics

`load()` starts from defaults and reads each key independently. A missing
key, invalid value, or failed read leaves that field at its default. Other
valid keys are still restored. Loading performs no writes. An empty store
returns `NOT_FOUND`; a backend read error returns `ERROR` and the application
logs a warning before continuing startup.

Each correction group is restored only when all its keys are present and
valid, including the PM EPA flag. An incomplete or invalid group keeps its
disabled defaults without preventing the other groups from loading.

At the end of every load, `OneOpenAirSettings` logs the effective values,
including defaults and correction names and coefficients. Enum fields appear
as the integers in the table. Endpoint strings containing `@`, `?`, or `#`
appear as `<redacted>`.
[Persistence and logging](../main/ooa_settings.cpp)

The orchestrator applies the saved frontlight brightness and passes ABC and
both learning offsets together to `SensorProducer::start()`. The producer
applies them before its sampling loop and logs the outcomes without emitting
runtime completion events. Display snapshots use the active corrections and
`display_compensated_values` from their first build.
[Sensor startup](sensor_producer.md#startup-configuration) ·
[Display corrections](display.md#raw-and-corrected-readings)

## Updating Settings

On the main task, copy `settings.data()`, edit the desired fields, and pass
the complete target to `update()` with the request source. This example
requests 40% brightness from a local caller.

```cpp
SettingsData target = settings.data();
target.display_brightness = 40;
const auto result = settings.update(SettingsSource::Local, target);
```

Correction enums are derived from their names before comparison. An identical
target returns `Unchanged` before checking ownership or touching storage.
For a changed target, the current control mode and the fields that differ
determine whether the whole request is allowed.

| Current Control | Local Changes | Cloud Changes |
|---|---|---|
| Both | Accepted | Accepted for cloud-writable fields |
| Local | Accepted | Rejected |
| Cloud | Accepted if the same request restores control to Local or Both | Accepted for cloud-writable fields |

Only a local request can change `configuration_control`, `http_domain`, or
`post_data_to_cloud`. Both sources must use the existing values for the two
device-managed fields, `offline_mode` and `cloud_connection`. Their dedicated
setters operate independently of control mode. All other fields follow the
source rules in the table.

A disallowed change returns `Forbidden`. An allowed request with an invalid
value returns `Invalid`. Both outcomes leave storage and active values intact.
A valid update writes the changed keys, commits once, and then makes the
target active and returns `Applied`. A changed correction group writes all
of its keys, including coefficients still at their defaults. Callers read
the active values through `settings.data()`.
[Settings implementation](../main/ooa_settings.cpp)

The display uses changed corrections on its next redraw and retains the raw
history. `Settings::update()` does not submit sensor commands. Applying ABC
or learning changes at runtime requires a separate
[sensor producer request](sensor_producer.md#runtime-requests-and-results);
those requests do not persist settings. The caller must distinguish a saved
setting, an accepted request, and the eventual hardware result. UI controls
and local-server/cloud wiring for these requests are not implemented.

## Reset and Storage Failures

`settings.reset()` takes no source and works in every control mode. It writes
all defaults, including complete correction groups, and commits once, even
when the active values already equal the defaults. This also repairs stored
values that fell back to defaults at boot. Its scope is the fields in
`SettingsData`. It performs no reboot or Wi-Fi credential removal.
The device runs it from Settings > Maintenance > Reset settings, so a device
reset also clears corrections and restores the default ABC period and gas
learning offsets; the sensor producer uses those from the next boot.

A failed write or commit returns `StorageError` and keeps the previous
in-memory configuration. Since individual key writes can take effect before
commit, the firmware attempts to restore the previous values. A second
storage failure is logged and may leave partially written values in NVS.
[Reset and failure tests](../tests/ooa_settings.tests.cpp)

## Verification

[Settings tests](../tests/ooa_settings.tests.cpp) cover restore, validation,
ownership, writes, reset, and error recovery using a fake store.
[Correction persistence tests](../tests/ooa_correction_settings.tests.cpp)
cover complete-group restore and writes, name preservation, enum resolution,
and storage failure recovery.

### Checking Persistence on Hardware

On a ONE Gen 10 unit with Local or Both control, open Settings and change
Frontlight (for example from Med to High). Confirm the frontlight changes at
once. Reboot with the NVS partition intact. Check the `OneOpenAirSettings`
boot log for `display_brightness=100` (or the chosen value) and confirm that
the frontlight uses it. Restore the original level from the Settings page.
The physical reboot check verifies the ESP32-C5 NVS path.
[Host test commands](../README.md#build-and-test)
