/**
 * AirGradient OneOpenAir — LED indication worker
 *
 * Receives task notifications and renders each requested indication or air
 * quality frame on the bar.
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "ooa_led_service.h"

#include "ag_log.h"

namespace {
constexpr char TAG[] = "LedService";
constexpr uint32_t TASK_STACK_BYTES = 3072;
constexpr uint32_t TASK_PRIORITY = 3;
constexpr Rgb WIFI_CONNECTED_COLOR{0, 255, 0};
// Notification value of a pending frame; indications use their enum value.
constexpr uint32_t FRAME_SIGNAL = 0x100;

bool same(const led_levels::Frame &a, const led_levels::Frame &b) {
  for (size_t i = 0; i < a.size(); ++i) {
    if (a[i].r != b[i].r || a[i].g != b[i].g || a[i].b != b[i].b) {
      return false;
    }
  }
  return true;
}
} // namespace

LedService::~LedService() {
  if (_task) {
    RTOS::task_delete(_task);
  }
}

bool LedService::init(LedBar &bar) {
  if (!bar.init()) {
    return false;
  }
  _bar = &bar;
  return true;
}

bool LedService::start() {
  if (!_bar || _task) {
    return true;
  }
  if (!_frame_mutex.is_valid()) {
    return false;
  }
  return RTOS::task_create(task_entry, "led_service", TASK_STACK_BYTES, this, TASK_PRIORITY,
                           &_task);
}

void LedService::show(LedIndication indication) {
  if (_task) {
    RTOS::task_notify_send(_task, static_cast<uint32_t>(indication));
  }
}

void LedService::show(const led_levels::Frame &frame, int brightness_percent) {
  if (!_task) {
    return;
  }
  _frame_mutex.lock();
  _pending = led_levels::scaled(frame, brightness_percent);
  _frame_mutex.unlock();
  RTOS::task_notify_send(_task, FRAME_SIGNAL);
}

void LedService::task_entry(void *arg) {
  auto &led_service = *static_cast<LedService *>(arg);
  for (;;) {
    led_service.process_next_indication();
  }
}

void LedService::show_pending_frame() {
  _frame_mutex.lock();
  const led_levels::Frame frame = _pending;
  _frame_mutex.unlock();
  if (_shown_valid && same(frame, _shown)) {
    return;
  }
  _shown_valid = _bar->show(frame.data(), frame.size());
  _shown = frame;
  if (!_shown_valid) {
    AG_LOGW(TAG, "LED bar write failed");
  }
}

void LedService::process_next_indication() {
  uint32_t value;
  if (!RTOS::task_notify_wait(&value, UINT32_MAX)) {
    return;
  }
  if (value == FRAME_SIGNAL) {
    show_pending_frame();
    return;
  }
  switch (static_cast<LedIndication>(value)) {
  case LedIndication::WifiConnected:
    _shown_valid = false;
    if (!_bar->fill(WIFI_CONNECTED_COLOR)) {
      AG_LOGW(TAG, "LED bar fill failed");
    }
    break;
  }
}
