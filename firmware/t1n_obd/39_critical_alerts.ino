#include "critical_alerts.h"

// Reuse the existing coolant/oil/charging critical limits. Charging requires
// a fresh engine-running measurement; key-on engine-off voltage is not a fault.
static const CriticalRule criticalRules[]={
 {"coolant","Coolant temperature","°C","Stop safely and turn the engine off. Let it cool before inspection; do not open a hot coolant cap.",-INFINITY,115,3,2000},
 {"oilTemp","Engine oil temperature","°C","Stop safely and turn the engine off. Allow the engine to cool and investigate the cause.",-INFINITY,130,5,2000},
 {"battery","Charging voltage","V","Stop safely and check the charging system and drive belt. A failed belt can also stop coolant circulation.",12.5,15.2,0.3,5000}
};
static CriticalState criticalStates[3];
static_assert(sizeof(criticalStates)<=192,"Critical alerts must remain bounded");
void criticalAlertsTick(){
 const uint32_t now=millis();
 criticalStates[0].observe(criticalRules[0],engCoolant.value,engCoolant.updatedMs,engCoolant.valid,now);
 criticalStates[1].observe(criticalRules[1],engOilTemp.value,engOilTemp.updatedMs,engOilTemp.valid,now);
 const bool running=engRpm.valid&&!stale(engRpm)&&engRpm.value>400;
 criticalStates[2].observe(criticalRules[2],engBattery.value,engBattery.updatedMs,engBattery.valid&&running,now);
}
void criticalAlertsSend(){
 web.sendHeader("Cache-Control","no-store");web.setContentLength(CONTENT_LENGTH_UNKNOWN);
 web.send(200,"application/json","");
 BoundedJson out([](const char *data,size_t size,void*){web.sendContent(data,size);});
 out.raw("{\"schemaVersion\":1,\"uptimeMs\":");out.integer(millis());out.raw(",\"rules\":[");
 for(uint8_t i=0;i<3;i++){
  if(i)out.character(',');const CriticalRule &r=criticalRules[i];const CriticalState &s=criticalStates[i];
  out.raw("{\"id\":");out.string(r.id);out.raw(",\"label\":");out.string(r.label);
  out.raw(",\"unit\":");out.string(r.unit);out.raw(",\"action\":");out.string(r.action);
  out.raw(",\"low\":");out.number(r.low);out.raw(",\"high\":");out.number(r.high);
  out.raw(",\"active\":");out.raw(s.active?"true":"false");
  out.raw(",\"acknowledged\":");out.raw(s.acknowledged?"true":"false");
  out.raw(",\"fresh\":");out.raw(s.fresh?"true":"false");
  out.raw(",\"value\":");if(s.sampleMs)out.number(s.value);else out.raw("null");
  out.raw(",\"ageMs\":");if(s.sampleMs)out.integer(millis()-s.sampleMs);else out.raw("null");
  out.raw(",\"generation\":");out.integer(s.generation);out.character('}');
 }
 out.raw("]}");out.flush();web.sendContent("");
}
void criticalAlertsAcknowledge(){
 const String id=web.arg("id"),episode=web.arg("generation");
 if(!episode.length()||episode.length()>10){web.send(400,"application/json","{\"error\":\"Invalid alert episode\"}");return;}
 for(size_t i=0;i<episode.length();i++)if(!isdigit((unsigned char)episode[i])){web.send(400,"application/json","{\"error\":\"Invalid alert episode\"}");return;}
 const uint64_t n=strtoull(episode.c_str(),nullptr,10);
 for(uint8_t i=0;i<3;i++)if(id==criticalRules[i].id&&n<=UINT32_MAX&&criticalStates[i].acknowledge((uint32_t)n)){
  web.send(200,"application/json","{\"ok\":true}");return;
 }
 web.send(409,"application/json","{\"error\":\"Alert changed; refresh before acknowledging\"}");
}
