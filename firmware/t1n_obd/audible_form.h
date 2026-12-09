#pragma once
#include "audible_bridge.h"
namespace audible {
// Action and five settings fields, followed by six fields per custom rule.
constexpr int SaveFormFields=6+6*CustomCount;
inline bool unsignedField(const char *s,uint32_t &out){
 if(!s||!*s||strlen(s)>10)return false;
 uint64_t n=0;for(;*s;s++){if(*s<'0'||*s>'9')return false;n=n*10+(*s-'0');if(n>UINT32_MAX)return false;}
 out=(uint32_t)n;return true;
}
// Every complete save uses the same Settings validation/quantization as native.
// Getter returns bounded text; route rejects unknown and repeated field names.
template<class Get> bool parseForm(Get get,Request &r){
 uint32_t n=0;
 auto integer=[&](const char *key,uint32_t max,uint32_t &v){return unsignedField(get(key),v)&&v<=max;};
 if(!integer("revision",UINT32_MAX,r.revision)||!r.revision)return false;
 if(!integer("enabled",1,n))return false;r.settings.enabled=n;
 if(!integer("customMute",1,n))return false;r.settings.customMute=n;
 if(!integer("volume",MaxVolume,n))return false;r.settings.volume=n;
 if(!integer("tone",2,n))return false;r.settings.tone=(Tone)n;
 for(uint8_t i=0;i<CustomCount;i++){
  auto &rule=r.settings.rules[i];char key[24];
  auto field=[&](const char *name){snprintf(key,sizeof(key),"r%u%s",i,name);return get(key);};
  if(!unsignedField(field("Enabled"),n)||n>1)return false;rule.enabled=n;
  if(!unsignedField(field("Sensor"),n)||n>8)return false;rule.sensor=(Sensor)n;
  if(!unsignedField(field("Direction"),n)||n>1)return false;rule.direction=(Direction)n;
  if(!parseNumber(field("Threshold"),rule.threshold)||!parseNumber(field("Hysteresis"),rule.hysteresis))return false;
  if(!unsignedField(field("Debounce"),rule.debounceMs))return false;
 }
 return validSettings(r.settings);
}
inline const char *hardwareText(HardwareStatus status){
 switch(status){
 case HardwareStatus::Ready:return "Driver ready; hardware sound unverified offline";
 case HardwareStatus::PinConflict:return "Unsupported: speaker off; GPIO7 remains ABS TX, GPIO23 touch input";
 case HardwareStatus::Failed:return "Speaker unavailable: driver initialization or playback failed; amplifier disabled";
 default:return "Unsupported: speaker driver off";
 }
}
}
