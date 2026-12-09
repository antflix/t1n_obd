#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "operator_catalog.h"
#include "operator_tempmatik.h"
#include "operator_engine_output.h"
#include "operator_hbm.h"
#include "operator_tcm.h"
#include "operator_abs.h"
// Portable, bounded state machine. Only fixed, reviewed recipes below can send.
// The main diagnostic task calls tick(); display/browser callbacks only enqueue.
namespace optest {
enum class Reply { Accepted, Rejected, NoResponse, Invalid, PendingTimeout };
// Called only after transport framing/address/checksum validation.
inline Reply classify(const uint8_t *q,size_t qn,const uint8_t *p,size_t pn){
 if(!qn||!pn)return Reply::Invalid;
 if(pn==3&&p[0]==0x7F&&p[1]==q[0])return Reply::Rejected;
 if(q[0]==0x31&&qn>=2&&q[1]==0x23)return pn>=2&&p[1]==0x23&&(p[0]==0x71||(qn==3&&q[2]==2&&p[0]==0x73))?Reply::Accepted:Reply::Invalid;
 if(operator_tcm::allowed(q,qn)){
  if(q[0]==0x21)return pn>=2&&p[0]==0x61&&p[1]==q[1]?Reply::Accepted:Reply::Invalid;
  return pn>=2&&p[0]==0x70&&p[1]==0x10?Reply::Accepted:Reply::Invalid;
 }
 if(operator_hbm::allowed(q,qn)){
  if(q[0]==0x20)return pn>=1&&p[0]==0x60?Reply::Accepted:Reply::Invalid;
  return pn>=2&&p[0]==uint8_t(q[0]+0x40)&&p[1]==q[1]?Reply::Accepted:Reply::Invalid;
 }
 if(qn==2&&operator_tempmatik::allows(q,qn))
  return pn>=2&&p[0]==uint8_t(q[0]+0x40)&&p[1]==q[1]?Reply::Accepted:Reply::Invalid;
 if(q[0]==0x32)return pn>=2&&p[0]==0x72&&p[1]==0x23?Reply::Accepted:Reply::Invalid;
 if(q[0]==0x2A)return pn>=6&&p[0]==0x6A&&p[1]==1?Reply::Accepted:Reply::Invalid;
 if(q[0]==0x2F)return pn>=3&&p[0]==0x6F&&p[1]==0&&p[2]==4?Reply::Accepted:Reply::Invalid;
 return q[0]==0x30&&p[0]==0x70?Reply::Accepted:Reply::Invalid;
}
enum class State { Idle, Starting, Running, Ready, Stopping, Stopped, Failed, NoResponse, StopUnconfirmed, Recovered };
inline const char *name(State s){switch(s){case State::Idle:return "idle";case State::Starting:return "starting";case State::Running:return "running";case State::Ready:return "ready";case State::Stopping:return "stopping";case State::Stopped:return "stopped";case State::Failed:return "failed";case State::NoResponse:return "no response";case State::StopUnconfirmed:return "stop unconfirmed";case State::Recovered:return "recovered";}return "failed";}
inline const char *name(Reply r){switch(r){case Reply::Accepted:return "acknowledged";case Reply::Rejected:return "rejected";case Reply::NoResponse:return "no response";case Reply::Invalid:return "invalid response";case Reply::PendingTimeout:return "pending timed out";}return "invalid response";}
struct IO {
 virtual ~IO()=default;
 virtual bool available()=0;
 virtual bool connect(int guide)=0;
 virtual Reply request(const uint8_t*,size_t,uint8_t*,size_t&)=0;
 virtual bool persist(int guide)=0; // 0 clears; commit BEFORE output may be sent
 virtual void release()=0;
 virtual void keepalive()=0;
 virtual bool engineOutputSessionCurrent(int){return false;}
 virtual bool tcmOutputSessionCurrent(){return false;}
 virtual void teardown(){} // End the transport session, not a physical verdict.
 virtual uint32_t afterRequest(uint32_t tickNow){return tickNow;}
};
struct Runner {
 IO &io; int id=0; uint32_t job=0,revision=0,deadline=0,pollAt=0,trafficAt=0; State state=State::Idle;
 Reply command=Reply::Invalid,cleanup=Reply::Invalid,offReply=Reply::Invalid,releaseReply=Reply::Invalid; bool commandSent=false,stopAttempted=false,pending=false,owned=false,fresh=false,hasSample=false;
 uint8_t sample[4]{}; uint32_t sampledAt=0; int observation=0; // 0 not checked, 1 observed, 2 not observed
 char message[240]="Choose a test and confirm its setup.",raw[150]="",startRaw[150]="",stopRaw[150]="";
 uint32_t absBeforeAt=0,absWheelsAt=0,absEngineAt=0,tcmFirstAt=0,tcmLastAt=0;
 uint8_t phase=0,stopPhase=0; bool offOk=false,releaseOk=false,engineExitPosition=false;
 explicit Runner(IO &a):io(a){}
 void say(const char *s){snprintf(message,sizeof(message),"%s",s);revision++;}
 bool owns()const{return owned||pending;}
 static bool clusterGuide(int guide){return guide>=9&&guide<=12;}
 static bool hvacGuide(int guide){return guide>=1&&guide<=6;}
 bool cluster()const{return clusterGuide(id);}
 bool hvac()const{return hvacGuide(id);}
 bool active()const{return state==State::Starting||state==State::Running||state==State::Ready||state==State::Stopping;}
 bool validJob(uint32_t j)const{return j&&j==job;}
 void restore(int previous){if(!previous)return;id=previous;job=1;owned=pending=true;stopAttempted=true;state=State::StopUnconfirmed;say("Scanner restarted with an output pending. Retry Stop, or confirm normal physical operation to recover. No command was replayed.");}
 bool start(int guide,bool setup,uint32_t now){
  const auto *g=operatorGuide(guide);
  if(owns()||!io.available())return false;
  if(!g||!g->enabled||!setup)return false;
  id=guide;if(++job==0)++job;state=State::Starting;owned=true;pending=false;phase=0;stopPhase=0;stopAttempted=false;
  absBeforeAt=absWheelsAt=absEngineAt=tcmFirstAt=tcmLastAt=0;
  commandSent=false;fresh=false;hasSample=false;sampledAt=0;observation=0;raw[0]=startRaw[0]=stopRaw[0]=0;
  command=cleanup=offReply=releaseReply=Reply::Invalid;deadline=now+30000;pollAt=now;trafficAt=now;
  say("Connecting to the selected module. No output command has been sent.");return true;
 }
 Reply send(const uint8_t *p,size_t n,uint8_t *buf,size_t &len,uint32_t now){
  len=0;Reply r=io.request(p,n,buf,len);trafficAt=now;raw[0]=0;
  size_t used=0;for(size_t i=0;i<len&&i<48;i++)used+=snprintf(raw+used,sizeof(raw)-used,"%s%02X",i?" ":"",buf[i]);
  revision++;return r;
 }
 Reply send(const uint8_t *p,size_t n,uint32_t now){uint8_t b[256];size_t len=0;return send(p,n,b,len,now);}
 void finish(State s,const char *text){
  if(pending&&!io.persist(0)){state=State::StopUnconfirmed;owned=true;say("Output cleanup replied, but the saved pending state could not be cleared. Retry Stop or recovery.");return;}
  pending=owned=false;state=s;fresh=false;say(text);io.release();
 }
 bool stop(uint32_t j){if(!validJob(j)||!owns())return false;if(state==State::Stopping)return true;
  fresh=false;if(!pending){finish(State::Stopped,"Read cancelled / stopped. No output was enabled.");return true;}
  state=State::Stopping;stopPhase=0;stopAttempted=true;offOk=releaseOk=false;say("Stopping. Waiting for Off / cleanup replies; check the physical output.");return true;
 }
 bool recover(uint32_t j,bool physicallyNormal){
  if(!validJob(j)||!pending||state!=State::StopUnconfirmed||!stopAttempted||!physicallyNormal)return false;
  finish(State::Recovered,"You confirmed normal physical operation. Recovery cleared the lock; this is not a successful Stop reply.");return !owns();
 }
 bool observe(uint32_t j,int result){if(!validJob(j)||active()||result<0||result>2)return false;observation=result;revision++;return true;}
 bool next(uint32_t j,uint32_t now){
  if(!validJob(j)||!owned||state!=State::Ready)return false;
  if(id==28){if(!fresh||now-sampledAt>3000)return false;phase=2;state=State::Starting;say("Turning reversing lamps on once. Watch both lamps.");return true;}
  if(id==12){phase=2;state=State::Starting;say("Requesting the second LCD pattern. This is not Stop.");return true;}
  return false;
 }
 void tickTempmatik(uint32_t now){
  using namespace operator_tempmatik;
  if(state==State::Stopping){
   if(stopPhase==0){
    stopPhase=1;
    if(!io.connect(id)){
     io.teardown();cleanup=Reply::NoResponse;state=State::StopUnconfirmed;
     say("Could not reach the HVAC controller to cancel. Check that normal operation returned.");
    }
    return;
   }
   cleanup=releaseReply=send(cancel,sizeof(cancel),now);
   snprintf(stopRaw,sizeof(stopRaw),"%s",raw);
   io.teardown();
   if(cleanup!=Reply::Accepted){
    state=State::StopUnconfirmed;
    say("HVAC cancel was not confirmed. The session was closed. Check normal operation or retry release.");
    return;
   }
   if(command!=Reply::Accepted){
    finish(command==Reply::NoResponse?State::NoResponse:State::Failed,
     "HVAC test communication failed. Cancel acknowledged; no test result is available.");
    return;
   }
   finish(State::Stopped,"HVAC observation ended. Verify normal operation. No automatic pass/fail result.");
   return;
  }
  if(state==State::Starting&&phase==1){
   if(!io.persist(id)){finish(State::Failed,"Could not save recovery state. No output command was sent.");return;}
   pending=true;
   command=send(operator_tempmatik::start,sizeof(operator_tempmatik::start),now);
   commandSent=true;snprintf(startRaw,sizeof(startRaw),"%s",raw);
   if(command!=Reply::Accepted){stop(job);return;}
   phase=2;state=State::Running;
   const uint32_t replyAt=io.afterRequest(now);
   deadline=replyAt+windowMs;pollAt=replyAt+pollMs;
   say("Watch and listen for changes in HVAC operation for up to 90 seconds.");
   return;
  }
  if(state==State::Running&&(int32_t)(now-pollAt)>=0){
   // This response confirms communications only. Do not read an undocumented
   // phase, completion flag or verdict from the routine's host-side layout.
   command=send(status,sizeof(status),now);
   pollAt=io.afterRequest(now)+pollMs;
   if(command!=Reply::Accepted)stop(job);
  }
 }
 void tickEngineOutput(uint32_t now){
  using namespace operator_engine_output;
  if(state==State::Stopping){
   if(stopPhase==0){
    stopPhase=1;
    engineExitPosition=commandSent&&command==Reply::Accepted&&io.engineOutputSessionCurrent(id);
    if(!io.connect(id)){
     io.teardown();cleanup=Reply::NoResponse;state=State::StopUnconfirmed;
     say("Could not reach the engine controller for release. Check normal operation before continuing.");
    }
    return;
   }
   if(stopPhase==1){
    stopPhase=2;
    // The factory key-abort branch emits the second position. Do not replay
    // it in a recovery session or after losing the original reply/session.
    if(engineExitPosition&&io.engineOutputSessionCurrent(id)){
     offReply=send(position(id,1),5,now);
     snprintf(stopRaw,sizeof(stopRaw),"second position: %.119s",raw);return;
    }
   }
   cleanup=releaseReply=send(operator_engine_output::release,sizeof(operator_engine_output::release),now);
   const size_t used=strlen(stopRaw);
   snprintf(stopRaw+used,sizeof(stopRaw)-used,"%.3srelease: %.111s",used?" / ":"",raw);
   io.teardown();
   if(cleanup!=Reply::Accepted){
    state=State::StopUnconfirmed;
    say("Engine test release was not confirmed. Check normal operation or retry release.");
    return;
   }
   if(command!=Reply::Accepted){
    finish(command==Reply::NoResponse?State::NoResponse:State::Failed,
     "Engine test communication failed; release was acknowledged. No physical result is available.");
    return;
   }
   finish(State::Stopped,"Engine output window ended. Verify normal operation; no position is measured.");
   return;
  }
  if(state==State::Starting&&phase==1){
   if(!io.persist(id)){finish(State::Failed,"Could not save recovery state. No output command was sent.");return;}
   pending=true;
   command=send(position(id,0),5,now);
   commandSent=true;snprintf(startRaw,sizeof(startRaw),"%s",raw);
   if(command!=Reply::Accepted){stop(job);return;}
   phase=2;state=State::Running;
   const uint32_t replyAt=io.afterRequest(now);
   deadline=replyAt+windowMs;pollAt=replyAt+positionMs;
   say("Observe movement or sound. The second setting is a commanded position, not Off.");
   return;
  }
  if(state==State::Running&&phase<=5&&(int32_t)(now-pollAt)>=0){
   command=send(position(id,(phase-2)%2),5,now);phase++;
   pollAt=io.afterRequest(now)+positionMs;
   if(command!=Reply::Accepted)stop(job);
  }
 }
 void tickHeaterFan(uint32_t now){
  if(state==State::Stopping){
   if(stopPhase==0){
    stopPhase=1;
    if(!io.connect(id)){
     io.teardown();cleanup=Reply::NoResponse;state=State::StopUnconfirmed;
     say("Could not reach the heater. Keep clear and check that the fan stopped before recovery.");
    }
    return;
   }
   if(stopPhase==1){
    offReply=send(operator_hbm::zero,sizeof(operator_hbm::zero),now);offOk=offReply==Reply::Accepted;
    snprintf(stopRaw,sizeof(stopRaw),"zero: %.120s",raw);stopPhase=2;return;
   }
   // Send the dedicated exit even if zero was rejected or unanswered.
   releaseReply=send(operator_hbm::exit,sizeof(operator_hbm::exit),now);releaseOk=releaseReply==Reply::Accepted;
   const size_t used=strlen(stopRaw);
   snprintf(stopRaw+used,sizeof(stopRaw)-used," / exit %.120s",raw);
   io.teardown();
   cleanup=offOk?releaseReply:offReply;
   if(!offOk||!releaseOk){
    state=State::StopUnconfirmed;
    say("Heater fan zero or exit was not confirmed. Check that the fan stopped before recovery.");
   }else if(command!=Reply::Accepted){
    finish(command==Reply::NoResponse?State::NoResponse:State::Failed,
     "Heater test did not get an acceptance reply. Zero and exit replied. No physical result is available.");
   }else finish(State::Stopped,"Fan zero and exit replied. Confirm the fan stopped; no physical result is recorded.");
   return;
  }
  if(state!=State::Starting)return;
  if(phase==1){
   if(!io.persist(id)){
    finish(State::Failed,"Could not save heater recovery state. No fan command was sent.");return;
   }
   pending=true;
   command=send(operator_hbm::enter,sizeof(operator_hbm::enter),now);
   if(command!=Reply::Accepted){stop(job);return;}
   phase=2;return;
  }
  if(phase==2||phase==3){
   // This repeat is an explicit source step, not a retry after lost replies.
   command=send(operator_hbm::fan,sizeof(operator_hbm::fan),now);commandSent=true;
   snprintf(startRaw,sizeof(startRaw),"%s",raw);
   if(command!=Reply::Accepted){stop(job);return;}
   if(phase==2){deadline=io.afterRequest(now)+operator_hbm::observationMs;phase=3;return;}
   phase=4;state=State::Running;
   say("Listen for the heater fan. Fan zero and session exit follow automatically.");
  }
 }
 void tickAbs(uint32_t now){
  if(state==State::Stopping){
   if(stopPhase==0){stopPhase=1;if(!io.connect(id)){io.teardown();state=State::StopUnconfirmed;cleanup=Reply::NoResponse;say("ABS cleanup connection or KM20 identity failed. Return is unconfirmed; retry or confirm physical recovery.");}return;}
   if(stopPhase==1){
    const auto *q=id==52?operator_abs::indicatorOff:abs_off::kOff;
    cleanup=offReply=send(q,13,now);offOk=cleanup==Reply::Accepted;stopPhase=2;
    snprintf(stopRaw,sizeof(stopRaw),"%s",raw);
    if(!offOk){io.teardown();state=State::StopUnconfirmed;say("ABS Off was not acknowledged. No Start was retried. Keep clear; retry return or confirm physical recovery.");return;}
    if(id==52){io.teardown();
     if(command!=Reply::Accepted){finish(command==Reply::NoResponse||command==Reply::PendingTimeout?State::NoResponse:State::Failed,"Indicator request did not receive a valid reply; source Off was acknowledged.");return;}
     finish(State::Stopped,"Factory indicator Off acknowledged. Check the lamp returned to its normal indication; this is not an ABS health verdict.");return;}
    return;
   }
   uint8_t b[256];size_t n=0;releaseReply=send(abs_off::kStatus,sizeof(abs_off::kStatus),b,n,now);
   releaseOk=releaseReply==Reply::Accepted&&n>=7&&b[2]==0&&b[6]==0;
   size_t used=strlen(stopRaw);snprintf(stopRaw+used,sizeof(stopRaw)-used," / status %s",raw);
   io.teardown();
   if(releaseOk&&command!=Reply::Accepted){
    finish(command==Reply::NoResponse||command==Reply::PendingTimeout?State::NoResponse:State::Failed,
     "Pump request did not receive a valid reply. Off and stopped feedback replied.");
    return;
   }
   if(releaseOk)finish(State::Stopped,"Factory pump Off acknowledged; ECU reports stopped. Verify the physical output is off. This does not prove pump or brake health.");
   else {cleanup=releaseReply==Reply::Accepted?Reply::Invalid:releaseReply;state=State::StopUnconfirmed;say("Pump Off replied, but stopped feedback is unconfirmed. Keep clear; retry return or confirm the pump is physically stopped.");}
   return;
  }
  if(state==State::Starting&&phase>=1&&phase<=5){
   uint8_t b[256];size_t n=0;
   if(phase<=3){
    const uint8_t *q=phase==1?abs_off::kStatus:phase==2?abs_off::kWheels:abs_off::kEngine;
    command=send(q,3,b,n,now);
    bool valid=command==Reply::Accepted&&n>=3&&b[0]==0x6A&&b[1]==q[2]&&b[2]==0;
    if(phase==1)valid=valid&&n>=7&&b[6]==0;
    if(phase==2){valid=valid&&n>=11;for(size_t i=3;valid&&i<=9;i+=2)valid=((uint16_t)b[i]|((uint16_t)b[i+1]<<8))<=38;}
    if(phase==3)valid=valid&&n>=5&&b[3]==0&&b[4]==0;
    if(!valid){finish(command==Reply::NoResponse?State::NoResponse:State::Failed,"Fresh ABS prerequisites failed: stopped pump, stationary wheels and zero engine speed are required. No program or output was sent.");return;}
    uint32_t at=io.afterRequest(now);if(phase==1)absBeforeAt=at;else if(phase==2)absWheelsAt=at;else absEngineAt=at;
    phase++;return;
   }
   if(now-absBeforeAt>7000||now-absWheelsAt>5000||now-absEngineAt>3000){
    if(pending){say("ABS prerequisite readings expired. Returning control without enabling an output.");stop(job);}
    else finish(State::Failed,"ABS prerequisite readings expired. No program or output was sent.");
    return;
   }
   if(phase==4){
    if(!io.persist(id)){finish(State::Failed,"Could not save pending ABS state. No program or output was sent.");return;}
    pending=true;command=send(abs_off::kDownload,sizeof(abs_off::kDownload),now);
    if(command!=Reply::Accepted){say("ABS program was not acknowledged. Returning control without sending Start.");stop(job);return;}
    phase=5;return;
   }
   const uint8_t *q=id==52?operator_abs::indicatorOn:abs_pulse::kOn;
   command=send(q,13,now);commandSent=true;snprintf(startRaw,sizeof(startRaw),"%s",raw);
   if(command!=Reply::Accepted){say("ABS Start is unconfirmed or rejected. Sending source Off without retrying Start.");stop(job);return;}
   phase=6;state=State::Running;deadline=io.afterRequest(now)+2000;
   say(id==52?"Indicator command acknowledged. Watch the lamp; source Off follows automatically.":"Pump command acknowledged. Listen from a safe position; source Off follows automatically. Actual pulse duration is not measured.");return;
  }
 }
 void tickTransmissionSolenoids(uint32_t now){
  using namespace operator_tcm;
  if(!io.tcmOutputSessionCurrent()){
   finish(State::Failed,"Transmission session changed. No solenoid command sent. Return to Park.");return;
  }
  if((int32_t)(now-pollAt)<0)return;
  if(phase>=1&&phase<=4){
   const uint8_t i=phase-1;
   uint8_t b[256];size_t n=0;command=send(request[i],sizeof(request[i]),b,n,now);
   if(command!=Reply::Accepted||!precheck(i,b,n)){
    finish(command==Reply::NoResponse?State::NoResponse:State::Failed,
     i==0?"Engine-off check failed. Return to Park.":
     i==1?"Selector must read D. Return to Park.":
     i==2?"Transmission fault check failed. Return to Park.":
          "Stationary wheel-speed check failed. Return to Park.");return;
   }
   const uint32_t at=io.afterRequest(now);
   if(i==0)tcmFirstAt=at;
   if(i==3)tcmLastAt=at;
   phase++;pollAt=at+500;return;
  }
  if(phase!=5)return;
  if(now-tcmLastAt>1300||now-tcmFirstAt>6500){
   finish(State::Failed,"Stationary check expired. No solenoid command sent. Return to Park.");return;
  }
  // The factory sequence is one-shot. Never repeat it or substitute incline learning.
  command=send(pulse,sizeof(pulse),now);commandSent=true;
  snprintf(startRaw,sizeof(startRaw),"%s",raw);
  if(command==Reply::Accepted)finish(State::Stopped,"Solenoid request acknowledged. Return to Park.");
  else finish(command==Reply::Rejected?State::Failed:State::NoResponse,
              "Solenoid response not confirmed. Return to Park. No repeat command was sent.");
 }
 void tick(uint32_t now){
  if(!owned)return;
  if(active()&&state!=State::Stopping&&(int32_t)(now-deadline)>=0){stop(job);return;}
  if(id==operator_tcm::id){
   if(state==State::Starting&&phase>0){tickTransmissionSolenoids(now);return;}
   if(state==State::Stopping){ // A stale marker cannot authorize an ECU write for a one-shot test.
    state=State::StopUnconfirmed;say("No command replayed. Return to Park and confirm normal operation.");return;
   }
  }
  if(operator_abs::guide(id)){
   if(state==State::Stopping||(state==State::Starting&&phase>0)){tickAbs(now);return;}
   if(state==State::Running)return; // No repeated Start or generic keepalive.
  }
  if(id==operator_hbm::id&&(state==State::Stopping||(state==State::Starting&&phase>0)||state==State::Running)){
   tickHeaterFan(now);return;
  }
  if(operator_engine_output::guide(id)&&(state==State::Stopping||(state==State::Starting&&phase==1)||state==State::Running)){
   tickEngineOutput(now);return;
  }
  if(id==operator_tempmatik::id&&(state==State::Stopping||(state==State::Starting&&phase==1)||state==State::Running)){
   tickTempmatik(now);return;
  }
  if(state==State::Stopping){
   if(stopPhase==0){stopPhase=1;if(!io.connect(id)){state=State::StopUnconfirmed;cleanup=Reply::NoResponse;say("Cleanup connection failed. Stop is unconfirmed. Retry Stop and verify the physical output.");}return;}
   if(stopPhase==1){
    const uint8_t h[]={0x30,0x10,0x07,0xFF,0x00},c[]={0x32,0x23,0x01},s[]={0x2F,0x00,0x04,0x00};
    cleanup=hvac()?send(h,sizeof(h),now):cluster()?send(c,sizeof(c),now):send(s,sizeof(s),now);
    snprintf(stopRaw,sizeof(stopRaw),"%s",raw);offReply=cleanup;offOk=cleanup==Reply::Accepted;stopPhase=2;
    if(hvac())return;
   }
   if(hvac()&&stopPhase==2){const uint8_t release[]={0x30,0x10,0x00};Reply r=send(release,sizeof(release),now);releaseReply=r;releaseOk=r==Reply::Accepted;cleanup=releaseOk&&!offOk?offReply:r;stopPhase=3;
    // Keep the OFF reply as well as the separate release reply.
    size_t used=strlen(stopRaw);snprintf(stopRaw+used,sizeof(stopRaw)-used," / release %s",raw);
   } else if(!hvac())releaseOk=true;
   if(offOk&&releaseOk)finish(State::Stopped,"Stop / cleanup acknowledged. Check that normal physical operation is restored. An ACK does not prove it.");
   else {state=State::StopUnconfirmed;say("Stop is unconfirmed. Retry Stop. If the output is physically normal, use the explicit recovery confirmation; it does not claim a Stop reply.");}return;
  }
  if(state==State::StopUnconfirmed)return; // No hidden cleanup/start retry.
  if(state==State::Starting&&phase==0){
   if(!io.connect(id)){command=Reply::NoResponse;finish(State::NoResponse,"Module did not connect. No output was sent. Check fitted module, ignition, wiring and the module connection log.");return;}
   phase=1;return;
  }
  if((id==28||id==29)&&(phase==1||state==State::Running||state==State::Ready)&&(int32_t)(now-pollAt)>=0){
   const uint8_t q[]={0x2A,0x01,0x01};uint8_t b[256];size_t n=0;Reply r=send(q,sizeof(q),b,n,now);pollAt=now+1000;
   fresh=r==Reply::Accepted&&n>=6&&b[0]==0x6A&&b[1]==0x01;
   if(fresh){memcpy(sample,b+2,4);sampledAt=now;hasSample=true;}
   if(phase==1){command=r;commandSent=true;snprintf(startRaw,sizeof(startRaw),"%s",raw);
    if(!fresh){finish(r==Reply::NoResponse?State::NoResponse:State::Failed,"No complete fresh shifter reply. Output was not enabled; no valid read result is available.");return;}
    phase=3;state=id==28?State::Ready:State::Running;say(id==28?"Fresh baseline read. Next: Turn lamps ON, or Stop / Back without enabling them.":"Read only. Values update for 30 seconds; Stop / Back ends the read. Raw selector is shown without guessing a gear.");
   } else if(!fresh)say("Read failed. Previous values are STALE, not a fresh or no-fault result.");
   else say("Fresh shifter reply. Compare the readout with the physical controls; leave the selector in Park.");
   return;
  }
  if(state==State::Starting&&(phase==1||phase==2)){
   if(!pending){if(!io.persist(id)){finish(State::Failed,"Could not save pending output state. No output was sent.");return;}pending=true;}
   // Six fixed ATC start packets, each with its source-backed command mask.
   static constexpr uint8_t atcMasks[]={0x02,0x04,0x08,0x10,0x20,0x40};
   const uint8_t buzzer[]={0x31,0x23,0x01,0x00,0x00,0x00,0x00,0x00};
   const uint8_t pointer[]={0x31,0x23,0x02},lamps[]={0x31,0x23,0x06},lcd0[]={0x31,0x23,0x03,0x00},lcd1[]={0x31,0x23,0x03,0x01},reverse[]={0x2F,0x00,0x04,0x01};
   if(hvac()){
    const uint8_t q[]={0x30,0x10,0x07,0xFF,atcMasks[id-1]};
    command=send(q,sizeof(q),now);
   }else if(id==9)command=send(buzzer,sizeof(buzzer),now);
   else if(id==10)command=send(pointer,sizeof(pointer),now);
   else if(id==11)command=send(lamps,sizeof(lamps),now);
   else if(id==12)command=phase==1?send(lcd0,sizeof(lcd0),now):send(lcd1,sizeof(lcd1),now);
   else if(id==28)command=send(reverse,sizeof(reverse),now);
   else {stop(job);return;}
   commandSent=true;snprintf(startRaw,sizeof(startRaw),"%s",raw);
   if(command!=Reply::Accepted){say(command==Reply::NoResponse?"Start has no reply; it may have reached the module. Cleaning up without resending Start.":"Start failed or was rejected. Cleaning up without resending Start.");stop(job);return;}
   bool firstLcd=id==12&&phase==1;phase=3;state=firstLcd?State::Ready:State::Running;
   // Preserve the tested short-pulse policy; charge the fan interval from ACK.
   deadline=id==6?io.afterRequest(now)+5000:now+(hvac()&&id!=3?2000:20000);
   say(firstLcd?"First LCD pattern accepted. Next: Second pattern, or Stop Test.":"Command acknowledged. Observe the output; acknowledgment is not a physical Pass. Stop when finished.");return;
  }
  if(now-trafficAt>=1500){io.keepalive();trafficAt=now;}
 }
};
}
