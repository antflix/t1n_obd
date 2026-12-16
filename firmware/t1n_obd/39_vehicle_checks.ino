// Start-up check and wheel-speed balance, on the diagnostic task. Both only
// read values the live polling already collects; neither sends a request.
#include "p4_vehicle_view.h"

static startup::Checker startupCheck;
static wheels::Result wheelResult{};
static wheels::Session wheelSession;
static uint8_t wheelSource=0;              // 0 none, 1 transmission, 2 ABS
static uint32_t wheelAt=0,wheelSeen=0;     // sample time; last transmission frame used
static float wheelValue[4]={NAN,NAN,NAN,NAN},wheelKmh[4]={NAN,NAN,NAN,NAN};
static bool wheelHasKmh=false;

// Engine state from fresh RPM readings only: a reading that pauses while the
// scanner visits another module is not a stop, and the return is not a start.
enum class EngineSeen : uint8_t { Unknown,Stopped,Running };
static EngineSeen engineSeen=EngineSeen::Unknown;
static uint32_t engineSeenAt=0;
// Fault notices are numbered as they arrive. Codes numbered since the previous
// engine start (or since power-up) and still unread are new to the driver.
static uint32_t vcInboxMark=0,vcInboxPrevMark=0;

static startup::Sample vcSample(const ValueState &v){return {float(v.value),v.updatedMs,v.valid};}

static void startupInputs(startup::Inputs &in){
  in.rpm=vcSample(engRpm);in.idleTarget=vcSample(engIdleTarget);in.speed=vcSample(engSpeed);in.pedal=vcSample(engPedal1);
  in.rail=vcSample(engRail);in.railTarget=vcSample(engRailTarget);in.boost=vcSample(engBoost);in.atmos=vcSample(engAtmos);
  in.maf=vcSample(engMaf);in.mafTarget=vcSample(engMafTarget);in.lowFuel=vcSample(engLowFuel);in.lowFuelMin=vcSample(engLowFuelMin);
  in.battery=vcSample(engBattery);in.tcmBattery=vcSample(egsBattery);in.supply1=vcSample(engSensor5v1);in.supply2=vcSample(engSensor5v2);
  in.limp=vcSample(egsLimp);
  const MonModule &e=monModules[0],&t=monModules[2];
  in.scanned=e.dtcBaseline;
  in.unread=0;in.engineActive=0;in.engineStored=0;in.transmission=t.dtcCount;
  for(uint8_t k=0;k<e.dtcCount&&k<32;k++){if(((e.statuses[k]>>5)&3)==3)in.engineActive++;else in.engineStored++;}
  for(uint32_t i=0;i<faultInbox.count;i++)if(faultInbox.items[i].id>=vcInboxPrevMark&&in.unread<255)in.unread++;
}

static void startupFinished(){
  String s="Start-up check: ";
  const startup::State o=startupCheck.overall();
  if(o==startup::State::Pass)s+="all clear";
  else{
    bool first=true;
    for(uint8_t c=0;c<startup::Count;c++){
      const startup::State st=startupCheck.item[c].state;
      if(st!=startup::State::Fail&&st!=startup::State::Warn)continue;
      s+=String(first?"":", ")+startup::checkTitle(c)+(st==startup::State::Fail?" failed":" needs a look");first=false;
    }
  }
  const uint8_t skipped=startupCheck.count(startup::State::Skipped);
  if(skipped)s+=" ("+String(skipped)+" not checked)";
  activity(s);
}

static void wheelEvaluate(uint8_t source,const ValueState *const w[4],float minMoving,uint32_t at){
  wheels::Input in{};
  for(int i=0;i<4;i++){in.speed[i]=float(w[i]->value);in.valid[i]=w[i]->valid;wheelValue[i]=float(w[i]->value);}
  wheelResult=wheels::evaluate(in,minMoving);
  wheelSession.add(wheelResult);
  wheelSource=source;wheelAt=at;
  // Transmission wheel speeds are revolutions per minute; its rear-axle road
  // speed converts them, so the picture can show mph per wheel.
  wheelHasKmh=false;
  if(source==2){for(int i=0;i<4;i++)wheelKmh[i]=wheelValue[i];wheelHasKmh=true;}
  else if(egsVehicleSpeed.valid&&uint32_t(at-egsVehicleSpeed.updatedMs)<3000){
    const float rear=(wheelValue[2]+wheelValue[3])/2;
    if(rear>20){for(int i=0;i<4;i++)wheelKmh[i]=float(egsVehicleSpeed.value)*wheelValue[i]/rear;wheelHasKmh=true;}
    else if(egsVehicleSpeed.value<1){for(int i=0;i<4;i++)wheelKmh[i]=0;wheelHasKmh=true;}
  }
}

