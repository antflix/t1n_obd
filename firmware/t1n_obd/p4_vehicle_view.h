#pragma once
#include "startup_check.h"
#include "wheel_balance.h"
// What the touchscreen needs from the start-up check and wheel balance. Filled
// on the diagnostic task (39_vehicle_checks.ino), copied under the snapshot lock.
struct P4StartupView {
  uint32_t generation, elapsedMs;
  bool active, finished;
  startup::State overall;
  startup::Item item[startup::Count];
};
struct P4WheelView {
  uint8_t source;  // 0 none, 1 transmission (rpm), 2 ABS (km/h)
  bool fresh, moving, turning, hasKmh, averageReady;
  uint32_t ageMs, samples;
  float value[4], kmh[4], share[4], average[4];
  wheels::Level level[4];
};
struct P4VehicleView { P4StartupView startup; P4WheelView wheels; };
