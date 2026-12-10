#pragma once
#include <cmath>
#include <cstdint>

// Portable estimator. Its input is measured road speed and total fuel volume
// per cylinder combustion cycle, or a fuel flow already derived from them.
// The CR2 21 28 "momentary fuel amount" is used as that input: at a warm
// 680 rpm idle it reads about 6 mm3/stroke (~0.6 L/h), which matches the
// expected OM612 idle consumption. Treat results as estimates until checked
// against a fill-up.
namespace fuel_economy {
constexpr double kmPerMile = 1.609344;
constexpr double litersPerUsGallon = 3.785411784;

struct Sample {
  uint32_t ms;
  double speedKph, rpm, fuelMm3PerCylinderCycle;
};
// Fuel flow already worked out (for example by the ECU decoder) from one
// reply's own RPM and fuel quantity. running is false when the engine is off.
struct Flow {
  uint32_t ms;
  double speedKph, litersPerHour;
  bool running;
};

enum class InstantState { Missing, EngineOff, NoFuel, Estimated };
struct Instant {
  InstantState state = InstantState::Missing;
  double mpg = 0, litersPerHour = 0;
};

inline bool valid(const Sample& s) {
  return std::isfinite(s.speedKph) && s.speedKph >= 0 && s.speedKph <= 255 &&
         std::isfinite(s.rpm) && s.rpm >= 0 && s.rpm <= 8000 &&
         std::isfinite(s.fuelMm3PerCylinderCycle) &&
         s.fuelMm3PerCylinderCycle >= 0 && s.fuelMm3PerCylinderCycle <= 200 &&
         (s.rpm > 0 || s.fuelMm3PerCylinderCycle == 0);
}
inline bool valid(const Flow& f) {
  return std::isfinite(f.speedKph) && f.speedKph >= 0 && f.speedKph <= 255 &&
         std::isfinite(f.litersPerHour) && f.litersPerHour >= 0 && f.litersPerHour <= 200 &&
         (f.running || f.litersPerHour == 0);
}

inline double litersPerHour(const Sample& s) {
  // OM612: five cylinders, four strokes, one combustion cycle per two revs.
  return s.fuelMm3PerCylinderCycle * s.rpm * (5.0 / 2.0) * 60.0 / 1e6;
}

class Trip {
 public:
  void reset() { *this = Trip{}; }
  void gap() {
    if (live_) interrupted_ = true;
    live_ = false;
  }

  // The caller must pair observations from the same live session, set the
  // expected maximum interval for its sampling cadence, and signal known gaps.
  // Repeating one timestamp does not create distance or fuel.
  void add(const Sample& s, uint32_t maxGapMs) {
    if (!valid(s)) { gap(); return; }
    addFlow({s.ms, s.speedKph, litersPerHour(s), s.rpm > 0}, maxGapMs);
  }
  void addFlow(const Flow& f, uint32_t maxGapMs) {
    if (!valid(f) || !maxGapMs || maxGapMs > 0x7fffffffU) { gap(); return; }
    if (live_) {
      uint32_t dt = f.ms - last_.ms;  // also handles uint32 millis rollover
      if (!dt) return;
      if (dt > 0x7fffffffU) { gap(); return; }
      if (dt <= maxGapMs) {
        double halfHours = dt / 7200000.0;
        km_ += (f.speedKph + last_.speedKph) * halfHours;
        liters_ += (f.litersPerHour + last_.litersPerHour) * halfHours;
        coveredMs_ += dt;
      } else {
        interrupted_ = true;
      }
    }
    last_ = f;
    live_ = true;
  }

  Instant instant(uint32_t now, uint32_t maxAgeMs) const {
    if (!live_ || now-last_.ms > maxAgeMs) return {};
    if (!last_.running) return {InstantState::EngineOff, 0, 0};
    double rate = last_.litersPerHour;
    if (rate <= 0) return {InstantState::NoFuel, 0, 0};
    return {InstantState::Estimated, (last_.speedKph/kmPerMile)/(rate/litersPerUsGallon), rate};
  }

  bool averageMpg(double& mpg) const {
    if (!coveredMs_ || liters_ <= 0) return false;
    mpg = (km_/kmPerMile)/(liters_/litersPerUsGallon);
    return true;
  }
  // Restores saved totals after a restart; the next sample starts a segment.
  void restore(double km, double liters, uint64_t coveredMs) {
    reset();
    if (std::isfinite(km) && km >= 0 && std::isfinite(liters) && liters >= 0) {
      km_ = km; liters_ = liters; coveredMs_ = coveredMs;
    }
  }
  bool interrupted() const { return interrupted_; }
  uint64_t coveredMs() const { return coveredMs_; }
  double km() const { return km_; }
  double liters() const { return liters_; }

 private:
  Flow last_{};
  bool live_ = false, interrupted_ = false;
  uint64_t coveredMs_ = 0;
  double km_ = 0, liters_ = 0;
};
}
