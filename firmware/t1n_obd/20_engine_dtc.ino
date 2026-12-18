#include "air_mass.h"
#include "egs_freeze_frame.h"
#include "fuel_economy.h"
extern uint32_t lastDtcScanMs; // scheduled scan timestamp, defined in 90_setup.ino
// Shared negative-response descriptions, also used by HVAC diagnostics.
String kwpNrcText(uint8_t nrc){switch(nrc){case 0x10:return"General reject";case 0x11:return"Service not supported";case 0x12:return"Sub-function not supported";case 0x21:return"Busy / repeat request";case 0x22:return"Conditions not correct";case 0x31:return"Request out of range";case 0x33:return"Security access denied";case 0x35:return"Invalid key";case 0x36:return"Exceeded attempts";case 0x37:return"Required delay not expired";case 0x78:return"Response pending";default:return"Unknown NRC 0x"+hex2(nrc);}}
// ---------------- Live data ----------------
uint16_t be16(const uint8_t*p){return((uint16_t)p[0]<<8)|p[1];}
String metricLine(const String&name,double value,const String&unit,int decimals=1){return name+": "+String(value,decimals)+(unit.length()?" "+unit:"")+"\n";}
const uint8_t* findPositivePayload(const uint8_t*frame,size_t fn,uint8_t group,size_t&rem){const uint8_t*p=nullptr;size_t pn=0;if(!responsePayload(frame,fn,p,pn)||pn<2)return nullptr;if(p[0]!=0x61||p[1]!=group)return nullptr;rem=pn;return p;}
int16_t sbe16(const uint8_t*p){return(int16_t)be16(p);}
String decodeLiveGroup(uint8_t id,const uint8_t*frame,size_t fn){
  size_t rem=0;const uint8_t*p=findPositivePayload(frame,fn,id,rem);
  if(!p){const uint8_t*q=nullptr;size_t qn=0;if(responsePayload(frame,fn,q,qn)&&qn>=3&&q[0]==0x7F)return"Negative response: 7F "+hex2(q[1])+" "+hex2(q[2])+"\n";return"No 61 "+hex2(id)+" positive response.\n";}
  String out;auto have=[&](size_t off,size_t len){return rem>=off+len;};

  if(id==0x10){
    if(have(3,1)){double v=p[3]*0.392;setNum(engLoad,v,"%",1);out+=metricLine("Calculated load",v,"%",1);}
    if(have(5,1)){double v=p[5]-40.0;setNum(engCoolant,v,"°C",0);out+=metricLine("Coolant temp",v,"C",0);}
    if(have(7,1)){double v=p[7]*10.0;setNum(engBoost,v,"hPa",0);out+=metricLine("Boost pressure",v,"hPa",0);}
    if(have(8,2)){double v=be16(p+8)*0.25;setNum(engRpm,v,"rpm",0);out+=metricLine("RPM",v,"rpm",0);}
    if(have(11,1)){double v=p[11];setNum(engSpeed,v,"km/h",0);out+=metricLine("Vehicle speed",v,"km/h",0);}
    if(have(13,1)){double v=p[13]-40.0;setNum(engIntake,v,"°C",0);out+=metricLine("Intake temp",v,"C",0);}
    if(have(14,2)){double v=air_mass::fromGramsPerSecond(be16(p+14)*0.01);setNum(engMaf,v,"kg/h",1);out+=metricLine("Air mass",v,"kg/h",1);}
    if(have(17,1)){double v=p[17]*0.392;setNum(engPedal1,v,"%",1);out+=metricLine("Accelerator",v,"%",1);}
  }

  if(id==0x12){
    if(have(2,2)){double v=be16(p+2)*0.1-273.14;setNum(engCoolant,v,"°C",1);out+=metricLine("Coolant temp",v,"C",1);}
    if(have(4,2)){double v=be16(p+4)*0.1-273.14;setNum(engIntake,v,"°C",1);out+=metricLine("Intake temp",v,"C",1);}
    if(have(6,2)){double v=be16(p+6)*0.1-273.14;setNum(engFuelTemp,v,"°C",1);out+=metricLine("Fuel temp",v,"C",1);}
    if(have(8,2)){double v=be16(p+8)*0.1-273.14;setNum(engOilTemp,v,"°C",1);out+=metricLine("Oil temp",v,"C",1);}
    if(have(10,2)){uint16_t raw=be16(p+10);if(raw==0x08B7){engEgtPre.valid=false;}else{double v=raw*0.1-273.14;setNum(engEgtPre,v,"°C",1);out+=metricLine("EGT before catalyst",v,"C",1);}}
    if(have(12,2)){double v=be16(p+12);setNum(engRpm,v,"rpm",0);out+=metricLine("RPM",v,"rpm",0);}
    if(have(14,2)){double v=be16(p+14)*0.01;setNum(engPedal1,v,"%",2);out+=metricLine("Accelerator 1",v,"%",2);}
    if(have(16,2)){double v=be16(p+16)*0.1;setNum(engMaf,v,"kg/h",1);out+=metricLine("Air mass",v,"kg/h",1);}
    if(have(18,2)){double v=be16(p+18);setNum(engBoost,v,"hPa",0);out+=metricLine("Boost pressure",v,"hPa",0);}
    if(have(20,2)){double v=be16(p+20)*0.1;setNum(engRail,v,"bar",1);out+=metricLine("Rail pressure",v,"bar",1);}
  }

  if(id==0x13){
    if(have(2,2)){double v=be16(p+2);setNum(engAtmos,v,"hPa",0);out+=metricLine("Atmospheric pressure",v,"hPa",0);}
    if(have(4,2)){double v=be16(p+4)*0.02362;setNum(engBattery,v,"V",2);out+=metricLine("Battery voltage",v,"V",2);}
    // The separate 21 22 diagnostic presentation uses a different scaling for
    // these same raw words. Prefer it for the displayed sensor-supply values.
    if(have(10,2)){double v=be16(p+10)*0.01;setNum(engPedal2,v,"%",2);out+=metricLine("Accelerator 2",v,"%",2);}
    if(have(12,2)){uint16_t raw=be16(p+12);if(raw==0x08B7){engEgtPost.valid=false;}else{double v=raw*0.1-273.14;setNum(engEgtPost,v,"°C",1);out+=metricLine("EGT after catalyst",v,"C",1);}}
    if(have(15,1)){if(p[15]==0xFF)engOilQuality.valid=false;else{double v=p[15]*0.01969+1.0;setNum(engOilQuality,v,"",2);out+=metricLine("Oil quality",v,"",2);}}
    if(have(17,1)){if(p[17]==0xFF)engOilLevel.valid=false;else{double v=p[17]*0.315;setNum(engOilLevel,v,"mm",1);out+=metricLine("Oil level MOK",v,"mm",1);}}
    if(have(18,2)){double hpa=be16(p+18);setNum(engLowFuel,hpa/1000.0,"bar",3);out+=metricLine("Low fuel pressure",hpa/1000.0,"bar",3);}
  }

  if(id==0x18){
    bool populated=false;for(size_t i=2;i<rem;i++)if(p[i]){populated=true;break;}
    if(!populated){engEgr.valid=false;engBoostDuty.valid=false;}
    if(populated&&have(2,2)){double v=be16(p+2)*0.01;setNum(engEgr,v,"%",1);out+=metricLine("EGR duty",v,"%",2);}
    if(populated&&have(4,2)){double v=be16(p+4)*0.01;setNum(engBoostDuty,v,"%",1);out+=metricLine("Boost actuator duty",v,"%",2);}
    if(have(30,2)&&be16(p+30)!=0){double v=be16(p+30)*0.1;setNum(engRail,v,"bar",1);out+=metricLine("Rail pressure",v,"bar",1);} // Zero-filled actuator block must not overwrite valid rail pressure from 21 12
  }

  if(id==0x20){
    if(have(28,2)){double v=be16(p+28)*0.0048876;setNum(engLowFuelRawV,v,"V",3);out+=metricLine("Low fuel pressure sensor raw",v,"V",3);}
  }

  if(id==0x22){
    if(have(26,2)){double v=be16(p+26)*0.0067605;setNum(engSensor5v1,v,"V",3);out+=metricLine("Sensor supply 1 (diagnostic)",v,"V",3);}
    if(have(28,2)){double v=be16(p+28)*0.0067605;setNum(engSensor5v2,v,"V",3);out+=metricLine("Sensor supply 2 (diagnostic)",v,"V",3);}
    if(have(30,2)){double v=be16(p+30);setNum(engDrvCurrent,v,"mA",0);out+=metricLine("Pressure-control valve current",v,"mA",0);}
    if(have(32,2)){double hpa=be16(p+32);setNum(engLowFuelDiag,hpa/1000.0,"bar",3);out+=metricLine("Low fuel pressure diagnostic",hpa/1000.0,"bar",3);}
  }

  if(id==0x28){
    if(have(2,2))out+=metricLine("RPM",be16(p+2),"rpm",0);
    if(have(4,2)){double v=be16(p+4)*0.01;setNum(engFuelQty,v,"mm³/stroke",2);out+=metricLine("Momentary fuel amount",v,"mm3/stroke",2);}
    // Fuel flow from this reply's own RPM and fuel amount, so both describe the
    // same moment (fuel_economy.h). The engine-off reply can carry a stale
    // amount with zero RPM; that is no flow, not a fault.
    if(have(2,2)&&have(4,2)){
      const double rpm=be16(p+2),qty=be16(p+4)*0.01;
      const fuel_economy::Sample sample{0,0,rpm,rpm>0?qty:0};
      if(fuel_economy::valid(sample)){const double lph=fuel_economy::litersPerHour(sample);setNum(engFuelRate,lph,"L/h",2);out+=metricLine("Estimated fuel flow",lph,"L/h",2);}
      else engFuelRate.valid=false;
    }
    bool selective=false;for(size_t i=6;i<rem&&i<28;i++)if(p[i]){selective=true;break;}
    for(int cyl=0;cyl<5;cyl++){size_t off=6+cyl*2;if(!selective)engCylRpm[cyl].valid=false;else if(have(off,2)){double v=be16(p+off);setNum(engCylRpm[cyl],v,"rpm",0);out+=metricLine("Cylinder "+String(cyl+1)+" selective RPM",v,"rpm",0);}}
    for(int cyl=0;cyl<5;cyl++){size_t off=18+cyl*2;if(!selective)engCylCorr[cyl].valid=false;else if(have(off,2)){double v=sbe16(p+off)*0.01;setNum(engCylCorr[cyl],v,"mm³/stroke",2);out+=metricLine("Cylinder "+String(cyl+1)+" fuel correction",v,"mm3/stroke",2);}}
  }

  if(id==0x30){
    if(have(2,2)){double v=be16(p+2);setNum(engIdleTarget,v,"rpm",0);out+=metricLine("Idle target RPM",v,"rpm",0);}
    if(have(4,2)){double v=be16(p+4);setNum(engDiagIdleTarget,v,"rpm",0);out+=metricLine("Diagnostic idle target",v,"rpm",0);}
    if(have(6,2)){double v=be16(p+6)*0.01;setNum(engSpeedTarget,v,"km/h",2);out+=metricLine("Speed target",v,"km/h",2);}
    if(have(8,2)){double v=be16(p+8)*0.1;setNum(engAirMassTarget,v,"mg/stroke",1);out+=metricLine("Air-mass target after limiting",v,"mg/stroke",1);}
    // The same target as air flow, at the latest engine speed (group 0x10 is read every other request).
    if(have(8,2)&&engRpm.valid&&uint32_t(millis()-engRpm.updatedMs)<3000&&engRpm.value>400){double v=air_mass::targetKgPerHour(be16(p+8)*0.1,engRpm.value);setNum(engMafTarget,v,"kg/h",1);out+=metricLine("Air-mass target (flow)",v,"kg/h",1);}
    else if(have(8,2))engMafTarget.valid=false;
    if(have(10,2)){double v=be16(p+10)*0.1;setNum(engEgrAirMassTarget,v,"mg/stroke",1);out+=metricLine("EGR air-mass target",v,"mg/stroke",1);}
    if(have(12,2)){double v=be16(p+12);setNum(engBoostTarget,v,"hPa",0);out+=metricLine("Boost target",v,"hPa",0);}
    if(have(14,2)){double v=be16(p+14)*0.01;setNum(engFuelReqPWG,v,"mm³/stroke",2);out+=metricLine("Desired fuel quantity PWG",v,"mm3/stroke",2);}
    if(have(16,2)){double v=be16(p+16)*0.01;setNum(engFuelReqFGR,v,"mm³/stroke",2);out+=metricLine("Desired fuel quantity FGR",v,"mm3/stroke",2);}
    if(have(18,2)){double v=be16(p+18)*0.01;setNum(engFuelReqSync,v,"mm³/stroke",2);out+=metricLine("Desired fuel quantity sync",v,"mm3/stroke",2);}
    if(have(20,2)){double v=be16(p+20)*0.01;setNum(engFuelReqADR,v,"mm³/stroke",2);out+=metricLine("Desired fuel quantity ADR",v,"mm3/stroke",2);}
    if(have(22,2)){double v=be16(p+22)*0.1;setNum(engRailTarget,v,"bar",1);out+=metricLine("Rail-pressure target",v,"bar",1);}
    if(have(24,2)){double hpa=be16(p+24);setNum(engLowFuelMin,hpa/1000.0,"bar",3);out+=metricLine("Minimum low fuel pressure",hpa/1000.0,"bar",3);}
  }
  return out.length()?out:"Positive response received; no built-in decoded fields for this packet.\n";
}
#include "engine_session.h"
uint32_t engineLastContactMs=0;bool engineContacted=false;
EngineLinkStats engineLink;
bool pollLiveGroup(LiveGroup&g){
  uint8_t payload[]={0x21,g.id};uint8_t r[256];size_t rn=0;engineLink.requests++;
  if(!sendKwpPayload(payload,sizeof(payload),r,rn,500)){
    g.raw=lastRxHex;g.decoded="No valid response: "+lastError+"\n";
    // Record each failed engine request so a dropout can be explained later.
    engineLink.failures++;engineLink.lastFailureMs=millis();
    snprintf(engineLink.lastFailure,sizeof(engineLink.lastFailure),"21 %02X: %s",g.id,lastError.c_str());
    activity("Engine request 21 "+hex2(g.id)+" failed ("+String(consecutiveRequestFailures+1)+" in a row): "+lastError+(lastRxHex.length()?"; RX "+lastRxHex.substring(0,60):""));
    notePollResult(false);return false;
  }
  g.raw=bytesHex(r,rn);g.decoded=decodeLiveGroup(g.id,r,rn);
  engineLastContactMs=millis();engineContacted=true;
  notePollResult(true);return true;
}
String allLiveText(){String s;for(int i=0;i<LIVE_GROUP_COUNT;i++){LiveGroup&g=liveGroups[i];if(!g.enabled&&!g.raw.length())continue;s+="=== 21 "+hex2(g.id)+" - "+String(g.name)+" ===\n";if(g.decoded.length())s+=g.decoded;else s+="Waiting for data...\n";if(g.raw.length())s+="RAW: "+g.raw+"\n";s+="\n";}return s.length()?s:"No live data yet.";}
#include "live_focus.h"
#include "live_schedule.h"
static LiveGroup *liveGroupById(uint8_t id){for(int i=0;i<LIVE_GROUP_COUNT;i++)if(liveGroups[i].id==id)return &liveGroups[i];return nullptr;}
void engineLivePollTick(){if(!livePolling||!diagnosticSession||busy)return;if((int32_t)(millis()-nextPollMs)<0)return;
  // A touchscreen trend chart asks for its own groups more often (live_focus.h).
  static uint32_t focusSlot=0;
  const LiveFocus f=liveFocusRead();
  uint32_t enabledCount=0;
  for(const auto &group:liveGroups)if(group.enabled)enabledCount++;
  const uint8_t focus=liveFocusPick(f,millis(),focusSlot,liveFocusCycle(cfg.pollIntervalMs,enabledCount));
  if(focus||(f.actual&&int32_t(f.until-millis())>0))focusSlot++;
  if(focus){LiveGroup *g=liveGroupById(focus);if(g&&g->enabled){busy=true;pollLiveGroup(*g);busy=false;nextPollMs=millis()+cfg.pollIntervalMs;return;}}
  // Weighted order: the fast gauges every other request (live_schedule.h).
  static uint32_t scheduleSlot=0;
  const uint8_t id=liveScheduleNext(scheduleSlot,[](uint8_t g){const LiveGroup *x=liveGroupById(g);return x&&x->enabled;});
  if(LiveGroup *g=id?liveGroupById(id):nullptr){busy=true;pollLiveGroup(*g);busy=false;}
  // A group not in the order (added later) still gets a turn now and then.
  else for(int tries=0;tries<LIVE_GROUP_COUNT;tries++){pollIndex%=LIVE_GROUP_COUNT;LiveGroup&g=liveGroups[pollIndex++];if(g.enabled){busy=true;pollLiveGroup(g);busy=false;break;}}
  nextPollMs=millis()+cfg.pollIntervalMs;}

