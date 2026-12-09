#include <cassert>
#include <cstdio>
#include "egs_freeze_store.h"
using namespace egs_snapshot;
int main(){
 Store s; Snapshot o{};
 const Owner a{5,2,2}, stale{5,1,2}, b{6,1,2}, wrongModule{5,2,0};
 const uint16_t codes[]={0x2600,0x2315};
 uint8_t payload[50]={0x57,1,0x26,0};
 payload[17]=125;payload[49]=1;
 assert(!s.begin(a,false,codes,2));
 assert(!s.begin(wrongModule,true,codes,2));
 assert(!s.begin(a,true,codes,33));
 const uint16_t dup[]={0x2600,0x2600};
 assert(!s.begin(a,true,dup,2));
 assert(s.begin(a,true,codes,2));
 assert(!s.reply(stale,0x2600,payload,sizeof(payload)));
 assert(!s.reply(a,0xffff,payload,sizeof(payload)));
 assert(s.reply(a,0x2600,payload,sizeof(payload)));
 assert(!s.reply(a,0x2600,nullptr,0));
 assert(s.read(a,0x2600,o)==Lookup::Pending&&o.state!=State::Available);
 assert(s.read(wrongModule,0x2600,o)==Lookup::NotCollected);
 assert(!s.finish(stale));
 assert(s.finish(a));
 assert(s.read(a,0x2315,o)==Lookup::NotCollected);
 assert(s.read(a,0x2600,o)==Lookup::Collected&&o.state==State::Available&&o.first.batteryDecivolts==125);
 assert(!s.reply(a,0x2315,payload,sizeof(payload)));
 assert(s.begin(b,true,codes,2));
 assert(s.read(a,0x2600,o)==Lookup::NotCollected&&o.state!=State::Available);
 assert(!s.reply(a,0x2600,payload,sizeof(payload)));
 assert(s.reply(b,0x2315,payload,sizeof(payload))); // reply echoes the wrong code
 assert(s.reply(b,0x2600,nullptr,0)); // failed detail can never preserve older data
 assert(s.finish(b));
 assert(s.read(b,0x2315,o)==Lookup::Collected&&o.state==State::ReadFailed);
 assert(s.read(b,0x2600,o)==Lookup::Collected&&o.state==State::ReadFailed);
 s.reset();assert(s.read(b,0x2600,o)==Lookup::NotCollected);
 std::puts("EGS snapshot ownership: stale scans, wrong module/code, missing details and new sessions PASS");
}
