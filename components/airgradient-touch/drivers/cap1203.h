/**
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef CAP1203_H
#define CAP1203_H

#include "cap_touch_sensor.h"

#include "driver/i2c_master.h"

#include <cstdint>

// CAP1203 3-channel capacitive touch sensor driver (Microchip Technology).
// Communicates over I2C. The I2C bus must be initialised by the caller before
// init() is called; this driver registers and removes its own device handle.
//
// Supports: noise detection, manual recalibration, per-channel thresholds,
// global sensitivity control, and selective channel/interrupt enable masks.
class CAP1203 final : public CapTouchSensor {
public:
  struct Config {
    // Channels to enable for touch detection. Bitmask of TouchChannel flags.
    uint8_t enabled_channels = TouchChannel::ALL;

    // Channels that drive the interrupt line. Bitmask of TouchChannel flags.
    uint8_t interrupt_channels = TouchChannel::ALL;

    // Channels with the repeat rate enabled. Bitmask of TouchChannel flags.
    // Default matches the chip power-on default (all enabled): while a touch is
    // held, the chip re-asserts the interrupt at the repeat rate. Clearing a
    // channel's bit makes that channel interrupt only on press and release,
    // giving a clean two-edge stream for gesture detection.
    uint8_t repeat_rate_channels = TouchChannel::ALL;

    // Global sensitivity: delta_sense 0–7 (0 = most sensitive, 7 = least).
    uint8_t delta_sense = 2;

    // Base capacitance shift 0–15. Matches the chip power-on default (0x0F).
    // Lowering this alters the internal delta-count normalization and can
    // prevent weaker channels from reaching the detection threshold.
    uint8_t base_shift = 0x0F;

    // Per-channel touch detection thresholds. Range 0–127.
    uint8_t threshold_ch1 = 64;
    uint8_t threshold_ch2 = 64;
    uint8_t threshold_ch3 = 64;

    // I2C bus speed.
    uint32_t scl_speed_hz = 100000;

    // I2C transaction timeout.
    int timeout_ms = 1000;
  };

  /// One sweep of everything the chip will tell you about its three pads.
  /// Read-only and non-disturbing: nothing here clears a latch, because on
  /// this part status only clears on an explicit write to MAIN_CONTROL.
  struct Diagnostics {
    uint8_t general_status;  ///< 0x02: b6 BC_OUT, b5 ACAL_FAIL, b4 PWR, b2 MULT, b1 MTP, b0 TOUCH
    uint8_t sensor_status;   ///< 0x03: which pads read as touched
    uint8_t noise_flags;     ///< 0x0A: per-pad noise, self-clearing
    uint8_t base_out_limit;  ///< 0x2E: per-pad base count outside +/-12.5%
    uint8_t cal_active;      ///< 0x26: set = calibration pending or failed
    uint8_t sensitivity;     ///< 0x1F: b6:4 DELTA_SENSE, b3:0 BASE_SHIFT
    int8_t delta[3];         ///< 0x10-0x12: signed, saturates at +127 / -128
    uint8_t base[3];         ///< 0x50-0x52: resting reference, 0xC8 = never calibrated
    uint16_t calibration[3]; ///< 0xB1-0xB3 + 0xB9: 10-bit analog trim, 0 or 1023 = failed
    uint8_t threshold[3];    ///< 0x30-0x32: read back, not what we think we wrote
  };

  /// True when the analog trim for this pad ran out of range, which no
  /// threshold or sensitivity change can rescue (datasheet 5.27, p.44).
  static bool calibration_failed(uint16_t value) { return value == 0 || value == 0x3FF; }

  static constexpr uint8_t PRODUCT_ID = 0x6D;
  static constexpr uint8_t DEFAULT_ADDRESS = 0x28;

  // Constructs the driver. init() must be called before any other method.
  // i2c_bus: a pre-initialised I2C master bus handle.
  explicit CAP1203(i2c_master_bus_handle_t i2c_bus, uint8_t address = DEFAULT_ADDRESS);
  CAP1203(i2c_master_bus_handle_t i2c_bus, uint8_t address, const Config &config);
  ~CAP1203() override;
  CAP1203(const CAP1203 &) = delete;
  CAP1203 &operator=(const CAP1203 &) = delete;

  // CapTouchSensor interface
  bool init() override;
  bool set_sleep(bool asleep) override;
  bool read(TouchData &out) override;
  bool supports_noise() const override { return true; }
  bool supports_calibration() const override { return true; }
  bool calibrate(uint8_t channel_mask) override;
  // sensitivity: DELTA_SENSE code 0-7; threshold: 0-127.
  bool set_sensitivity(uint8_t sensitivity, uint8_t threshold) override;

  // Clears the interrupt line. Reads MAIN_CONTROL to clear the INT bit, then
  // reads GENERAL_STATUS to latch-clear the touch status flags.
  // Call from task context after reading the touch state.
  bool clear_interrupt() override;

  /// Sensitivity multiplier for a DELTA_SENSE code, 0..7 (datasheet Table
  /// 5-7, p.25): 0 is 128x and each step halves it down to 1x.
  static uint8_t delta_sense_multiplier(uint8_t code) {
    return static_cast<uint8_t>(code > 7 ? 0 : (128u >> code));
  }

  /// Change DELTA_SENSE in place, leaving BASE_SHIFT and the thresholds as
  /// they are.  Diagnostic use: the gain is a plain multiplier on the delta
  /// count, so a reading taken at one setting scales to any other.
  bool set_delta_sense(uint8_t code);

  /// Set all three touch thresholds, 0..127.  Diagnostic use: below its
  /// threshold a pad's reading feeds the automatic recalibration (datasheet
  /// 4.4.1), so a held press the chip does not call a touch fades into the
  /// base count.
  bool set_threshold(uint8_t value);

  /// Read every diagnostic register in one sweep.  All-or-nothing: false
  /// leaves @p out untouched rather than half-filled.
  bool read_diagnostics(Diagnostics &out);

private:
  bool _read_reg(uint8_t reg, uint8_t &out);
  bool _write_reg(uint8_t reg, uint8_t val);
  bool _apply_config();
  void _rm_device();

  i2c_master_bus_handle_t _i2c_bus;
  i2c_master_dev_handle_t _dev_handle{nullptr};
  uint8_t _address;
  Config _config;

  // Register addresses
  static constexpr uint8_t REG_MAIN_CONTROL = 0x00;
  static constexpr uint8_t MAIN_STANDBY = 1u << 5;
  static constexpr uint8_t MAIN_DEEP_SLEEP = 1u << 4;
  static constexpr uint8_t MAIN_INTERRUPT = 1u << 0;
  static constexpr uint8_t REG_GENERAL_STATUS = 0x02;
  static constexpr uint8_t REG_SENSOR_INPUT_STATUS = 0x03;
  static constexpr uint8_t REG_NOISE_FLAG_STATUS = 0x0A;
  static constexpr uint8_t REG_SENSITIVITY_CONTROL = 0x1F;
  static constexpr uint8_t REG_SENSOR_INPUT_ENABLE = 0x21;
  static constexpr uint8_t REG_CALIBRATION_ACTIVATE = 0x26;
  static constexpr uint8_t REG_INTERRUPT_ENABLE = 0x27;
  static constexpr uint8_t REG_REPEAT_RATE_ENABLE = 0x28;
  static constexpr uint8_t REG_DELTA_CH1 = 0x10;
  static constexpr uint8_t REG_BASE_OUT_LIMIT = 0x2E;
  static constexpr uint8_t REG_THRESHOLD_CH1 = 0x30;
  static constexpr uint8_t REG_THRESHOLD_CH2 = 0x31;
  static constexpr uint8_t REG_THRESHOLD_CH3 = 0x32;
  static constexpr uint8_t REG_BASE_COUNT_CH1 = 0x50;
  static constexpr uint8_t REG_CALIBRATION_CH1 = 0xB1;
  static constexpr uint8_t REG_CALIBRATION_LSB = 0xB9;
  static constexpr uint8_t REG_PRODUCT_ID = 0xFD;
  static constexpr uint8_t REG_MANUFACTURER_ID = 0xFE;
  static constexpr uint8_t REG_REVISION = 0xFF;

  // Expected identity values
  static constexpr uint8_t EXPECTED_MANUFACTURER_ID = 0x5D;
};

#endif // CAP1203_H