String dtcCodeString(uint16_t raw){const char kinds[4]={'P','C','B','U'};char out[7];char kind=kinds[(raw>>14)&3];uint8_t d1=(raw>>12)&3;uint16_t rest=raw&0x0FFF;sprintf(out,"%c%1X%03X",kind,d1,rest);return String(out);}
String dtcStatusText(uint8_t s){uint8_t storage=(s>>5)&3;String st;if(storage==0)st="not detected";else if(storage==1)st="stored / not currently present";else if(storage==2)st="pending/implementation-specific";else st="active/stored";st+=(s&0x10)?", test incomplete":", test complete";if(s&0x80)st+=", warning requested";return st;}
String egsEnvActualGear(uint8_t x){
  const uint8_t gear=x&0x0f;
  const char *label=egs_snapshot::gearLabel(gear,false);
  return label?String(label):"Raw "+String(gear);
}
String egsEnvTargetGear(uint8_t x){
  const uint8_t gear=x>>4;
  const char *label=egs_snapshot::gearLabel(gear,true);
  return label?String(label):"Raw 0x"+hex2(x&0xf0);
}
String egsEnvSelector(uint8_t x){
  const char *label=egs_snapshot::selectorLabel(x);
  return label?String(label):"Raw "+String(x);
}
String decodeEgsEnvironment(uint16_t code,const uint8_t*p,size_t pn){
  using namespace egs_snapshot;
  const Snapshot snapshot=decodeLegacyResponse(code,p,pn);
  if(snapshot.state!=State::Available)return"Environment response format not recognized.\n";
  String s="Freeze-frame / environment data:\n";
  uint8_t flags=p[6];
  s+="  Symptom ID: "+String(p[5])+"\n";
  s+="  Error flags: 0x"+hex2(flags)+" · "+String((flags&0x20)?"detected since init":"restored/not newly detected")+" · "+String((flags&0x10)?"reaction active":"reaction inactive")+" · "+String((flags&0x01)?"checked":"not checked")+" · "+String((flags&0x40)?"static":"sporadic")+"\n";
  s+="  Error counter: "+String(p[7])+" · warm-up counter: "+String(p[8])+" · drive-cycle counter: "+String(p[9])+"\n";
  auto addFrame=[&](const char*name,const Frame &f,size_t tOff,size_t extraOff){
    s+="  "+String(name)+":\n";
    s+="    Time after reset: "+String(be16(p+tOff))+" s\n";
    if(f.defined&Distance)s+="    Odometer: "+String(f.odometerKm)+" km / "+String(f.odometerKm*0.621371,0)+" mi\n";
    else s+="    Odometer: undefined\n";
    s+="    Battery: "+String(f.defined&Voltage?String(f.batteryDecivolts*0.1,1)+" V":"undefined")+"\n";
    if(f.defined&Temperature){double tc=f.temperatureC;s+="    Transmission temp: "+String(tc,0)+" C / "+String(tc*9.0/5.0+32.0,0)+" F\n";}
    else s+="    Transmission temp: undefined\n";
    s+="    Gear actual / target: "+egsEnvActualGear(f.actualGear)+" / "+egsEnvTargetGear(f.targetGear<<4)+"\n";
    s+="    Output RPM: "+String(f.defined&OutputSpeed?String(f.outputRpm):"undefined")+"\n";
    s+="    Turbine RPM: "+String(f.defined&TurbineSpeed?String(f.turbineRpm):"undefined")+"\n";
    s+="    Selector: "+egsEnvSelector(f.selector)+"\n";
    s+="    Extra info: "+bytesHex(p+extraOff,6)+"\n";
  };
  addFrame("First occurrence",snapshot.first,13,25);
  s+="  History pointer: "+String(p[49])+(snapshot.history==History::FirstOnly?" (only first freeze frame valid)":snapshot.history==History::FirstAndLast?" (first and last freeze frames valid)":" (last occurrence unknown)")+"\n";
  if(snapshot.history==History::FirstAndLast)addFrame("Last occurrence",snapshot.last,31,43);
  return s;
}
// One optional detail transaction per scheduler slot. No detail reads in GETs.
static bool dtcTextTruncated=false;
static uint8_t dtcUnsupportedService[6]={};
void dtcDetailBeginSession(uint8_t module){if(module<6)dtcUnsupportedService[module]=0;}
static struct {
  bool pending=false; uint8_t module=0,count=0,index=0;
  uint32_t due=0; uint16_t codes[32]={}; uint8_t statuses[32]={};
  DtcSubFault details[32];
  uint32_t egsSession=0;
  egs_snapshot::Snapshot frames[32]{};
} dtcScan;
// Only the accepted transmission list owns this RAM-only generation.
static struct {
  uint32_t scan=0;
  uint16_t codes[32]{};
  uint8_t count=0;
  egs_snapshot::Snapshot frames[32]{};
} egsPublished;
bool readEgsPublishedFrame(uint32_t acceptedScan,uint16_t code,egs_snapshot::Snapshot &out){
  out={};
  if(!acceptedScan||egsPublished.scan!=acceptedScan)return false;
  for(uint8_t i=0;i<egsPublished.count;i++)if(egsPublished.codes[i]==code){
    out=egsPublished.frames[i];return true;
  }
  return false;
}
bool egsDetailOwnerMatches(){
  return dtcScan.module==2&&dtcScan.egsSession&&egsIdentitySession==dtcScan.egsSession&&
      egsKnownSnapshotProfile&&diagnosticSession&&(uint8_t)activeModule==2;
}
void finishDtcScan(){
  if(!dtcScan.pending)return;
  const uint32_t accepted=monitorDtcSnapshot(dtcScan.module,dtcScan.codes,dtcScan.statuses,dtcScan.count,dtcScan.details);
  if(accepted&&dtcScan.module==2){
    egsPublished.scan=accepted;
    egsPublished.count=egsDetailOwnerMatches()?dtcScan.count:0;
    for(uint8_t i=0;i<egsPublished.count;i++){
      egsPublished.codes[i]=dtcScan.codes[i];egsPublished.frames[i]=dtcScan.frames[i];
    }
  }
  dtcScan.pending=false;
}
void dtcDetailTick(){
  if(!dtcScan.pending)return;
  // A scan owned by the other K-line session continues in that session.
  if((uint8_t)activeModule!=dtcScan.module&&kParkedHas((ModuleId)dtcScan.module))return;
  if(!diagnosticSession||(uint8_t)activeModule!=dtcScan.module){finishDtcScan();return;}
  if(busy||(int32_t)(millis()-dtcScan.due)<0||(int32_t)(millis()-nextPollMs)<0)return;
  uint8_t i=dtcScan.index;uint16_t code=dtcScan.codes[i];
  uint8_t req[]={0x17,(uint8_t)(code>>8),(uint8_t)code},frame[256];size_t size=0;
  busy=true;bool ok=sendKwpPayload(req,sizeof(req),frame,size,1000);busy=false;
  const uint8_t *payload=nullptr;size_t length=0;
  if(ok)ok=responsePayload(frame,size,payload,length);
  DtcSubFault value=decodeDtcSubFault(dtcScan.module,code,ok?payload:nullptr,ok?length:0);
  dtcScan.details[i]=value;
  if(egsDetailOwnerMatches())dtcScan.frames[i]=egs_snapshot::decodeLegacyResponse(code,ok?payload:nullptr,ok?length:0);
  String line="\n"+dtcCodeString(code)+" sub-fault: ";
  if(value.state==DTC_DETAIL_OK){
    line+=(value.kind==DTC_CR2_MASK?"CR2 mask ":"EGS symptom ")+String(value.value)+" (0x"+hex2(value.value)+")\n";
    if(dtcScan.module==2)line+=decodeEgsEnvironment(code,payload,length);
  }else line+=String(value.state==DTC_DETAIL_UNSUPPORTED?"unsupported":"unavailable")+(value.nrc?"; NRC "+hex2(value.nrc):"")+"\n";
  // Preserve the existing raw/environment view without an unbounded scan String.
  if(!dtcTextTruncated&&dtcText.length()+line.length()<=8000)dtcText+=line;
  else if(!dtcTextTruncated){dtcText+="\nFurther environment text omitted; all sub-fault values remain in the structured fault API.\n";dtcTextTruncated=true;}
  dtcScan.index++;
  if(value.nrc==0x11||value.nrc==0x12){
    dtcUnsupportedService[dtcScan.module]=value.nrc;
    for(uint8_t j=dtcScan.index;j<dtcScan.count;j++)dtcScan.details[j]=value;
    dtcScan.index=dtcScan.count;
  }
  nextPollMs=millis()+cfg.pollIntervalMs;
  dtcScan.due=nextPollMs+cfg.pollIntervalMs;
  if(dtcScan.index>=dtcScan.count)finishDtcScan();
}
bool readDTCs(){
  if(dtcScan.pending)finishDtcScan();
  if(activeModule==MOD_ABS){dtcText="Fault code reading is not available for the ABS module yet.";return false;}
  if(activeModule!=MOD_ENGINE&&activeModule!=MOD_EGS){dtcText="Fault code reading is not available for this module yet.";return false;}
  if(!diagnosticSession){dtcText="Not connected.";return false;}
  // Only the two verified read-only summary requests are allowed here.
  const uint8_t payload[]={0x18,0x02,(uint8_t)(activeModule==MOD_EGS?0xFF:0x00),0x00};
  const size_t plen=sizeof(payload);
  uint8_t r[256];size_t rn=0;busy=true;bool ok=sendKwpPayload(payload,plen,r,rn,900);busy=false;if(!ok){dtcText="DTC read failed: "+lastError+"\nRAW: "+lastRxHex;return false;}
  const uint8_t*p=nullptr;size_t pn=0;if(!responsePayload(r,rn,p,pn)){dtcText="Invalid KWP DTC response.";return false;}
  if(pn>=3&&p[0]==0x7F){dtcText="ECU negative response to service "+hex2(p[1])+": NRC "+hex2(p[2])+"\nRAW: "+bytesHex(r,rn);return false;}
  uint8_t expected=(uint8_t)(payload[0]+0x40);if(pn<1||p[0]!=expected){dtcText="Unexpected DTC response. Expected positive service "+hex2(expected)+".\nRAW: "+bytesHex(r,rn);return false;}
  if(pn<2){dtcText="Service 18 response too short.\nRAW: "+bytesHex(r,rn);return false;}
  uint8_t count=p[1];if(count>32||pn!=2U+3U*count){dtcText="DTC response incomplete or oversized; previous snapshot retained.";return false;}String out="Reported DTC count: "+String(count)+"\n";size_t pos=2;int parsed=0;uint16_t codes[32];uint8_t statuses[32];int stored=0;
  while(pos+2<pn&&parsed<count&&stored<32){uint16_t code=((uint16_t)p[pos]<<8)|p[pos+1];uint8_t status=p[pos+2];for(uint8_t i=0;i<stored;i++)if(codes[i]==code){dtcText="Duplicate DTC in summary; previous snapshot retained.";return false;}codes[stored]=code;statuses[stored]=status;stored++;out+=dtcCodeString(code)+"  raw="+hex2(p[pos])+hex2(p[pos+1])+"  status="+hex2(status);if(activeModule!=MOD_EGS)out+="  "+dtcStatusText(status);else out+="  (raw EGS status; bit meaning not yet source-validated)";out+="\n";pos+=3;parsed++;}
  if(count>32 || parsed!=count){
    dtcText="DTC response incomplete or exceeds 32 entries; previous snapshot retained.";
    return false;
  }
  // A success is different from a communications failure. Only validated,
  // complete snapshots participate in NEW/CLEARED/status-transition tracking.
  dtcScan.module=(uint8_t)activeModule;dtcScan.count=(uint8_t)stored;dtcScan.index=0;
  dtcScan.egsSession=(activeModule==MOD_EGS&&egsKnownSnapshotProfile)?egsIdentitySession:0;
  for(uint8_t i=0;i<stored;i++){
    dtcScan.codes[i]=codes[i];dtcScan.statuses[i]=statuses[i];dtcScan.details[i]=DtcSubFault{};
    if(dtcScan.egsSession)dtcScan.frames[i]={};
    if(dtcUnsupportedService[dtcScan.module])dtcScan.details[i]={0,0,DTC_DETAIL_UNSUPPORTED,dtcUnsupportedService[dtcScan.module]};
  }
  dtcScan.pending=true;dtcScan.due=millis()+cfg.pollIntervalMs;
  if(count==0)out+="No stored DTCs reported.\n";
  out+="Summary RAW: "+bytesHex(r,rn)+"\n";
  if(stored)out+=dtcUnsupportedService[dtcScan.module]?"\nDetailed sub-fault service unsupported in this session; live readings continue.\n":"\nDetailed sub-fault reads are being scheduled between live requests.\n";
  dtcText=out;dtcTextTruncated=false;if(!stored||dtcUnsupportedService[dtcScan.module])finishDtcScan();return true;
}

