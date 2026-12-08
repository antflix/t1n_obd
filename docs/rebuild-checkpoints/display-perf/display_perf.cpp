#include "p4_display_perf.h"
#include <cassert>
#include <cstdio>
int main(){
 P4DisplayPerf p;
 p.flushBegin(UINT32_MAX-20);assert(p.flushActive);
 p.flushEnd(40,10,30,8192,true);assert(!p.flushActive);
 p.flushBegin(19);assert(p.flush.lastGapUs==40);
 p.flushEnd(10,10,0,200,false);
 assert(p.flush.count==2&&p.flush.totalUs==50&&p.flush.maxUs==40&&p.flush.lastUs==10);
 assert(p.pixels==8192&&p.attemptedPixels==8392&&p.flushErrors==1&&p.maxFlushPixels==8192);
 P4DisplayPerf::begin(p.input,1000,8000);P4DisplayPerf::end(p.input,120);
 P4DisplayPerf::begin(p.input,33000,8000);P4DisplayPerf::end(p.input,100);
 assert(p.input.late==1&&p.input.skippedSlots==3&&p.input.maxGapUs==32000);
 p.refreshed(1000,500);p.refreshed(6000000,200);
 assert(p.refresh.count==2&&p.refresh.late==0&&p.refresh.skippedSlots==0&&p.maxRefreshPixels==500);
 p.handled(20000,17000,16000);p.handled(20,21,16000);
 assert(p.handlerOtherUs==3000&&p.handlerOverBudget==1);
 p.flushErrors=UINT32_MAX;p.flush.totalUs=UINT64_MAX-1;p.pixels=UINT64_MAX-1;
 p.flushEnd(10,0,10,50,false);assert(p.flushErrors==UINT32_MAX&&p.flush.totalUs==UINT64_MAX);
 p.flushEnd(10,0,10,50,true);assert(p.pixels==UINT64_MAX);
 printf("Display counters: clock wrap, flush success/error ownership, cadence/late/skipped slots, idle refresh, render remainder and saturation PASS; %zu bytes fixed state\n",sizeof(p));
}
