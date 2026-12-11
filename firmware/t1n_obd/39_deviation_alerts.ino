// Boost and rail pressure against target (deviation_alerts.h). Each new target
// sample is one check. A warning goes to the activity log (and so the drive
// log), /api/warnings and the touchscreen Alerts page; it is not a critical
// takeover and needs no acknowledgement.
#include "deviation_alerts.h"
deviation::State deviationStates[deviation::Count];
static uint32_t deviationTargetSeen=0;

static deviation::Reading deviationReading(const ValueState &v){return {v.value,v.updatedMs,v.valid};}
static String deviationText(deviation::Kind k,const deviation::State &s){
  const deviation::Rule &r=deviation::Rules[k];
  char text[160];
  if(r.boost)snprintf(text,sizeof(text),"%s by %.1f psi (target %.1f psi, actual %.1f psi) at %.0f rpm",
    r.label,s.deviation*0.0145038,(s.target-1013)*0.0145038,(s.actual-1013)*0.0145038,s.rpm);
  else snprintf(text,sizeof(text),"%s by %.0f psi (target %.0f psi, actual %.0f psi) at %.0f rpm",
    r.label,s.deviation*14.5038,s.target*14.5038,s.actual*14.5038,s.rpm);
  return String(text);
}
void deviationAlertsTick(){
  // Boost and rail targets arrive together in group 0x30.
  const uint32_t at=engBoostTarget.updatedMs>engRailTarget.updatedMs?engBoostTarget.updatedMs:engRailTarget.updatedMs;
  if(!at||at==deviationTargetSeen)return;
  deviationTargetSeen=at;
  const uint32_t now=millis();
  const deviation::Reading rpm=deviationReading(engRpm),atmos=deviationReading(engAtmos);
  for(uint8_t k=0;k<deviation::Count;k++){
    const deviation::Rule &r=deviation::Rules[k];
    const deviation::Reading actual=deviationReading(r.boost?engBoost:engRail),target=deviationReading(r.boost?engBoostTarget:engRailTarget);
    deviation::State &s=deviationStates[k];
    const deviation::Change c=deviation::check((deviation::Kind)k,s,actual,target,rpm,atmos,now);
    if(c==deviation::Change::Raised)activity("WARNING: "+deviationText((deviation::Kind)k,s));
    else if(c==deviation::Change::Cleared)activity(String("Warning cleared: ")+r.label+" (worst "+
      (r.boost?String(s.worst*0.0145038,1):String(s.worst*14.5038,0))+" psi)");
  }
}
void deviationAlertsSend(){
  String out="{\"schemaVersion\":1,\"uptimeMs\":"+String(millis())+",\"warnings\":[";
  const uint32_t now=millis();
  for(uint8_t k=0;k<deviation::Count;k++){
    const deviation::Rule &r=deviation::Rules[k];const deviation::State &s=deviationStates[k];
    const double scale=r.boost?0.0145038:14.5038;
    if(k)out+=",";
    out+="{\"id\":\""+String(r.id)+"\",\"label\":\""+String(r.label)+"\",\"active\":"+(s.active?"true":"false")
      +",\"episodes\":"+String(s.episodes)+",\"deviationPsi\":"+(isfinite(s.deviation)?String(s.deviation*scale,1):"null")
      +",\"worstPsi\":"+String(s.worst*scale,1)+",\"lastActiveAgoMs\":"+(s.lastActiveMs?String(now-s.lastActiveMs):"null")
      +",\"lastCheckAgoMs\":"+(s.lastUsableMs?String(now-s.lastUsableMs):"null")+"}";
  }
  web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",out+"]}");
}
