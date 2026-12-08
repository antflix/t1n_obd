#pragma once
#include <stdint.h>
#include <limits.h>

// Fixed-size, display-task-owned counters. No allocation, per-frame logging or
// ISR writes. Read/reset only on that task (or with the task halted in a debugger).
// Unsigned microsecond differences support clock wrap for intervals < 71 min.
struct P4DisplayPerf {
 struct Span {
  uint64_t totalUs=0;
  uint32_t count=0,lastUs=0,maxUs=0,lastStartUs=0,lastGapUs=0,maxGapUs=0;
  uint32_t late=0,skippedSlots=0;
  bool started=false;
 } flush,input,handler,refresh,ui;
 uint64_t pixels=0,attemptedPixels=0,windowUs=0,transferWaitUs=0,handlerOtherUs=0;
 uint32_t maxFlushPixels=0,lastRefreshPixels=0,maxRefreshPixels=0;
 uint32_t flushErrors=0,handlerOverBudget=0;
 bool flushActive=false;

 static void add(uint32_t &n,uint32_t v=1){n=v>UINT32_MAX-n?UINT32_MAX:n+v;}
 static void add(uint64_t &n,uint64_t v){n=v>UINT64_MAX-n?UINT64_MAX:n+v;}
 static void begin(Span &s,uint32_t now,uint32_t periodUs=0){
  if(s.started){
   s.lastGapUs=now-s.lastStartUs;
   if(s.lastGapUs>s.maxGapUs)s.maxGapUs=s.lastGapUs;
   // Missed scheduler slots, not lost sensor samples or measured dropped frames.
   if(periodUs&&s.lastGapUs>=2*periodUs){add(s.late);add(s.skippedSlots,s.lastGapUs/periodUs-1);}
  }
  s.started=true;s.lastStartUs=now;
 }
 static void end(Span &s,uint32_t elapsed){add(s.count);add(s.totalUs,(uint64_t)elapsed);s.lastUs=elapsed;if(elapsed>s.maxUs)s.maxUs=elapsed;}
 void flushBegin(uint32_t now){begin(flush,now);flushActive=true;}
 void flushEnd(uint32_t elapsed,uint32_t window,uint32_t wait,uint32_t area,bool ok){
  end(flush,elapsed);add(windowUs,(uint64_t)window);add(transferWaitUs,(uint64_t)wait);
  add(attemptedPixels,(uint64_t)area);
  if(ok){add(pixels,(uint64_t)area);if(area>maxFlushPixels)maxFlushPixels=area;}
  else add(flushErrors);
  flushActive=false;
 }
 void refreshed(uint32_t now,uint32_t area){
  // Inter-refresh gaps include idle time. They are cadence, never a drop count.
  begin(refresh,now);add(refresh.count);lastRefreshPixels=area;
  if(area>maxRefreshPixels)maxRefreshPixels=area;
 }
 void handled(uint32_t elapsed,uint64_t blocked,uint32_t budgetUs){
  end(handler,elapsed);if(elapsed>budgetUs)add(handlerOverBudget);
  add(handlerOtherUs,blocked<elapsed?(uint64_t)elapsed-blocked:0);
 }
};
static constexpr uint32_t P4_DISPLAY_REFRESH_MS=16,P4_DISPLAY_INPUT_MS=8,P4_DISPLAY_TASK_MS=2;
