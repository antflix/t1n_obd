#pragma once
#include <math.h>
#include <stdint.h>
#include "health_limits.h"
// Start-up check: after each engine start, a handful of readings the ECU and
// transmission already report are compared with what they should be at idle.
// Each check settles as soon as its readings arrive (a few seconds for the
// fast groups, about 20 s for battery and supply pressures). Nothing here sends
// a request: it only reads the values the live polling already collects.
// Shared by the touchscreen and /api/startup-check.
namespace startup {
enum class State : uint8_t { Waiting, Pass, Warn, Fail, Skipped };
enum Check : uint8_t { Idle, Rail, BoostSensor, Air, FuelSupply, Charging, SensorSupply, Transmission, Faults, Count };
inline const char *checkId(uint8_t c) {
  static const char *const ids[Count] = {"idle", "rail", "boostSensor", "air", "fuelSupply", "charging", "sensorSupply", "transmission", "faults"};
  return c < Count ? ids[c] : "";
}
inline const char *checkTitle(uint8_t c) {
  static const char *const titles[Count] = {"Idle speed", "Rail pressure", "Boost sensor", "Air mass (EGR)", "Fuel supply pressure",
                                            "Charging voltage", "Sensor 5 V supply", "Transmission", "Fault codes"};
  return c < Count ? titles[c] : "";
}
inline const char *stateName(State s) {
  return s == State::Pass ? "pass" : s == State::Warn ? "warn" : s == State::Fail ? "fail" : s == State::Skipped ? "skipped" : "waiting";
}

struct Sample { float v; uint32_t at; bool valid; };
// ECU units: rpm, bar, hPa, kg/h, V, km/h, %.
struct Inputs {
  Sample rpm, idleTarget, speed, pedal, rail, railTarget, boost, atmos, maf, mafTarget, lowFuel, lowFuelMin;
  Sample battery, tcmBattery, supply1, supply2, limp;
  // Fault codes from the automatic scans: scanned is true once the engine has
  // been read this power-up. unread: codes not yet seen by the driver.
  bool scanned;
  uint8_t unread, engineActive, engineStored, transmission;
};

struct Item {
  State state;
  float value, reference;  // the reading and what it is compared with (NAN if none)
  uint8_t note;            // why a check was skipped or what it found (Note)
};
enum Note : uint8_t { None, NoReading, Moved, Unread, ActiveCodes, StoredCodes, Limp, LowSide, HighSide };

constexpr uint32_t SettleMs = 4000;     // let the start flare and first replies pass
constexpr uint32_t AirSettleMs = 10000; // the EGR loop needs a little longer
constexpr uint32_t TimeoutMs = 60000;   // anything not read by now is skipped
constexpr float MovingKmh = 8;

struct Checker {
  Item item[Count];
  uint32_t startedAt = 0, finishedAt = 0;
  bool active = false;  // a check is running or has a result for this start
  uint32_t generation = 0;

  void begin(uint32_t now) {
    for (auto &i : item) i = {State::Waiting, NAN, NAN, None};
    startedAt = now; finishedAt = 0; active = true; generation++;
  }
  bool finished() const { return active && finishedAt; }
  State overall() const {
    State worst = State::Pass;
    for (const auto &i : item) {
      if (i.state == State::Waiting) return State::Waiting;
      if (i.state == State::Fail) worst = State::Fail;
      else if (i.state == State::Warn && worst != State::Fail) worst = State::Warn;
    }
    return worst;
  }
  uint8_t count(State s) const { uint8_t n = 0; for (const auto &i : item) n += i.state == s; return n; }

  // Fresh: read after the engine started and settled, and not older than 15 s.
  bool fresh(const Sample &s, uint32_t now, uint32_t settle = SettleMs) const {
    return s.valid && isfinite(s.v) && int32_t(s.at - (startedAt + settle)) >= 0 && uint32_t(now - s.at) < 15000;
  }
  void set(uint8_t c, State s, float value, float reference, uint8_t note = None) {
    if (item[c].state != State::Waiting) return;
    item[c] = {s, value, reference, note};
  }
  static State band(float gap, float warn, float bad) {
    gap = fabsf(gap);
    return gap > bad ? State::Fail : gap > warn ? State::Warn : State::Pass;
  }

