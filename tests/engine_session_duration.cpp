#include <assert.h>
#include <stdio.h>
#include "engine_session.h"

int main(){
  constexpr uint32_t opened=10000u;
  constexpr uint32_t lastReply=opened+125900u;
  constexpr uint32_t finalized=lastReply+ENGINE_SESSION_CONTINUE_MS+1200u;
  assert(engineSessionContinues(lastReply+ENGINE_SESSION_CONTINUE_MS-1u,lastReply,true));
  assert(!engineSessionContinues(finalized,lastReply,true));
  assert(engineRecordedDurationSeconds(opened,lastReply,finalized)==125u);
  // End at the last reply after a brief mid-session pause, not at the pause.
  assert(engineRecordedDurationSeconds(opened,lastReply,lastReply+45000u)==125u);
  // On a delayed card mount, the only reply might predate file creation.
  assert(engineRecordedDurationSeconds(opened,opened-500u,finalized)==0u);
  assert(engineRecordedDurationSeconds(opened,opened,finalized)==0u);
  constexpr uint32_t nearWrap=UINT32_MAX-2047u;
  assert(engineRecordedDurationSeconds(nearWrap,nearWrap+3500u,nearWrap+3500u+600000u)==3u);
  puts("Drive summary duration: finalization wait, short pause, delayed file creation and rollover PASS");
}
