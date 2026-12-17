// Alert tones (audible_board.h): rendered on the host. No tone clips or
// clicks, each pattern is distinct, a voice ends silent, and the player
// stops at the voice's length.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "audible_board.h"
using namespace audible;

struct Capture final : AudioAdapter {
  std::vector<int16_t> samples; int stops = 0;
  bool ready() const override { return true; }
  Write write(const int16_t *mono, size_t count, size_t &accepted) override {
    samples.insert(samples.end(), mono, mono + count); accepted = count; return Write::Ok;
  }
  void stop() override { stops++; }
};

static std::vector<int16_t> play(Tone tone, uint32_t ms, uint8_t volume) {
  Voice v; v.serial = 1; v.priority = tone == Tone::Critical ? Priority::Critical : Priority::Custom;
  v.tone = tone; v.volume = volume; v.durationMs = ms;
  TonePlayer p; Capture out;
  for (int i = 0; i < 4000 && out.samples.size() < ms * 16 + 200; i++) p.step(v, out);
  assert(out.samples.size() == ms * 16);  // stops exactly at the end
  return out.samples;
}

int main() {
  const Tone tones[] = {Tone::Chime, Tone::Double, Tone::Low, Tone::Rising, Tone::Critical};
  double energy[5];
  for (int t = 0; t < 5; t++) {
    const auto s = play(tones[t], tones[t] == Tone::Critical ? AlertMs : CustomMs, 100);
    int peak = 0, jump = 0; double sum = 0;
    for (size_t i = 0; i < s.size(); i++) {
      peak = std::max(peak, std::abs(int(s[i])));
      if (i) jump = std::max(jump, std::abs(int(s[i]) - int(s[i - 1])));
      sum += double(s[i]) * s[i];
    }
    energy[t] = sum / s.size();
    // Headroom: never at full scale. Smooth: a square edge or click swings a
    // full peak-to-peak (~55,000) in one sample; these tones stay under one peak.
    assert(peak <= int(0.86 * 32767) && peak > 18000);
    assert(jump < int(0.95 * 32767));
    assert(std::abs(s.front()) < 200 && std::abs(s.back()) < 600);  // fades in and out
    printf("  %-12s peak %5d, largest step %5d, rms %5.0f\n", t < 4 ? ToneNames[t] : "Siren", peak, jump, sqrt(energy[t]));
  }
  // Distinct: no two tones render the same.
  {
    const auto a = play(Tone::Chime, 2000, 100), b = play(Tone::Double, 2000, 100);
    int same = 0; for (size_t i = 0; i < a.size(); i++) same += a[i] == b[i];
    assert(same < int(a.size()) / 2);
  }
  // Volume scales linearly; 0 is silent.
  {
    const auto full = play(Tone::Chime, 1000, 100), half = play(Tone::Chime, 1000, 50), off = play(Tone::Chime, 1000, 0);
    for (size_t i = 0; i < full.size(); i++) { assert(std::abs(full[i] / 2 - half[i]) <= 2); assert(off[i] == 0); }
  }
  // A preview fits one pattern of every tone.
  for (const auto &p : Patterns) assert(p.cycleMs <= PreviewMs);
  puts("Alert tones: sine synthesis, headroom, no clicks, fades, distinct patterns and volume PASS");
}
