#pragma once
// Bluetooth valve-cap tire sensors (Hyphoon M11-4 and same-format sensors).
// Each sensor broadcasts its readings; no pairing. Format: docs/ble_tpms.md.
// Pure functions only, so tests/tpms.cpp can check them on the host.
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

namespace tpms {

constexpr uint8_t CompanyLo = 0xAC, CompanyHi = 0x00;
constexpr float PsiPerCount = 0.4563f;
constexpr int TempOffsetC = 154;
constexpr float AtmPsi = 14.7f, RefTempC = 20.0f;

enum Wheel : uint8_t { FL, FR, RL, RR, Wheels };
inline const char *wheelId(uint8_t w) { static const char *const n[Wheels] = {"FL", "FR", "RL", "RR"}; return w < Wheels ? n[w] : ""; }
inline const char *wheelName(uint8_t w) { static const char *const n[Wheels] = {"Front left", "Front right", "Rear left", "Rear right"}; return w < Wheels ? n[w] : ""; }

struct Reading {
  uint8_t addr[6];  // most significant byte first, as the app shows it
  bool pressure;    // false: the sensor reads 0 psi (off the valve or flat)
  float psi, tempC, volts;
  uint8_t status, event;  // status 00 steady, 01 falling, 02 rising
};

// Walk the advertisement's AD structures; the last matching block wins (some
// stacks append repeats to one payload).
inline bool parse(const uint8_t *p, size_t n, Reading &r) {
  bool found = false;
  size_t i = 0;
  while (i + 1 < n) {
    const uint8_t len = p[i];
    if (!len || i + 1 + len > n) break;
    const uint8_t type = p[i + 1];
    const uint8_t *d = p + i + 2;
    const size_t dn = len - 1;
    if (type == 0xFF && dn == 17 && d[0] == CompanyLo && d[1] == CompanyHi) {
      const uint8_t *v = d + 2;
      Reading x{};
      for (int k = 0; k < 6; k++) x.addr[k] = v[14 - k];
      x.status = v[3];
      x.pressure = v[1] != 0;
      x.psi = v[1] * PsiPerCount;
      x.tempC = float(int(v[0]) - TempOffsetC);
      x.volts = v[2] / 100.0f + 2.21f;
      x.event = v[7];
      r = x;
      found = true;
    }
    i += 1 + len;
  }
  return found;
}

// Pressure corrected to 20 C, as the sensor maker's app shows it.
inline float adjusted(float psi, float tempC) {
  if (!isfinite(psi) || !isfinite(tempC)) return NAN;
  if (psi <= 0) return 0;
  return (psi + AtmPsi) * (273.15f + RefTempC) / (273.15f + tempC) - AtmPsi;
}

// "AA:75:00", "aa7500", "AA-75-00-02-FF-B2" -> bytes. Returns the byte count
// (1 to 6), or 0 when the text is not a whole number of hex bytes.
inline uint8_t parseId(const char *text, uint8_t out[6]) {
  uint8_t count = 0;
  int nibble = -1;
  for (const char *c = text; c && *c; c++) {
    if (*c == ':' || *c == '-' || *c == ' ') { if (nibble >= 0) return 0; continue; }
    if (!isxdigit((unsigned char)*c)) return 0;
    const int v = isdigit((unsigned char)*c) ? *c - '0' : (tolower((unsigned char)*c) - 'a' + 10);
    if (nibble < 0) nibble = v;
    else { if (count >= 6) return 0; out[count++] = uint8_t(nibble << 4 | v); nibble = -1; }
  }
  return nibble >= 0 ? 0 : count;
}
inline bool matches(const uint8_t *id, uint8_t idLen, const uint8_t addr[6]) {
  return idLen && idLen <= 6 && !memcmp(id, addr, idLen);
}
inline void formatId(const uint8_t *b, uint8_t n, char *out, size_t size) {
  size_t o = 0;
  if (size) out[0] = 0;
  for (uint8_t i = 0; i < n && o + 3 < size; i++) o += snprintf(out + o, size - o, i ? ":%02X" : "%02X", b[i]);
}

// Pressure trend from the status byte, meaningful while the packet is recent.
enum Trend : uint8_t { Steady, Falling, Rising };
inline Trend trendOf(uint8_t status) { return status == 1 ? Falling : status == 2 ? Rising : Steady; }
inline const char *trendName(Trend t) { return t == Falling ? "falling" : t == Rising ? "rising" : "steady"; }

// Low-tire alert. Pressures are compared after the 68 F correction, so a tire
// warming up on the road does not hide a slow leak. A minimum of 0 is off.
struct AlertSettings {
  bool enabled = true, sound = true;
  float frontMin = 0, rearMin = 0;  // psi
  float diff = 6;                   // psi below the tire across the axle
};
constexpr float MaxPsi = 150, MinDiff = 2, MaxDiff = 30, ClearMarginPsi = 1;
inline bool validSettings(const AlertSettings &a) {
  return isfinite(a.frontMin) && isfinite(a.rearMin) && isfinite(a.diff) && a.frontMin >= 0 && a.frontMin <= MaxPsi &&
         a.rearMin >= 0 && a.rearMin <= MaxPsi && a.diff >= MinDiff && a.diff <= MaxDiff;
}
inline float minimumFor(const AlertSettings &a, uint8_t w) { return w < 2 ? a.frontMin : a.rearMin; }

// A tire is compared with the one across its axle (same load, same target) and
// with its axle's minimum. Watch at half the difference, Low at the difference,
// below the minimum, or reading 0 psi.
enum Level : uint8_t { Unknown, Ok, Watch, Low };
inline const char *levelName(Level l) { return l == Ok ? "ok" : l == Watch ? "watch" : l == Low ? "low" : "unknown"; }
// adjusted[w] NAN when unknown or stale; flat[w] when the sensor reads 0 psi.
// wasLow[w] keeps a low tire low until it is ClearMarginPsi past the limits.
inline void levels(const float adj[Wheels], const bool flat[Wheels], const AlertSettings &a, const bool wasLow[Wheels], Level out[Wheels]) {
  for (uint8_t w = 0; w < Wheels; w++) {
    if (flat[w]) { out[w] = Low; continue; }
    if (!isfinite(adj[w])) { out[w] = Unknown; continue; }
    const float margin = wasLow && wasLow[w] ? ClearMarginPsi : 0;
    const float min = minimumFor(a, w);
    const uint8_t o = w ^ 1;
    const float below = !flat[o] && isfinite(adj[o]) ? adj[o] - adj[w] : NAN;
    if ((min > 0 && adj[w] < min + margin) || (isfinite(below) && below > a.diff - margin - 0.05f)) out[w] = Low;
    else out[w] = isfinite(below) && below > a.diff / 2 - 0.05f ? Watch : Ok;
  }
}
// One line naming why a tire is low, e.g. "Front right 36.4 psi, 7.3 below front left".
inline void lowReason(uint8_t w, const float adj[Wheels], const bool flat[Wheels], const AlertSettings &a, char *out, size_t n) {
  if (flat[w]) { snprintf(out, n, "%s tire reads 0 psi", wheelName(w)); return; }
  const uint8_t o = w ^ 1;
  const float min = minimumFor(a, w);
  if (!flat[o] && isfinite(adj[o]) && adj[o] - adj[w] > a.diff - ClearMarginPsi - 0.05f) {
    char other[16]; snprintf(other, sizeof(other), "%s", wheelName(o)); other[0] = char(tolower((unsigned char)other[0]));
    snprintf(out, n, "%s tire %.1f psi, %.1f below %s", wheelName(w), adj[w], adj[o] - adj[w], other);
  } else if (min > 0) snprintf(out, n, "%s tire %.1f psi, under the %.0f psi minimum", wheelName(w), adj[w], min);
  else snprintf(out, n, "%s tire %.1f psi", wheelName(w), adj[w]);
}

}  // namespace tpms
