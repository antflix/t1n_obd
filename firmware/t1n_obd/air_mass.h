#pragma once
// Air mass in one unit. The ECU reports measured air mass in g/s (group 0x10)
// and kg/h (group 0x12), and its air-mass target per cylinder intake stroke
// (group 0x30). Each of the five cylinders draws once every two revolutions.
// Checked against recorded drives: the converted target tracks the measured
// air mass from idle to 2,000 rpm.
namespace air_mass {
constexpr double Cylinders = 5;
inline double fromGramsPerSecond(double gs) { return gs * 3.6; }
inline double targetKgPerHour(double mgPerStroke, double rpm) {
  return mgPerStroke * rpm * (Cylinders / 2.0) * 60.0 / 1e6;
}
}  // namespace air_mass
