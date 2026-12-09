#pragma once
#include <cmath>
// One definition of the reading colors shown by the web API (engineHealth) and
// the touchscreen. Inputs are ECU units (°C, V). These are display states; the
// critical alert rules remain the authority for warnings and acknowledgement.
namespace health {
enum class Level : unsigned char { Neutral, Ok, Warn, Bad };

constexpr double CoolantWarnC = 105, CoolantBadC = 115;
constexpr double OilWarnC = 120, OilBadC = 130;
constexpr double BatteryBadLow = 12.5, BatteryBadHigh = 15.2;
constexpr double BatteryWarnLow = 13.2, BatteryWarnHigh = 14.7;
constexpr double RunningRpm = 400;

inline Level coolant(double c) { return c > CoolantBadC ? Level::Bad : c > CoolantWarnC ? Level::Warn : Level::Neutral; }
inline Level oilTemp(double c) { return c > OilBadC ? Level::Bad : c > OilWarnC ? Level::Warn : Level::Neutral; }
// Charging voltage is judged only with the engine running above 400 rpm.
inline Level battery(double v, bool running) {
  if (!running) return Level::Neutral;
  if (v < BatteryBadLow || v > BatteryBadHigh) return Level::Bad;
  if (v < BatteryWarnLow || v > BatteryWarnHigh) return Level::Warn;
  return Level::Ok;
}
inline bool engineRunning(bool rpmValid, double rpm) { return rpmValid && std::isfinite(rpm) && rpm > RunningRpm; }
inline const char *name(Level l) {
  return l == Level::Bad ? "bad" : l == Level::Warn ? "warn" : l == Level::Ok ? "ok" : "neutral";
}
}  // namespace health
