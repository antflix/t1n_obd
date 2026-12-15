#pragma once
#include <math.h>
#include <stdint.h>
// Wheel-speed balance: is one wheel turning at a different speed from the
// others? A wheel is singled out only when it differs from BOTH the wheel
// across its axle and the wheel on its own side, in the same direction:
//   turning      both wheels on the outside run faster: the side partner agrees
//   drive slip   both rear wheels run faster: the axle partner agrees
//   bad sensor,  that wheel alone differs from both partners
//   wrong tyre
// Shared by the touchscreen, /api/wheels and (as a copy) the web app; the
// vectors in tests/wheel_balance.json keep the copies identical.
namespace wheels {
enum Level : uint8_t { Unknown = 0, Ok = 1, Watch = 2, Off = 3 };
enum Wheel : uint8_t { FL = 0, FR = 1, RL = 2, RR = 3 };
constexpr float WatchShare = 0.02f;  // 2 %: a worn-versus-new tyre is about 1 %
constexpr float OffShare = 0.05f;    // 5 %: a wrong tyre size or failing sensor
constexpr float DeadShare = 0.5f;    // reads under half the others: no signal
constexpr float TurnShare = 0.015f;  // both axles faster on one side by 1.5 %

struct Input { float speed[4]; bool valid[4]; };
struct Result {
  Level level[4];
  float share[4];  // signed difference from the other wheels, 0.03 = 3 % faster
  float mean;      // average of the four, input units
  bool moving, turning, dead[4];
  Level overall;
  int8_t worst;    // wheel with the largest difference, or -1
};

inline uint8_t axlePartner(uint8_t w) { return w ^ 1; }
inline uint8_t sidePartner(uint8_t w) { return w ^ 2; }
inline Level levelOf(float share) {
  const float a = fabsf(share);
  return a >= OffShare ? Off : a >= WatchShare ? Watch : Ok;
}

// minMoving: the slowest average (input units) worth judging; below it the
// wheels' small counts make the percentages meaningless.
inline Result evaluate(const Input &in, float minMoving) {
  Result r{};
  r.worst = -1;
  r.overall = Unknown;
  for (uint8_t w = 0; w < 4; w++) {
    if (!in.valid[w] || !isfinite(in.speed[w]) || in.speed[w] < 0) return r;
  }
  r.mean = (in.speed[0] + in.speed[1] + in.speed[2] + in.speed[3]) / 4;
  r.moving = r.mean >= minMoving;
  if (!r.moving) return r;
  const float *s = in.speed, m = r.mean;
  const float frontLR = (s[FL] - s[FR]) / m, rearLR = (s[RL] - s[RR]) / m;
  r.turning = frontLR * rearLR > 0 && fabsf(frontLR) >= TurnShare && fabsf(rearLR) >= TurnShare;
  float largest = 0;
  r.overall = Ok;
  for (uint8_t w = 0; w < 4; w++) {
    float others = 0;
    for (uint8_t o = 0; o < 4; o++) if (o != w) others += s[o];
    others /= 3;
    r.dead[w] = s[w] < DeadShare * others;
    const float axle = (s[w] - s[axlePartner(w)]) / m, side = (s[w] - s[sidePartner(w)]) / m;
    float share = 0;
    if (r.dead[w]) share = (s[w] - others) / others;
    else if (axle * side > 0) share = (axle > 0 ? 1.0f : -1.0f) * fminf(fabsf(axle), fabsf(side));
    r.share[w] = share;
    r.level[w] = r.dead[w] ? Off : levelOf(share);
    if (r.level[w] > r.overall) r.overall = r.level[w];
    if (fabsf(share) > largest) { largest = fabsf(share); r.worst = int8_t(w); }
  }
  if (r.overall == Ok) r.worst = -1;
  return r;
}

// Average difference per wheel over the drive, from moving samples only. A
// consistent offset (a tyre) shows here even when no single sample stands out.
struct Session {
  float sum[4] = {0, 0, 0, 0};
  uint32_t samples = 0;
  void reset() { *this = Session(); }
  void add(const Result &r) {
    if (!r.moving) return;
    for (uint8_t w = 0; w < 4; w++) sum[w] += r.dead[w] ? 0 : r.share[w];
    samples++;
  }
  static constexpr uint32_t MinSamples = 20;
  bool ready() const { return samples >= MinSamples; }
  float average(uint8_t w) const { return samples ? sum[w] / samples : 0; }
};
}  // namespace wheels