  void tick(const Inputs &in, uint32_t now) {
    if (!active || finishedAt) return;
    const bool moving = fresh(in.speed, now, 0) && in.speed.v > MovingKmh;
    const bool idling = fresh(in.rpm, now) && in.rpm.v > health::RunningRpm && fresh(in.speed, now, 0) && in.speed.v < 2 &&
                        (!in.pedal.valid || in.pedal.v < 5);
    // Idle checks need the van still with the pedal up.
    if (idling) {
      if (fresh(in.idleTarget, now)) set(Idle, band(in.rpm.v - in.idleTarget.v, 60, 150), in.rpm.v, in.idleTarget.v);
      if (fresh(in.rail, now) && fresh(in.railTarget, now)) {
        const float t = in.railTarget.v;
        set(Rail, band(in.rail.v - t, fmaxf(0.10f * t, 30), fmaxf(0.20f * t, 60)), in.rail.v, t);
      }
      if (fresh(in.boost, now) && fresh(in.atmos, now)) set(BoostSensor, band(in.boost.v - in.atmos.v, 60, 120), in.boost.v, in.atmos.v);
      if (fresh(in.maf, now, AirSettleMs) && fresh(in.mafTarget, now, AirSettleMs)) {
        const float t = in.mafTarget.v;
        set(Air, band(in.maf.v - t, fmaxf(0.20f * t, 10), fmaxf(0.35f * t, 20)), in.maf.v, t);
      }
    }
    if (fresh(in.lowFuel, now) && fresh(in.lowFuelMin, now)) {
      const float a = in.lowFuel.v, m = in.lowFuelMin.v;
      set(FuelSupply, a < m ? State::Fail : a < m * 1.15f ? State::Warn : State::Pass, a, m, a < m * 1.15f ? LowSide : None);
    }
    {
      const Sample &b = fresh(in.battery, now) ? in.battery : in.tcmBattery;
      if (fresh(b, now)) {
        const health::Level l = health::battery(b.v, true);
        set(Charging, l == health::Level::Bad ? State::Fail : l == health::Level::Warn ? State::Warn : State::Pass, b.v, NAN,
            b.v < health::BatteryWarnLow ? LowSide : b.v > health::BatteryWarnHigh ? HighSide : None);
      }
    }
    if (fresh(in.supply1, now) && fresh(in.supply2, now)) {
      const float g = fmaxf(fabsf(in.supply1.v - 5), fabsf(in.supply2.v - 5));
      const float worst = fabsf(in.supply1.v - 5) >= fabsf(in.supply2.v - 5) ? in.supply1.v : in.supply2.v;
      set(SensorSupply, band(g, 0.15f, 0.25f), worst, 5);
    }
    if (fresh(in.limp, now, 0)) set(Transmission, in.limp.v > 0.5f ? State::Fail : State::Pass, in.limp.v, NAN, in.limp.v > 0.5f ? Limp : None);
    if (in.scanned) {
      const float codes = float(in.engineActive + in.engineStored + in.transmission);
      if (in.unread) set(Faults, State::Fail, in.unread, NAN, Unread);
      else if (in.engineActive) set(Faults, State::Warn, codes, NAN, ActiveCodes);
      else if (in.engineStored || in.transmission) set(Faults, State::Pass, codes, NAN, StoredCodes);
      else set(Faults, State::Pass, 0, NAN);
    }
    // Driving off before the idle checks ran: they cannot be judged this time.
    if (moving) for (uint8_t c = Idle; c <= Air; c++) set(c, State::Skipped, NAN, NAN, Moved);
    if (uint32_t(now - startedAt) >= TimeoutMs) for (uint8_t c = 0; c < Count; c++) set(c, State::Skipped, NAN, NAN, NoReading);
    if (overall() != State::Waiting) finishedAt = now ? now : 1;
  }
};
}  // namespace startup
