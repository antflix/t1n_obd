// Start-up check scenarios; pure logic, no device I/O.
#include <cassert>
#include <cstdio>
#include "startup_check.h"
using namespace startup;

static Sample at(float v, uint32_t t) { return {v, t, true}; }
// A warm idle as recorded on the van: 680 rpm, rail on target, MAP at baro.
static Inputs idle(uint32_t t) {
  Inputs in{};
  in.rpm = at(681, t); in.idleTarget = at(680, t); in.speed = at(0, t); in.pedal = at(0, t);
  in.rail = at(305, t); in.railTarget = at(300, t); in.boost = at(960, t); in.atmos = at(947, t);
  in.maf = at(48, t); in.mafTarget = at(43, t); in.lowFuel = at(3.45f, t); in.lowFuelMin = at(2.2f, t);
  in.battery = at(14.1f, t); in.tcmBattery = at(14.1f, t); in.supply1 = at(5.0f, t); in.supply2 = at(5.01f, t);
  in.limp = at(0, t); in.scanned = true;
  return in;
}

int main() {
  {  // Healthy: fast readings first, the slow group later, then a pass.
    Checker c; c.begin(1000);
    Inputs early = idle(6000);
    early.battery.valid = early.tcmBattery.valid = early.supply1.valid = early.supply2.valid = early.lowFuel.valid = early.atmos.valid = false;
    c.tick(early, 6100);
    assert(c.item[Idle].state == State::Pass && c.item[Rail].state == State::Pass && c.item[Faults].state == State::Pass);
    assert(c.item[Air].state == State::Waiting);  // the EGR loop settles first
    assert(c.item[Charging].state == State::Waiting && !c.finished() && c.overall() == State::Waiting);
    c.tick(idle(22000), 22100);
    assert(c.finished() && c.overall() == State::Pass && c.count(State::Pass) == Count);
    assert(c.item[Rail].value == 305 && c.item[Rail].reference == 300);
    c.tick(idle(23000), 23100);  // a finished check keeps its result
    assert(c.finishedAt == 22100);
  }
  {  // Readings from before the start (the start flare) do not count.
    Checker c; c.begin(1000);
    c.tick(idle(2000), 2100);
    assert(c.item[Idle].state == State::Waiting && c.item[Faults].state == State::Pass);
  }
  {  // Rail pressure 30 % short at idle fails; the rest still settle.
    Checker c; c.begin(0);
    Inputs in = idle(20000); in.rail = at(210, 20000);
    c.tick(in, 20100);
    assert(c.item[Rail].state == State::Fail && c.overall() == State::Fail && c.finished());
  }
  {  // Weak charging and supply pressure close to the ECU minimum: warnings.
    Checker c; c.begin(0);
    Inputs in = idle(20000); in.battery = at(13.0f, 20000); in.lowFuel = at(2.4f, 20000);
    c.tick(in, 20100);
    assert(c.item[Charging].state == State::Warn && c.item[Charging].note == LowSide);
    assert(c.item[FuelSupply].state == State::Warn && c.overall() == State::Warn);
  }
  {  // MAP far from barometric pressure at idle: sensor fault.
    Checker c; c.begin(0);
    Inputs in = idle(20000); in.boost = at(1200, 20000);
    c.tick(in, 20100);
    assert(c.item[BoostSensor].state == State::Fail);
  }
  {  // Driving off at once: the idle checks are skipped, not failed.
    Checker c; c.begin(0);
    Inputs in = idle(20000); in.speed = at(30, 20000); in.rpm = at(1600, 20000);
    c.tick(in, 20100);
    assert(c.item[Idle].state == State::Skipped && c.item[Idle].note == Moved && c.item[Rail].state == State::Skipped);
    assert(c.item[Charging].state == State::Pass && c.overall() == State::Pass && c.finished());
  }
  {  // The transmission never answered: skipped after the timeout.
    Checker c; c.begin(0);
    Inputs in = idle(20000); in.limp.valid = false;
    c.tick(in, 20100);
    assert(!c.finished());
    in = idle(59000); in.limp.valid = false;
    c.tick(in, TimeoutMs + 10);
    assert(c.item[Transmission].state == State::Skipped && c.item[Transmission].note == NoReading && c.finished());
  }
  {  // Limp mode fails; a new unread code fails; a known active code only warns.
    Checker c; c.begin(0);
    Inputs in = idle(20000); in.limp = at(1, 20000); in.unread = 1;
    c.tick(in, 20100);
    assert(c.item[Transmission].state == State::Fail && c.item[Faults].state == State::Fail && c.item[Faults].note == Unread);
    Checker k; k.begin(0);
    in = idle(20000); in.engineActive = 1;
    k.tick(in, 20100);
    assert(k.item[Faults].state == State::Warn && k.item[Faults].note == ActiveCodes);
    Checker s; s.begin(0);
    in = idle(20000); in.engineStored = 2;
    s.tick(in, 20100);
    assert(s.item[Faults].state == State::Pass && s.item[Faults].note == StoredCodes && s.item[Faults].value == 2);
  }
  {  // Each start begins afresh.
    Checker c; c.begin(0); c.tick(idle(20000), 20100);
    const uint32_t g = c.generation;
    c.begin(30000);
    assert(c.generation == g + 1 && !c.finished() && c.item[Idle].state == State::Waiting);
  }
  std::puts("Start-up check: progressive results, settle and timeout, skipped vs failed, new vs known codes PASS");
  return 0;
}
