#pragma once
// Online update status shared by the update task, the main loop, the web API
// and the touchscreen. Writers change it only inside selfUpdateEdit(); readers
// take a copy. The touchscreen never starts network work itself: it queues an
// Ask that the main loop takes.
#include <stdint.h>
#include <string.h>
#include "update_manifest.h"
namespace selfupdate {
enum class State : uint8_t { Idle, Checking, UpToDate, Available, Downloading, Restarting, Failed };
enum class Ask : uint8_t { None, Check, Install, Later };
struct View {
  uint32_t revision;
  State state;
  bool pendingVerify;            // a just-installed build that has not proven itself yet
  bool dismissed;                // "Later" for the offered version, until the next wake
  uint8_t percent;               // download progress
  char latest[48];               // offered version
  uint8_t notes;
  char note[MaxNotes][128];
  char message[128];
  char rolledBack[48];           // a build that failed to start and was undone
  uint32_t checkedMs;            // millis() when the last check finished, 0 = never
};
inline void copy(char *out,size_t cap,const char *in) { strncpy(out,in?in:"",cap-1); out[cap-1]=0; }
inline const char *stateName(State s) {
  switch(s){
    case State::Checking:return "checking"; case State::UpToDate:return "up-to-date";
    case State::Available:return "available"; case State::Downloading:return "downloading";
    case State::Restarting:return "restarting"; case State::Failed:return "failed";
    default:return "idle";
  }
}
}  // namespace selfupdate

static portMUX_TYPE selfUpdateMux=portMUX_INITIALIZER_UNLOCKED;
static selfupdate::View selfUpdateShared{};
static selfupdate::Ask selfUpdatePendingAsk=selfupdate::Ask::None;
template<typename F> static void selfUpdateEdit(F change) {
  portENTER_CRITICAL(&selfUpdateMux); change(selfUpdateShared); selfUpdateShared.revision++; portEXIT_CRITICAL(&selfUpdateMux);
}
static void selfUpdateRead(selfupdate::View &out) { portENTER_CRITICAL(&selfUpdateMux); out=selfUpdateShared; portEXIT_CRITICAL(&selfUpdateMux); }
static bool selfUpdateEnqueue(selfupdate::Ask ask) {
  bool ok; portENTER_CRITICAL(&selfUpdateMux); ok=selfUpdatePendingAsk==selfupdate::Ask::None;
  if(ok)selfUpdatePendingAsk=ask; portEXIT_CRITICAL(&selfUpdateMux); return ok;
}
static selfupdate::Ask selfUpdateTake() {
  portENTER_CRITICAL(&selfUpdateMux); const selfupdate::Ask ask=selfUpdatePendingAsk; selfUpdatePendingAsk=selfupdate::Ask::None;
  portEXIT_CRITICAL(&selfUpdateMux); return ask;
}
