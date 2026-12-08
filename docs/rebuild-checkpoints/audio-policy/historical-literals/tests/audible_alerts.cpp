#include <cassert>
#include <cstdio>
#include <limits>
#include <algorithm>
#include "audible_board.h"
using namespace audible;
static Settings on(){Settings s;s.enabled=true;return s;}
static void rules(){
 Settings s;assert(validSettings(s)&&!s.enabled&&s.volume==10&&!s.customMute);
 for(const char*t:{"", "nan", "inf", "2e3", " 12", "12 ", "12F", "1.2.3", "--1"}){double v;assert(!parseNumber(t,v));}
 double value;assert(parseNumber("-12.25",value)&&value==-12.25);
 CustomRule r;r.threshold=NAN;assert(!validRule(r));r={};r.hysteresis=0;assert(!validRule(r));r={};r.debounceMs=999;assert(!validRule(r));r={};r.threshold=999;assert(!validRule(r));
 r={};r.direction=Direction::Below;r.threshold=-40;assert(!validRule(r));
 Sample samples[(uint8_t)Sensor::Count]{};CustomStates states;
 s.rules[0].enabled=true;s.rules[0].threshold=230;s.rules[0].hysteresis=5.4;
 auto measure=[&](double c,uint32_t at,bool valid=true){samples[0]={c,at,valid};states.tick(s,samples,at);};
 measure(112,100);assert(!states.states[0].active&&states.states[0].pending);
 // Reusing a single outlier never advances custom debounce.
 states.tick(s,samples,2200);assert(!states.states[0].active);
 measure(112,2200);assert(states.states[0].active&&states.states[0].generation==1);
 assert(!states.states[0].acknowledge(2)&&states.states[0].acknowledge(1));
 measure(NAN,2300);assert(states.states[0].active&&!states.states[0].fresh);
 states.tick(s,samples,27000);assert(states.states[0].active&&!states.states[0].fresh);
 measure(108,28000);assert(states.states[0].active); // 226.4F has not recovered 5.4F
 measure(106,29000);assert(!states.states[0].active);
 measure(112,30000);measure(112,32000);assert(states.states[0].active&&states.states[0].generation==2&&!states.states[0].acknowledged);
 Settings changed=s;changed.rules[0].enabled=false;assert(!states.canApply(s,changed));changed=s;changed.volume=20;assert(states.canApply(s,changed));
 CustomStates stale;measure(110,33000);
 samples[0]={120,1,true};stale.tick(s,samples,30000);assert(!stale.states[0].active&&!stale.states[0].pending);
 samples[0]={9999,31000,true};stale.tick(s,samples,31000);assert(!stale.states[0].active);
 // Invalid data resets pending debounce; below rules share the same state engine.
 CustomStates below;s.rules[0].direction=Direction::Below;s.rules[0].threshold=180;
 samples[0]={70,100,true};below.tick(s,samples,100);assert(below.states[0].pending);
 samples[0].valid=false;below.tick(s,samples,2100);assert(!below.states[0].pending);
 samples[0]={70,2200,true};below.tick(s,samples,2200);assert(!below.states[0].active);
 samples[0]={70,4200,true};below.tick(s,samples,4200);assert(below.states[0].active);
 samples[0]={90,4300,true};below.tick(s,samples,4300);assert(!below.states[0].active);
 // Unsigned clock wrap and a duplicate sample remain bounded.
 CustomStates wrap;s.rules[0].direction=Direction::Above;s.rules[0].threshold=230;
 samples[0]={112,UINT32_MAX-1000,true};wrap.tick(s,samples,UINT32_MAX-1000);
 samples[0]={112,1100,true};wrap.tick(s,samples,1100);assert(wrap.states[0].active);
 puts("custom: units, above/below, ranges, distinct-sample debounce, hysteresis, invalid/stale, ack/rearm, clock wrap PASS");
}
static void persistence(){
 Settings s=on();s.volume=23;s.customMute=true;s.tone=Tone::Low;
 for(uint8_t i=0;i<CustomCount;i++){auto&r=s.rules[i];r.enabled=true;r.sensor=(Sensor)(i+2);const auto&info=Sensors[i+2];r.threshold=(info.min+info.max)/2;r.hysteresis=info.hysteresis;r.debounceMs=5000;}
 uint8_t bytes[SettingsBytes];assert(encode(s,bytes,sizeof(bytes)));
 FILE*f=tmpfile();assert(f);assert(fwrite(bytes,1,sizeof(bytes),f)==sizeof(bytes));rewind(f);uint8_t read[SettingsBytes];assert(fread(read,1,sizeof(read),f)==sizeof(read));fclose(f);
 Settings restored;assert(decode(read,sizeof(read),restored));assert(restored.enabled&&restored.customMute&&restored.volume==23&&restored.tone==Tone::Low);
 for(uint8_t i=0;i<4;i++)assert(fabs(restored.rules[i].threshold-s.rules[i].threshold)<0.001&&restored.rules[i].sensor==s.rules[i].sensor&&restored.rules[i].debounceMs==5000);
 assert(!decode(read,sizeof(read)-1,restored));read[20]^=1;assert(!decode(read,sizeof(read),restored));
 memcpy(read,bytes,sizeof(read));read[4]=2;put32(read+92,checksum(read,92));assert(!decode(read,sizeof(read),restored));
 memcpy(read,bytes,sizeof(read));read[7]=255;put32(read+92,checksum(read,92));assert(!decode(read,sizeof(read),restored));
 puts("persistence: versioned bounded file roundtrip, truncation/corruption/version/range rejection PASS");
}
static Episode event(const char*id,uint32_t gen=1){return {id,gen,true,false,true};}
static void scheduling(){
 Settings s=on();Episode e[EpisodeCount]{};Scheduler q;q.tick(e,s,0,true);
 e[0]=event("coolant");q.tick(e,s,1,true);auto serial=q.voice.serial;assert(q.voice.priority==Priority::Critical&&q.voice.tone==Tone::Critical);
 q.tick(e,s,950,true);assert(q.voice.priority==Priority::None);q.tick(e,s,960,true);assert(q.voice.serial==serial+1);
 e[0].acknowledged=true;q.tick(e,s,970,true);assert(q.voice.priority==Priority::None);
 // A new generation with the same ID is eligible, regardless of the old ack.
 e[0]=event("coolant",2);q.tick(e,s,1000,true);assert(q.voice.priority==Priority::Critical);
 e[0].fresh=false;q.tick(e,s,1001,true);assert(q.voice.priority==Priority::None);e[0].fresh=true;q.tick(e,s,1002,true);assert(q.voice.priority==Priority::None);
 e[0]={};e[3]=event("custom1");e[4]=event("custom2");q.tick(e,s,1010,true);assert(q.voice.priority==Priority::Custom&&q.source==3);
 q.tick(e,s,1500,true);assert(q.source==4);q.tick(e,s,2000,true);assert(q.voice.priority==Priority::None);
 // Critical preempts custom immediately, coalesces simultaneous critical rules,
 // and consumes competing custom edges so they cannot sound after critical ack.
 e[3]=event("custom1",2);q.tick(e,s,2100,true);assert(q.voice.priority==Priority::Custom);
 e[0]=event("coolant",3);e[1]=event("oilTemp");e[5]=event("custom3");q.tick(e,s,2101,true);assert(q.voice.priority==Priority::Critical);
 assert(!q.preview(e,s,2102,true));e[0].acknowledged=e[1].acknowledged=true;q.tick(e,s,2103,true);assert(q.voice.priority==Priority::None);
 q.tick(e,s,2200,true);assert(q.voice.priority==Priority::None);
 // Quiet explicit preview uses at most 5%, even when automatic sound is off.
 s.enabled=false;assert(q.preview(e,s,2300,true)&&q.voice.volume==5);q.tick(e,s,2301,true);assert(q.voice.priority==Priority::Preview);
 assert(!q.preview(e,s,2302,true));s.enabled=true;e[2]=event("battery");q.tick(e,s,2303,true);assert(q.voice.priority==Priority::Critical);
 e[2].acknowledged=true;q.tick(e,s,2304,true);
 // Muted, disabled, unavailable, acknowledged and stale events never replay later.
 s.customMute=true;e[6]=event("custom4");q.tick(e,s,2400,true);s.customMute=false;q.tick(e,s,2401,true);assert(q.voice.priority==Priority::None);
 e[6]=event("custom4",2);e[6].fresh=false;q.tick(e,s,2500,true);e[6].fresh=true;q.tick(e,s,2501,true);assert(q.voice.priority==Priority::None);
 e[6]=event("custom4",3);q.tick(e,s,2600,false);q.tick(e,s,2601,true);assert(q.voice.priority==Priority::None);
 s.enabled=false;e[6]=event("custom4",4);q.tick(e,s,2700,true);s.enabled=true;q.tick(e,s,2701,true);assert(q.voice.priority==Priority::None);
 // No boot playback from a pre-existing snapshot.
 Scheduler boot;boot.tick(e,s,3000,true);assert(boot.voice.priority==Priority::None);
 puts("scheduler: ID/generation dedupe, simultaneous alerts, rearm, ack, no stale/unmute replay, quiet preview and critical preemption PASS");
}
struct FakeOutput:AudioAdapter {
 bool available=true,fail=false,busy=false;size_t total=0;int stops=0;int maximum=0;
 bool ready()const override{return available;}
 Write write(const int16_t *pcm,size_t n,size_t&accepted)override{
  if(fail){accepted=0;return Write::Failed;}if(busy){accepted=0;return Write::Busy;}
  accepted=std::min(n,(size_t)13);total+=accepted;for(size_t i=0;i<accepted;i++)maximum=std::max(maximum,abs((int)pcm[i]));return Write::Ok;
 }
 void stop()override{stops++;}
};
static void output(){
 PinUse actual[]={{24,"LCD"},{22,"touch"},{7,"ABS TX"},{43,"SDMMC"}};
 auto hardware=checkHardware(actual,4,true);assert(hardware.status==HardwareStatus::PinConflict&&hardware.pin==7&&!strcmp(hardware.owner,"ABS TX"));
 PinUse noConflict[]={{24,"LCD"},{22,"touch"},{43,"SDMMC"}};
 assert(checkHardware(noConflict,3,false).status==HardwareStatus::RevisionUnverified);
 assert(checkHardware(noConflict,3,true).status==HardwareStatus::DriverOff);
 for(int pin:{CodecSda,CodecScl,Mclk,Bclk,Ws,Dout,Din,Pa}){PinUse use{pin,"fixture"};assert(checkHardware(&use,1,true).status==HardwareStatus::PinConflict);}
 DisabledAdapter disabled;assert(!disabled.ready());size_t accepted=99;assert(disabled.write(nullptr,0,accepted)==Write::Failed&&accepted==0);
 FakeOutput output;TonePlayer player;Voice preview{1,Priority::Preview,Tone::Double,5,180};
 output.busy=true;player.step(preview,output);assert(player.pending==80&&output.total==0);
 output.busy=false;for(int i=0;i<800;i++)player.step(preview,output);assert(output.total==2880&&output.maximum<=1638&&!player.failed);
 Voice critical{2,Priority::Critical,Tone::Critical,10,900};int stops=output.stops;player.step(critical,output);assert(output.stops==stops+1&&player.serial==2);
 output.fail=true;player.step(critical,output);assert(player.failed);size_t total=output.total;player.step(critical,output);assert(output.total==total);
 // Missing or failed speaker has no access to rule state and cannot clear alerts.
 CriticalState state;CriticalRule r={"fixture","Fixture","V","",0,10,1,1000};state.observe(r,12,0,true,0);state.observe(r,12,1000,true,1000);assert(state.active);
 puts("output: all pin conflicts and revision gates, drivers off, bounded PCM, Busy/short writes, failure fallback, preemption flush PASS");
}
int main(){rules();persistence();scheduling();output();}
