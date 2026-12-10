#include "../firmware/t1n_obd/fuel_economy.h"
#include <cassert>
#include <limits>

using namespace fuel_economy;
static void near(double a, double b) { assert(std::abs(a-b) < 1e-8); }

int main() {
  Trip t;
  double mpg = -1;
  assert(!t.averageMpg(mpg) && mpg == -1);
  t.add({1000, 100, 2000, 30}, 3000);
  auto instant = t.instant(1000, 2200);
  assert(instant.state == InstantState::Estimated);
  near(instant.litersPerHour, 9);
  near(instant.mpg, 26.134953704179235);
  assert(t.instant(3201, 2200).state == InstantState::Missing);
  t.add({1000, 50, 2000, 5}, 3000); // duplicate clock tick cannot mutate totals
  assert(!t.coveredMs());
  t.add({3000, 100, 2000, 30}, 3000);
  assert(t.coveredMs() == 2000 && t.averageMpg(mpg));
  near(mpg, instant.mpg);
  near(t.km(), 100.0/1800);
  near(t.liters(), .005);
  t.add({5000, 50, 1000, 20}, 3000); // ratio of sums, not average of displayed MPGs
  assert(t.averageMpg(mpg));
  near(t.km(), 350.0/3600);
  near(t.liters(), 30.0/3600);
  near(mpg, (350.0/30.0)*litersPerUsGallon/kmPerMile);
  t.add({7000, 0, 800, 10}, 3000);
  assert(t.instant(7000, 2200).state == InstantState::Estimated);
  near(t.instant(7000, 2200).mpg, 0);
  t.add({9000, 80, 1600, 0}, 3000);
  assert(t.instant(9000, 2200).state == InstantState::NoFuel);
  t.add({11000, 20, 0, 0}, 3000);
  assert(t.instant(11000, 2200).state == InstantState::EngineOff);
  auto covered = t.coveredMs();
  t.add({12000, 80, 0, 20}, 3000); // contradictory sample must break integration
  assert(t.instant(12000, 2200).state == InstantState::Missing);
  t.add({13000, 80, 1600, 20}, 3000);
  assert(t.interrupted() && t.coveredMs() == covered);
  t.add({20000, 80, 1600, 20}, 3000); // lost samples do not fill the gap
  assert(t.coveredMs() == covered);
  t.gap();
  t.add({21000, 80, 1600, 20}, 3000); // explicit session loss, even before age limit
  assert(t.coveredMs() == covered);
  t.add({22000, std::numeric_limits<double>::quiet_NaN(), 1600, 20}, 3000);
  assert(t.instant(22000, 2200).state == InstantState::Missing);
  t.reset();
  assert(!t.interrupted() && !t.coveredMs() && !t.averageMpg(mpg));
  t.add({0xfffffc18U, 100, 2000, 30}, 3000);
  t.add({1000, 100, 2000, 30}, 3000);
  assert(t.coveredMs() == 2000);
  t.add({900, 100, 2000, 30}, 3000); // out-of-order is not a wrap
  assert(t.instant(1000, 2200).state == InstantState::Missing);
  t.add({2000, 100, 2000, 30}, 3000);
  assert(t.coveredMs() == 2000);
  assert(t.coveredMs() == 2000 && t.interrupted());

  // Pre-computed flow from one ECU reply behaves like the equivalent sample.
  Trip f;
  f.addFlow(Flow{1000, 100, 9, true}, 3000);
  near(f.instant(1000, 2200).mpg, 26.134953704179235);
  f.addFlow(Flow{3000, 100, 9, true}, 3000);
  assert(f.averageMpg(mpg));
  near(mpg, 26.134953704179235);
  f.addFlow(Flow{4000, 0, 0, false}, 3000);
  assert(f.instant(4000, 2200).state == InstantState::EngineOff);
  f.addFlow(Flow{5000, 0, 1, false}, 3000);  // fuel without a running engine is contradictory
  assert(f.instant(5000, 2200).state == InstantState::Missing);
}
