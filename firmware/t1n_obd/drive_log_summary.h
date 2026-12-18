#pragma once
// Rebuilding the index row of a drive whose file was never closed (a restart,
// a firmware install, the card dropping out). The file's header carries the
// start time and its "trip" rows, written every 10 s, carry the running
// distance, fuel and top speed. Pure functions, tested offline.
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace drive_log {

// Days since 1970-01-01 for a Gregorian date.
inline int64_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = unsigned(y - era * 400);
  const unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + int64_t(doe) - 719468;
}

// "# Started 2026-12-18 14:03:22 UTC, ..." -> epoch seconds; 0 when the
// clock was not set or the header is missing.
inline uint32_t startedEpoch(const char *head) {
  const char *p = head ? strstr(head, "# Started ") : nullptr;
  if (!p) return 0;
  int y, mo, d, h, mi, s;
  if (sscanf(p + 10, "%d-%d-%d %d:%d:%d UTC", &y, &mo, &d, &h, &mi, &s) != 6) return 0;
  if (y < 2020 || y > 2105 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 60) return 0;
  return uint32_t(daysFromCivil(y, unsigned(mo), unsigned(d)) * 86400 + h * 3600 + mi * 60 + s);
}

// What an unclosed drive file still says: the time of its last complete row
// and its latest trip totals. NAN when not found.
struct Summary {
  double lastElapsed = NAN, miles = NAN, gallons = NAN, maxMph = NAN;
};

// tail: the end of the file. Unless it is the whole file, it may start in the
// middle of a line, which is skipped. A last line without its newline (a cut
// write) is ignored.
inline void summarizeTail(const char *tail, size_t n, bool whole, Summary &out) {
  size_t i = 0;
  if (!whole) {
    while (i < n && tail[i] != '\n') i++;
    i++;
  }
  while (i < n) {
    size_t e = i;
    while (e < n && tail[e] != '\n') e++;
    if (e >= n) break;
    const size_t len = e - i;
    char line[192];
    if (len > 0 && len < sizeof(line) && tail[i] != '#') {
      memcpy(line, tail + i, len);
      line[len] = 0;
      if (len && line[len - 1] == '\r') line[len - 1] = 0;
      char *f[5];
      int k = 0;
      f[k++] = line;
      for (char *c = line; *c && k < 5; c++)
        if (*c == ',') { *c = 0; f[k++] = c + 1; }
      char *end;
      const double elapsed = strtod(f[0], &end);
      if (k >= 4 && end != f[0] && *end == 0 && isfinite(elapsed)) {
        out.lastElapsed = elapsed;
        if (!strcmp(f[1], "trip")) {
          const double v = strtod(f[3], &end);
          if (end != f[3] && isfinite(v)) {
            if (!strcmp(f[2], "miles")) out.miles = v;
            else if (!strcmp(f[2], "gallons")) out.gallons = v;
            else if (!strcmp(f[2], "max_mph")) out.maxMph = v;
          }
        }
      }
    }
    i = e + 1;
  }
}

// index.csv row for a recovered drive. Rows and events are not known.
inline int indexRow(char *out, size_t n, const char *name, uint32_t epoch, const Summary &s, double fuelCal, uint32_t bytes) {
  const double miles = isfinite(s.miles) ? s.miles : 0, gal = isfinite(s.gallons) ? s.gallons : 0;
  const double cal = fuelCal > 0 ? fuelCal : 1;
  char mpg[16] = "", top[16] = "";
  if (gal > 0.01 && miles > 0) snprintf(mpg, sizeof(mpg), "%.1f", miles / gal);
  if (isfinite(s.maxMph)) snprintf(top, sizeof(top), "%.0f", s.maxMph);
  const unsigned long duration = isfinite(s.lastElapsed) && s.lastElapsed > 0 ? (unsigned long)(s.lastElapsed + 0.5) : 0;
  return snprintf(out, n, "%s,%lu,%lu,%.2f,%.3f,%.3f,%s,%s,,,%lu\n", name, (unsigned long)epoch, duration, miles, gal / cal, gal, mpg, top,
                  (unsigned long)bytes);
}

}  // namespace drive_log