bool parseHexString(String s,uint8_t*out,size_t&n,size_t maxn){s.replace(","," ");s.replace("-"," ");s.trim();n=0;int p=0;while(p<(int)s.length()&&n<maxn){while(p<(int)s.length()&&s[p]==' ')p++;if(p>=(int)s.length())break;int e=s.indexOf(' ',p);if(e<0)e=s.length();String t=s.substring(p,e);char*ep;long v=strtol(t.c_str(),&ep,16);if(*ep||v<0||v>255)return false;out[n++]=(uint8_t)v;p=e+1;}return n>0;}

// Explicit fault clear for one module: the engine (service 14 00 00, as the
// original scanner sends it) or the transmission (14 FF 00, all groups, on its
// own K-line session). Never runs from polling or a GET request. The only
// vehicle condition is that it is not moving: a fresh speed above 2 mph blocks
// it. Stale or missing speed does not, so an engine-off clear still works.
bool auxClearFaults(String &error);bool auxEnsure(ModuleId mod);  // 21_kline_context.ino
static bool faultVehicleMoving(){return engSpeed.valid&&uint32_t(millis()-engSpeed.updatedMs)<5000&&engSpeed.value>3.5;}
const char *faultClearBlocked(uint8_t module){
 if(module!=0&&module!=2)return "Clearing is not available for this module yet";
 if(operatorOwns())return "Stop the active test or confirm physical recovery first.";
 if(faultVehicleMoving())return "Stop the van first";
 if(busy||dtcScan.pending)return "Fault scan in progress; try again in a few seconds";
 if(module==0&&(!diagnosticSession||activeModule!=MOD_ENGINE))return "Engine ECU must be connected";
 if(module==2&&!(auxActive()&&auxModule()==MOD_EGS)&&!auxSupported(MOD_EGS))return "Transmission is not connected";
 return "";
}
// status: HTTP-style result (200 accepted, 409 blocked, 502 not confirmed).
int faultClearModule(uint8_t module,String &message){
 const char *blocked=faultClearBlocked(module);
 if(blocked[0]){message=blocked;return 409;}
 if(module==2){
  if(!auxEnsure(MOD_EGS)){message="Transmission did not connect; nothing was cleared";return 502;}
  String error;
  if(!auxClearFaults(error)){
   message="Transmission did not confirm code clearing";
   if(error.length()){message+=": ";message+=error;}
   message+="; previous fault list retained";return 502;
  }
  activity("Transmission fault clear explicitly requested and accepted");
  message="Transmission codes cleared. Refreshing its fault list; codes may return.";
  return 200;
 }
 const uint8_t payload[]={0x14,0x00,0x00};uint8_t response[256];size_t length=0;
 busy=true;bool okay=sendKwpPayload(payload,sizeof(payload),response,length,900);busy=false;
 const uint8_t *p=nullptr;size_t size=0;
 if(!okay||!responsePayload(response,length,p,size)||size<1||p[0]!=0x54){
  message="ECU did not confirm code clearing; previous fault list retained";return 502;
 }
 // Read back real ECU results. Acceptance alone must never empty the UI list.
 activity("Engine fault clear explicitly requested and accepted");
 bool readOkay=readDTCs();lastDtcScanMs=millis();
 message=readOkay?"Clear accepted. Refreshing ECU fault results; faults may return.":"Clear accepted, but readback failed. Previous fault list retained.";
 return 200;
}
void faultClearRequest(){
 const String confirm=web.arg("confirm");
 if(confirm!="stationary"&&confirm!="parked-engine-off"){
  web.send(400,"application/json","{\"error\":\"Confirm the clear request\"}");return;
 }
 const String m=web.arg("module");
 if(m.length()&&m!="0"&&m!="2"){web.send(400,"application/json","{\"error\":\"Unknown module\"}");return;}
 const uint8_t module=m=="2"?2:0;
 String message;const int status=faultClearModule(module,message);
 if(status==200)web.send(200,"application/json",String("{\"ok\":true,\"message\":\"")+message+"\"}");
 else web.send(status,"application/json",String("{\"error\":\"")+message+"\"}");
}

