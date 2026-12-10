#pragma once
#include <stdint.h>
// The touchscreen session (charts, peaks, last readings, session CSV) follows
// the engine. Scheduled transmission and climate visits, other modules and
// short link losses continue it. Only an engine connection after 10 minutes
// without any engine reply (normally parked with the key off) starts a new one.
static constexpr uint32_t ENGINE_SESSION_CONTINUE_MS=600000UL;
inline bool engineSessionContinues(uint32_t now,uint32_t lastContact,bool contacted) {
  return contacted&&uint32_t(now-lastContact)<ENGINE_SESSION_CONTINUE_MS;
}

// Why engine data paused, counted since boot for /api/status.
struct EngineLinkStats {
  uint32_t requests=0,failures=0,sessionLosses=0,visits=0;
  uint32_t lastFailureMs=0,lastLossMs=0;
  char lastFailure[80]="";
};
