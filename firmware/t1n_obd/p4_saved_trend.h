#pragma once
#include <stdint.h>
#include "history_record.h"

// Presentation only. Feed records from the shared history query; this class
// does not open SD, poll the ECU, or own a second history buffer.
namespace p4_saved_trend {
struct Plot {
  uint32_t start, end;
  float low, high;
  uint16_t width, height;
};
struct Mark {
  uint16_t x, top, middle, bottom;
};
inline bool project(const Plot &plot, const HistoryRecord &r, Mark &out) {
  if (plot.start >= plot.end || plot.width < 2 || plot.height < 2 ||
      !isfinite(plot.low) || !isfinite(plot.high) || plot.low >= plot.high ||
      r.epoch < plot.start || r.epoch > plot.end ||
      !isfinite(r.minimum) || !isfinite(r.average) || !isfinite(r.maximum) ||
      r.minimum > r.average || r.average > r.maximum) return false;
  const auto y = [&](float value) {
    double ratio = ((double)plot.high - value) / ((double)plot.high - plot.low);
    return (uint16_t)(ratio <= 0 ? 0 : ratio >= 1 ? plot.height-1 :
                      ratio * (plot.height-1) + 0.5);
  };
  const uint64_t span = plot.end - plot.start;
  const uint64_t elapsed = r.epoch - plot.start;
  out = {(uint16_t)((elapsed * (plot.width-1) + span/2) / span),
         y(r.maximum), y(r.average), y(r.minimum)};
  return true;
}
}  // namespace p4_saved_trend
