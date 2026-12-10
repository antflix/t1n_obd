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
// Repeating four-slot pattern: actual, target, actual, normal rotation. With
// eight groups the rest still refresh about every 32 slots (~14 s at the default
// 300 ms spacing), inside the 24 s freshness window. 0 = use normal rotation.
inline uint8_t liveFocusPick(const LiveFocus &f,uint32_t now,uint32_t slot) {
  if(!f.actual||int32_t(f.until-now)<=0)return 0;
  switch(slot%4){case 0:case 2:return f.actual;case 1:return f.target?f.target:f.actual;default:return 0;}
}