void vehicleChecksTick(){
  const uint32_t now=millis();
  // Engine start: a fresh reading above running speed after a fresh stopped one
  // (or the first reading after power-up).
  if(engRpm.valid&&engRpm.updatedMs!=engineSeenAt&&uint32_t(now-engRpm.updatedMs)<3000){
    engineSeenAt=engRpm.updatedMs;
    const bool running=health::engineRunning(true,engRpm.value);
    if(running&&engineSeen!=EngineSeen::Running){
      startupCheck.begin(now);wheelSession.reset();
      vcInboxPrevMark=vcInboxMark;vcInboxMark=faultInbox.nextId;
      activity("Engine started: start-up check running");
    }
    if(running)engineSeen=EngineSeen::Running;
    else if(engRpm.value<300)engineSeen=EngineSeen::Stopped;
  }
  if(startupCheck.active&&!startupCheck.finishedAt){
    startup::Inputs in{};startupInputs(in);
    startupCheck.tick(in,now);
    if(startupCheck.finishedAt)startupFinished();
  }
  // Wheel speeds: the transmission frame carries all four together; ABS only
  // while the scanner is visiting it.
  const ValueState *tcm[4]={&egsWheelFLRpm,&egsWheelFRRpm,&egsWheelRLRpm,&egsWheelRRRpm};
  const ValueState *abs[4]={&absWheelFL,&absWheelFR,&absWheelRL,&absWheelRR};
  if(egsWheelFLRpm.valid&&egsWheelFLRpm.updatedMs!=wheelSeen){
    wheelSeen=egsWheelFLRpm.updatedMs;
    wheelEvaluate(1,tcm,100.0f,egsWheelFLRpm.updatedMs);  // 100 rpm is about 8 mph
  } else if(activeModule==MOD_ABS&&absWheelFL.valid&&absWheelFL.updatedMs!=wheelAt&&uint32_t(now-wheelAt)>3000){
    wheelEvaluate(2,abs,15.0f,absWheelFL.updatedMs);
  }
}

static bool wheelFresh(uint32_t now){return wheelSource&&uint32_t(now-wheelAt)<5000;}

void vehicleChecksView(P4VehicleView &v){
  const uint32_t now=millis();
  P4StartupView &s=v.startup;
  s.generation=startupCheck.generation;s.active=startupCheck.active;s.finished=startupCheck.finished();
  s.elapsedMs=startupCheck.active?now-startupCheck.startedAt:0;s.overall=startupCheck.overall();
  for(uint8_t c=0;c<startup::Count;c++)s.item[c]=startupCheck.item[c];
  P4WheelView &w=v.wheels;
  w.source=wheelSource;w.fresh=wheelFresh(now);w.ageMs=wheelSource?now-wheelAt:0;
  w.moving=wheelResult.moving;w.turning=wheelResult.turning;w.hasKmh=wheelHasKmh;
  w.samples=wheelSession.samples;w.averageReady=wheelSession.ready();
  for(int i=0;i<4;i++){w.value[i]=wheelValue[i];w.kmh[i]=wheelKmh[i];w.share[i]=wheelResult.share[i];w.level[i]=wheelResult.level[i];w.average[i]=wheelSession.average(i);}
  tpmsView(v.tpms);
}

static String vcNum(float v,int decimals){return isfinite(v)?String(v,decimals):String("null");}
static const char *wheelLevelName(wheels::Level l){return l==wheels::Ok?"ok":l==wheels::Watch?"watch":l==wheels::Off?"off":"unknown";}

String startupCheckJson(){
  const uint32_t now=millis();
  String s="{\"active\":"+String(startupCheck.active?"true":"false")+",\"generation\":"+String(startupCheck.generation);
  if(startupCheck.active){
    s+=",\"startedAgoMs\":"+String(now-startupCheck.startedAt)+",\"finished\":"+String(startupCheck.finishedAt?"true":"false");
    s+=",\"overall\":\""+String(startup::stateName(startupCheck.overall()))+"\"";
    if(historyNow())s+=",\"startedEpoch\":"+String(historyNow()-(now-startupCheck.startedAt)/1000);
    s+=",\"checks\":[";
    static const char *const notes[]={"","noReading","moved","unread","activeCodes","storedCodes","limp","low","high"};
    for(uint8_t c=0;c<startup::Count;c++){
      const startup::Item &i=startupCheck.item[c];
      if(c)s+=",";
      s+="{\"id\":\""+String(startup::checkId(c))+"\",\"title\":\""+startup::checkTitle(c)+"\",\"state\":\""+startup::stateName(i.state)+"\"";
      s+=",\"value\":"+vcNum(i.value,2)+",\"reference\":"+vcNum(i.reference,2);
      if(i.note&&i.note<sizeof(notes)/sizeof(*notes))s+=",\"note\":\""+String(notes[i.note])+"\"";
      s+="}";
    }
    s+="]";
  }
  return s+"}";
}

String wheelsJson(){
  const uint32_t now=millis();
  static const char *const names[4]={"FL","FR","RL","RR"};
  String s="{\"source\":\""+String(wheelSource==1?"transmission":wheelSource==2?"abs":"none")+"\"";
  s+=",\"unit\":\""+String(wheelSource==2?"km/h":"rpm")+"\",\"fresh\":"+String(wheelFresh(now)?"true":"false");
  if(!wheelSource)return s+"}";
  s+=",\"ageMs\":"+String(now-wheelAt)+",\"moving\":"+String(wheelResult.moving?"true":"false")+",\"turning\":"+String(wheelResult.turning?"true":"false");
  s+=",\"overall\":\""+String(wheelLevelName(wheelResult.overall))+"\",\"samples\":"+String(wheelSession.samples)+",\"averageReady\":"+String(wheelSession.ready()?"true":"false");
  s+=",\"wheels\":[";
  for(int i=0;i<4;i++){
    if(i)s+=",";
    s+="{\"id\":\""+String(names[i])+"\",\"value\":"+vcNum(wheelValue[i],1)+",\"kmh\":"+(wheelHasKmh?vcNum(wheelKmh[i],1):String("null"));
    s+=",\"share\":"+vcNum(wheelResult.share[i],4)+",\"level\":\""+wheelLevelName(wheelResult.level[i])+"\",\"dead\":"+String(wheelResult.dead[i]?"true":"false");
    s+=",\"average\":"+vcNum(wheelSession.average(i),4)+"}";
  }
  return s+"]}";
}
