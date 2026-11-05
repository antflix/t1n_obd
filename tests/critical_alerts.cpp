#include "critical_alerts.h"
#include <cassert>
#include <cstdio>
int main(){
 const CriticalRule coolant={"coolant","Coolant","C","Stop",-INFINITY,115,3,2000};
 CriticalState s;
 s.observe(coolant,120,1,false,1);assert(!s.active);
 s.observe(coolant,120,1,true,30000);assert(!s.active); // Old SD-style samples cannot alarm.
 s.observe(coolant,120,30001,true,30001);assert(!s.active);
 s.observe(coolant,120,30001,true,32001);assert(s.active&&s.generation==1&&!s.acknowledged);
 assert(!s.acknowledge(2));assert(s.acknowledge(1));assert(s.active&&s.acknowledged);
 s.observe(coolant,120,30001,true,60000);assert(s.active&&!s.fresh); // Lost ECU is not recovery.
 s.observe(coolant,114,60001,true,60001);assert(s.active); // Hysteresis.
 s.observe(coolant,112,60002,true,60002);assert(!s.active);
 s.observe(coolant,120,60003,true,60003);s.observe(coolant,120,60003,true,62003);
 assert(s.active&&s.generation==2&&!s.acknowledged); // A new episode re-arms.
 const CriticalRule volts={"battery","Charging","V","Check",12.5,15.2,.3,5000};
 CriticalState v;v.observe(volts,12,100,true,100);v.observe(volts,14,200,true,200);assert(!v.active&&!v.pending);
 v.observe(volts,12,300,false,300);assert(!v.pending); // Engine-off context.
 v.observe(volts,12,400,true,400);v.observe(volts,12,400,true,5400);assert(v.active);
 v.observe(volts,12.6,5401,true,5401);assert(v.active);v.observe(volts,13.8,5402,true,5402);assert(!v.active);
 v.observe(volts,NAN,5500,true,5500);assert(!v.fresh);
 CriticalState wrap;wrap.observe(coolant,120,UINT32_MAX-999,true,UINT32_MAX-999);
 wrap.observe(coolant,120,UINT32_MAX-999,true,1000);assert(wrap.active);
 static_assert(sizeof(CriticalState)*3<=192,"Bounded critical alarm RAM");
 puts("Critical alarms: freshness, debounce, hysteresis, acknowledgment, recovery, context, wrap PASS");
}
