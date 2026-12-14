/**
 * AirGradient OneOpenAir — LED service
 *
 * Accepts indication and air quality requests for the LED worker.
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#ifndef OOA_LED_SERVICE_H
#define OOA_LED_SERVICE_H

#include "ooa_led_hal.h"
#include "ooa_led_levels.h"
#include "rtos.h"

enum class LedIndication : uint32_t { WifiConnected };

class LedService {
public:
  LedService() = default;
  ~LedService();
  LedService(const LedService &) = delete;
  LedService &operator=(const LedService &) = delete;

  // Called once before start if a bar is fitted. The board owns the bar.
  bool init(LedBar &bar);
  bool start();
  // The worker shows the latest pending request. Both are ignored when the
  // worker is unavailable.
  void show(LedIndication indication);
  // Shows frame at brightness_percent (0..100) of its colors. The worker skips
  // the write when the bar already shows the same scaled frame.
  void show(const led_levels::Frame &frame, int brightness_percent);

private:
#ifdef TEST_HOST
  friend class LedServiceTestAccess;
#endif
  static void task_entry(void *arg);
  void process_next_indication();
  void show_pending_frame();

  LedBar *_bar = nullptr;
  RtosTaskHandle _task = nullptr;
  RtosMutex _frame_mutex;
  led_levels::Frame _pending{}; // guarded by _frame_mutex
  // Worker only: the scaled frame on the bar, if the last write succeeded.
  led_levels::Frame _shown{};
  bool _shown_valid = false;
};

#endif // OOA_LED_SERVICE_H
