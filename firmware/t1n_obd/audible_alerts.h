#pragma once
#include "critical_alerts.h"
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>

namespace audible {
// Episodes: 3 critical, 4 custom rules, then the low-tire alert (custom priority).
constexpr uint8_t CustomCount=4, CriticalCount=3, TireEpisode=7, EpisodeCount=8;
// AlertMs: critical siren and the longest any voice may play. A custom alert
// rings for CustomMs; a preview plays one pattern, PreviewMs.
constexpr uint32_t FreshMs=24000, AlertMs=15000, CustomMs=6000, PreviewMs=2600;
constexpr uint8_t MaxVolume=100;
enum class Sensor:uint8_t {Coolant,Oil,Battery,Rail,Map,LowFuel,Intake,Rpm,Speed,Count};
enum class Direction:uint8_t {Above,Below};
enum class Tone:uint8_t {Chime,Double,Low,Rising,Count,Critical=255};
struct SensorInfo {const char *label,*unit;double min,max,hysteresis,scale,offset;};
// Configuration bounds in displayed units; these do not replace safety limits.
static const SensorInfo Sensors[]={
 {"Coolant","F",-40,302,5.4,1.8,32},{"Engine oil","F",-40,392,9,1.8,32},
 {"Battery","V",0,32,0.3,1,0},{"Fuel rail","psi",0,29008,145,14.5038,0},
 {"Boost / MAP","psi",0,72.519,1,0.0145038,0},{"Low-side fuel","psi",0,145.038,3,14.5038,0},
 {"Intake air","F",-40,302,5.4,1.8,32},{"Engine RPM","rpm",0,6000,100,1,0},
 {"Vehicle speed","mph",0,155.343,2,0.621371,0}
};
static const char *const CustomIds[]={"custom1","custom2","custom3","custom4"};
static const char *const ToneNames[]={"Chime","Double beep","Soft pulse","Rising notes"};
struct CustomRule {
 bool enabled=false;Sensor sensor=Sensor::Coolant;Direction direction=Direction::Above;
 double threshold=230,hysteresis=5.4;uint32_t debounceMs=2000;
};
// Each slot starts as a useful, distinct rule, off until tapped ON: earlier
// warnings than the built-in coolant (239 °F) and oil (266 °F) alerts, intake
// heat soak, and over-revving.
static const CustomRule DefaultRules[CustomCount]={
 {false,Sensor::Coolant,Direction::Above,225,5.4,10000},
 {false,Sensor::Oil,Direction::Above,255,9,10000},
 {false,Sensor::Intake,Direction::Above,140,5.4,10000},
 {false,Sensor::Rpm,Direction::Above,3800,100,2000},
};
struct Settings {
 bool enabled=false,customMute=false;uint8_t volume=10;Tone tone=Tone::Chime;
 CustomRule rules[CustomCount]{DefaultRules[0],DefaultRules[1],DefaultRules[2],DefaultRules[3]};
};
// Older firmware filled every slot with the same unused rule (coolant above
// 230 °F, off). Swap those for the slot's default; edited or enabled rules stay.
inline bool upgradeUnusedRules(Settings &s){
 bool changed=false;
 for(uint8_t i=0;i<CustomCount;i++){
  const CustomRule &r=s.rules[i];
  if(!r.enabled&&r.sensor==Sensor::Coolant&&r.direction==Direction::Above&&r.threshold==230&&r.hysteresis==5.4&&r.debounceMs==2000){
   s.rules[i]=DefaultRules[i];changed=true;
  }
 }
 return changed;
}
inline bool validRule(const CustomRule &r){
 if((uint8_t)r.sensor>=(uint8_t)Sensor::Count||(uint8_t)r.direction>1)return false;
 const auto &s=Sensors[(uint8_t)r.sensor];
 return isfinite(r.threshold)&&r.threshold>=s.min&&r.threshold<=s.max&&
  isfinite(r.hysteresis)&&r.hysteresis>0&&r.hysteresis<=(s.max-s.min)/2&&
  (r.direction==Direction::Above?r.threshold-r.hysteresis>=s.min:r.threshold+r.hysteresis<=s.max)&&
  r.debounceMs>=1000&&r.debounceMs<=30000;
}
inline bool validSettings(const Settings &s){
 if(s.volume>MaxVolume||(uint8_t)s.tone>=(uint8_t)Tone::Count)return false;
 for(const auto &r:s.rules)if(!validRule(r))return false;
 return true;
}
inline bool sameRule(const CustomRule&a,const CustomRule&b){return a.enabled==b.enabled&&a.sensor==b.sensor&&a.direction==b.direction&&a.threshold==b.threshold&&a.hysteresis==b.hysteresis&&a.debounceMs==b.debounceMs;}
inline bool parseNumber(const char *text,double &out){
 if(!text||!*text||strlen(text)>20)return false;
 // A typed decimal only: reject whitespace, exponents, NaN, infinity and tails.
 bool digit=false,dot=false;
 for(size_t i=0;text[i];i++){char c=text[i];if(c>='0'&&c<='9'){digit=true;continue;}if(c=='-'&&i==0)continue;if(c=='.'&&!dot){dot=true;continue;}return false;}
 if(!digit)return false;
 errno=0;char *end=nullptr;double n=strtod(text,&end);
 if(errno||!end||*end||!isfinite(n))return false;
 out=n;return true;
}
struct Sample {double value=0;uint32_t at=0;bool valid=false;};
inline bool fresh(const Sample &s,uint32_t now){return s.valid&&isfinite(s.value)&&(uint32_t)(now-s.at)<=FreshMs;}
inline double displayed(Sensor id,double raw){const auto &s=Sensors[(uint8_t)id];return raw*s.scale+s.offset;}
struct CustomStates {
 CriticalState states[CustomCount]{};uint32_t lastSample[CustomCount]{};bool sampled[CustomCount]{};
 void tick(const Settings &settings,const Sample *samples,uint32_t now){
  for(uint8_t i=0;i<CustomCount;i++){
   const auto &r=settings.rules[i];auto &state=states[i];const auto &sample=samples[(uint8_t)r.sensor];
   const auto &info=Sensors[(uint8_t)r.sensor];double value=displayed(r.sensor,sample.value);
   bool valid=r.enabled&&fresh(sample,now)&&isfinite(value)&&value>=info.min&&value<=info.max;
   if(!valid){state.fresh=false;state.pending=false;sampled[i]=false;continue;}
   state.fresh=true;
   // Only a new measurement can advance debounce or clear an active alert.
   if(sampled[i]&&lastSample[i]==sample.at)continue;
   sampled[i]=true;lastSample[i]=sample.at;
   CriticalRule rule={CustomIds[i],info.label,info.unit,"Custom threshold exceeded",
    r.direction==Direction::Below?r.threshold:-INFINITY,
    r.direction==Direction::Above?r.threshold:INFINITY,r.hysteresis,r.debounceMs};
   state.observe(rule,value,sample.at,true,now);
  }
 }
 bool canApply(const Settings &before,const Settings &after)const{
  for(uint8_t i=0;i<CustomCount;i++)if(states[i].active&&!sameRule(before.rules[i],after.rules[i]))return false;
  return true;
 }
 void changed(const Settings &before,const Settings &after){
  for(uint8_t i=0;i<CustomCount;i++)if(!sameRule(before.rules[i],after.rules[i])){
   uint32_t generation=states[i].generation;states[i]={};states[i].generation=generation;sampled[i]=false;
  }
 }
};
// Explicit, versioned wire format: no struct padding, native doubles or pointers in NVS.
constexpr size_t SettingsBytes=96;
inline void put32(uint8_t *p,uint32_t n){for(int i=0;i<4;i++)p[i]=(uint8_t)(n>>(8*i));}
inline uint32_t get32(const uint8_t*p){uint32_t n=0;for(int i=0;i<4;i++)n|=(uint32_t)p[i]<<(8*i);return n;}
inline uint32_t checksum(const uint8_t*p,size_t n){uint32_t h=2166136261U;while(n--)h=(h^*p++)*16777619U;return h;}
inline bool encode(const Settings&s,uint8_t*out,size_t n){
 if(n!=SettingsBytes||!validSettings(s))return false;
 memset(out,0,n);memcpy(out,"AUD1",4);out[4]=1;out[5]=s.enabled;out[6]=s.customMute;out[7]=s.volume;out[8]=(uint8_t)s.tone;
 for(uint8_t i=0;i<CustomCount;i++){const auto&r=s.rules[i];uint8_t*p=out+12+i*20;p[0]=r.enabled;p[1]=(uint8_t)r.sensor;p[2]=(uint8_t)r.direction;
  put32(p+4,(uint32_t)(int32_t)llround(r.threshold*1000));put32(p+8,(uint32_t)llround(r.hysteresis*1000));put32(p+12,r.debounceMs);}
 put32(out+92,checksum(out,92));return true;
}
inline bool decode(const uint8_t*in,size_t n,Settings &out){
 if(n!=SettingsBytes||memcmp(in,"AUD1",4)||in[4]!=1||in[5]>1||in[6]>1||get32(in+92)!=checksum(in,92))return false;
 Settings s;s.enabled=in[5];s.customMute=in[6];s.volume=in[7];s.tone=(Tone)in[8];
 for(uint8_t i=0;i<CustomCount;i++){const uint8_t*p=in+12+i*20;auto&r=s.rules[i];if(p[0]>1)return false;r.enabled=p[0];r.sensor=(Sensor)p[1];r.direction=(Direction)p[2];
  r.threshold=(int32_t)get32(p+4)/1000.0;r.hysteresis=get32(p+8)/1000.0;r.debounceMs=get32(p+12);}
 if(!validSettings(s))return false;
 out=s;return true;
}
struct Episode {const char*id=nullptr;uint32_t generation=0;bool active=false,acknowledged=false,fresh=false;};
enum class Priority:uint8_t {None,Preview,Custom,Critical};
struct Voice {uint32_t serial=0;Priority priority=Priority::None;Tone tone=Tone::Chime;uint8_t volume=0;uint32_t durationMs=0;};
struct Scheduler {
 struct Key {char id[16]{};uint32_t generation=0;};Key consumed[EpisodeCount]{};
 Voice voice{};uint32_t started=0;int source=-1;bool initialized=false;
 bool seen(uint8_t i,const Episode&e)const{return consumed[i].generation==e.generation&&e.id&&!strcmp(consumed[i].id,e.id);}
 void consume(uint8_t i,const Episode&e){snprintf(consumed[i].id,sizeof(consumed[i].id),"%s",e.id?e.id:"");consumed[i].generation=e.generation;}
 void stop(){if(voice.priority!=Priority::None){voice.priority=Priority::None;++voice.serial;}source=-1;}
 void start(Priority p,Tone tone,uint8_t volume,uint32_t duration,uint32_t now,int index){voice={voice.serial+1,p,tone,volume,duration};started=now;source=index;}
 void tick(const Episode *e,const Settings&s,uint32_t now,bool available){
  if(!initialized){for(uint8_t i=0;i<EpisodeCount;i++)if(e[i].active)consume(i,e[i]);initialized=true;}
  bool critical=false;for(uint8_t i=0;i<CriticalCount;i++)critical|=e[i].active&&!e[i].acknowledged;
  if(voice.priority!=Priority::None&&((uint32_t)(now-started)>=voice.durationMs||!available||(!s.enabled&&voice.priority!=Priority::Preview)||!s.volume||
   (source>=0&&(!e[source].active||e[source].acknowledged||!e[source].fresh))||
   (voice.priority==Priority::Custom&&s.customMute)||(critical&&voice.priority!=Priority::Critical)))stop();
  int candidate=-1;
  for(uint8_t i=0;i<EpisodeCount;i++){
   if(!e[i].active||!e[i].generation||seen(i,e[i]))continue;
   // Every occurrence is consumed when inaudible; never replay on unmute or freshening.
   if(e[i].acknowledged||!e[i].fresh||!available||!s.enabled||!s.volume||
      (i>=CriticalCount&&(s.customMute||critical))){consume(i,e[i]);continue;}
   if(candidate<0)candidate=i;
  }
  if(candidate<0)return;
  if(candidate<CriticalCount){
   stop();for(uint8_t i=0;i<CriticalCount;i++)if(e[i].active)consume(i,e[i]);
   start(Priority::Critical,Tone::Critical,s.volume,AlertMs,now,candidate);
  }else if(voice.priority==Priority::None||voice.priority==Priority::Preview){
   stop();consume(candidate,e[candidate]);start(Priority::Custom,s.tone,s.volume,CustomMs,now,candidate);
  }
 }
 // One pattern of a tone (the saved one unless given) at the saved volume.
 // A new preview replaces one still playing.
 bool preview(const Episode*e,const Settings&s,uint32_t now,bool available,Tone tone=Tone::Count){
  if(!available||!s.volume||(voice.priority!=Priority::None&&voice.priority!=Priority::Preview))return false;
  for(uint8_t i=0;i<CriticalCount;i++)if(e[i].active&&!e[i].acknowledged)return false;
  stop();start(Priority::Preview,tone<Tone::Count?tone:s.tone,s.volume,PreviewMs,now,-1);return true;
 }
};
}
