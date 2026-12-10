#pragma once
// Chart focus: while a trend chart is on the touchscreen, the engine poller
// reads the live groups behind it more often. The display task writes the
// request and keeps renewing it; the loop reads it. A request expires on its
// own, so a closed chart (or a stalled display task) cannot pin the poller.
#include <stdint.h>
struct LiveFocus { uint8_t actual,target; uint32_t until; };
static portMUX_TYPE liveFocusMux=portMUX_INITIALIZER_UNLOCKED;
static LiveFocus liveFocusShared{};
static void liveFocusRequest(uint8_t actual,uint8_t target,uint32_t until) {
  portENTER_CRITICAL(&liveFocusMux); liveFocusShared={actual,target,until}; portEXIT_CRITICAL(&liveFocusMux);
}
static LiveFocus liveFocusRead() {
  LiveFocus f; portENTER_CRITICAL(&liveFocusMux); f=liveFocusShared; portEXIT_CRITICAL(&liveFocusMux); return f;
}
// One normal slot per cycle. Budget a full normal rotation within 20 seconds
// using configured spacing plus the live-request response timeout. When the
// normal rotation alone is slow, do not give any slots to chart focus.
inline uint32_t liveFocusCycle(uint32_t gapMs,uint32_t groupCount) {
  const uint32_t budget=groupCount?20000u/groupCount:0;
  if(budget<=500u || gapMs>=budget-500u)return 1;
  const uint32_t slots=budget/(gapMs+500u);
  return slots>4u?4u:slots;
}
inline uint8_t liveFocusPick(const LiveFocus &f,uint32_t now,uint32_t slot,uint32_t cycle=4) {
  if(!f.actual||int32_t(f.until-now)<=0||cycle<2)return 0;
  const uint32_t phase=slot%cycle;
  if(phase==cycle-1)return 0;
  // A two-slot cycle alternates the focus actual and target across cycles.
  return (cycle==2 ? (slot/2)%2 : phase==1) && f.target ? f.target : f.actual;
}
