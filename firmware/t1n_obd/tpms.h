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

// A tire is compared with the one across its axle (same load, same target).
enum Level : uint8_t { Unknown, Ok, Watch, Low };
constexpr float WatchPsi = 3.0f, LowPsi = 6.0f;
inline const char *levelName(Level l) { return l == Ok ? "ok" : l == Watch ? "watch" : l == Low ? "low" : "unknown"; }
// adjusted[w] NAN when unknown; flat[w] when the sensor reads no pressure.
inline void levels(const float adj[Wheels], const bool flat[Wheels], Level out[Wheels]) {
  for (uint8_t w = 0; w < Wheels; w++) {
    if (flat[w]) { out[w] = Low; continue; }
    if (!isfinite(adj[w])) { out[w] = Unknown; continue; }
    const uint8_t o = w ^ 1;
    if (flat[o] || !isfinite(adj[o])) { out[w] = Ok; continue; }
    const float below = adj[o] - adj[w];
    out[w] = below >= LowPsi ? Low : below >= WatchPsi ? Watch : Ok;
  }
}

}  // namespace tpms
