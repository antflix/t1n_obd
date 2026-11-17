#ifdef T1N_ABS_OFF_QUALIFICATION
// Experimental profiles only. Default is OFF-only; pump pulse requires a
// separate explicit build flag. GET/page load never changes diagnostics.
#ifdef T1N_ABS_PULSE_QUALIFICATION
static constexpr uint8_t absQualificationRecordCount=abs_pulse::Count;
#define ABS_QUAL_HAS_ON "true"
#define ABS_QUAL_PATH "/api/abs/pulse-qualification"
#define ABS_QUAL_PAGE "/abs-pulse-qualification"
#define ABS_QUAL_CANCEL "Stop"
#define ABS_QUAL_STOP_PATH "/stop"
#define ABS_QUAL_TITLE "ABS pump test"
#define ABS_QUAL_DESCRIPTION "Start sends the pump-ON request. Stop sends OFF. The scanner also requests OFF automatically after two seconds. The ECU may stop the output sooner. Observe the test light or pump; disconnect its supply if physical stop is unconfirmed."
#define ABS_QUAL_BUTTON "Start"
#define ABS_QUAL_CONFIRM "parked-key-on-engine-off-one-pump-pulse"
#else
static constexpr uint8_t absQualificationRecordCount=abs_off::Count;
#define ABS_QUAL_HAS_ON "false"
#define ABS_QUAL_PATH "/api/abs/off-qualification"
#define ABS_QUAL_PAGE "/abs-off-qualification"
#define ABS_QUAL_CANCEL "Cancel collection"
#define ABS_QUAL_STOP_PATH "/cancel"
#define ABS_QUAL_TITLE "ABS OFF-only qualification"
#define ABS_QUAL_DESCRIPTION "Records the factory routine replies. This profile has no pump-ON command."
#define ABS_QUAL_BUTTON "Collect OFF-only replies"
#define ABS_QUAL_CONFIRM "parked-key-on-engine-off"
#endif
bool absQualificationAvailable();
enum AbsQualificationState { AQ_IDLE, AQ_RUNNING, AQ_DONE, AQ_FAILED, AQ_ATTENTION };
struct AbsQualification {
  AbsQualificationState state=AQ_IDLE;
  uint8_t index=0;
  uint32_t startedMs=0,onTxAtMs=0,offTxAtMs=0;
  bool cancel=false,pulseHolding=false,stopRequested=false;
  char message[160]="No qualification has run",part[32]={};
  uint32_t finishedAt[absQualificationRecordCount]={};
  abs_off::Record records[absQualificationRecordCount];
};
// Allocated once in the experimental profile; do not consume scarce static DRAM.
static AbsQualification* absQualification=nullptr;
static const uint8_t absQualificationPlan[]={abs_off::Before,abs_off::Wheels,abs_off::Engine,
                                           abs_off::Download,abs_off::Off,abs_off::After};
bool absQualificationOwnsUart(){return absQualification&&(absQualification->state==AQ_RUNNING||absQualification->state==AQ_ATTENTION);}
bool absQualificationHolding(){return absQualification&&absQualification->pulseHolding;}
bool absQualificationNeedsPriority(){
#ifdef T1N_ABS_PULSE_QUALIFICATION
  return absQualification&&(absQualification->stopRequested||(absQualification->pulseHolding&&
    (absQualification->cancel||millis()-absQualification->onTxAtMs>=abs_pulse::kOffDueMs)));
#else
  return false;
#endif
}
bool absQualificationRejectUpdate(){
  if(!absQualificationOwnsUart())return false;
  web.send(409,"application/json","{\"error\":\"ABS qualification owns diagnostics; finish or physically confirm stopped before updating\"}");
  return true;
}
void absQualificationDropSession(){
  // Do not send the configurable legacy disconnect payload to an ABS ECU.
  livePolling=false;diagnosticSession=false;cr2Connected=false;
  releaseKL();allRelaysOff();
}
void absQualificationFinish(bool okay,const char*message,bool attention=false){
  snprintf(absQualification->message,sizeof(absQualification->message),"%s",message);
  absQualification->state=attention?AQ_ATTENTION:okay?AQ_DONE:AQ_FAILED;
  busy=false;
  activity(String(ABS_QUAL_TITLE)+": "+message);
  if(attention){setStatus("ABS QUALIFICATION - STOP UNCONFIRMED");return;}
  absQualificationDropSession();
  monOwnSession=false;monTarget=MOD_ENGINE;monRetryMs=millis();
  setStatus("ABS qualification ended - automatic monitoring resumes");
}
const char* absQualificationStepName(uint8_t step){
#ifdef T1N_ABS_PULSE_QUALIFICATION
  if(step==abs_pulse::On)return "pump ON";
  if(step==abs_pulse::During)return "feedback during pulse";
#endif
  return abs_off::stepName(step);
}
const uint8_t* absQualificationRequest(uint8_t step,size_t&size){
#ifdef T1N_ABS_PULSE_QUALIFICATION
  if(step==abs_pulse::On){size=sizeof(abs_pulse::kOn);return abs_pulse::kOn;}
  if(step==abs_pulse::During)return abs_off::request(abs_off::Before,size);
#endif
  return abs_off::request(step,size);
}
void absQualificationExchange(uint8_t step){
  abs_off::Record &record=absQualification->records[step];record=abs_off::Record{};
  uint8_t parseStep=step;
#ifdef T1N_ABS_PULSE_QUALIFICATION
  if(step==abs_pulse::On)parseStep=abs_off::Off;
  if(step==abs_pulse::During)parseStep=abs_off::Before;
#endif
  uint8_t tx[117];size_t size=abs_off::frame(parseStep,tx,sizeof(tx));
#ifdef T1N_ABS_PULSE_QUALIFICATION
  if(step==abs_pulse::On&&size){
    memcpy(tx+4,abs_pulse::kOn,sizeof(abs_pulse::kOn));
    uint8_t sum=0;for(size_t i=0;i<size-1;i++)sum=(uint8_t)(sum+tx[i]);tx[size-1]=sum;
  }
#endif
  if(!size||activeModule!=MOD_ABS||!diagnosticSession||!absKm20||cfg.testerAddr!=0xf3){
    record.outcome=abs_off::Unexpected;return;
  }
  busy=true;
  const uint32_t started=millis();
  waitP3Ready();uartOn();flushRx();record.attempted=true;
  // Keep allocations and UART0 debug output out of the TX-to-RX window.
  const uint32_t txStart=micros();
#ifdef T1N_ABS_PULSE_QUALIFICATION
  if(step==abs_pulse::On)absQualification->onTxAtMs=millis();
  if(step==abs_off::Off)absQualification->offTxAtMs=millis();
#endif
  for(size_t i=0;i<size;i++){
    if(i)waitUntilUs(txStart+i*cfg.byteSpacingUs);
    KL.write(tx[i]);KL.flush();
  }
  const uint32_t rxStart=millis();
  bool finished=false;
  while(millis()-rxStart<abs_off::kReplyTimeoutMs&&!finished){
    while(KL.available()&&!finished){
      finished=abs_off::append(record,parseStep,(uint8_t)KL.read());
      if(millis()-rxStart>=abs_off::kReplyTimeoutMs)break;
    }
    if(!finished)delay(1);
  }
  abs_off::expire(record);record.elapsedMs=millis()-started;
  absQualification->finishedAt[step]=millis();
  #ifdef T1N_ABS_PULSE_QUALIFICATION
  if(step!=abs_pulse::On&&step!=abs_pulse::During&&step!=abs_off::Off)
#endif
  {lastTxHex=bytesHex(tx,size);lastRxHex=bytesHex(record.raw,record.length);}
  if(record.outcome==abs_off::Observed){lastGoodTrafficMs=millis();keepaliveMisses=0;}
  p3ReadyAtMs=millis()+cfg.p3MinMs;
  busy=false;
}
#ifdef T1N_ABS_PULSE_QUALIFICATION
bool absQualificationRoutineAcknowledged(const abs_off::Record&r){
  return r.outcome==abs_off::Observed&&r.size==3&&r.payload[0]==0x73&&r.payload[1]==0x23&&r.payload[2]==0;
}
void absQualificationEndPulse(){
  bool manual=absQualification->cancel||absQualification->stopRequested;
  absQualification->pulseHolding=false;absQualification->stopRequested=false;
  // ON is never retried. Stop always sends the same verified OFF request.
  absQualificationExchange(abs_off::Off);
  if(absQualification->records[abs_off::Off].outcome==abs_off::PendingTimeout){
    absQualificationFinish(false,"OFF remained pending; stop unconfirmed. Physically verify the pump is stopped",true);return;
  }
  absQualificationExchange(abs_off::After);
  if(abs_off::feedback(absQualification->records[abs_off::After])!=0){
    absQualificationFinish(false,"Stopped feedback missing. Physically stop/verify the pump",true);return;
  }
  bool okay=absQualificationRoutineAcknowledged(absQualification->records[abs_pulse::On])&&
    absQualificationRoutineAcknowledged(absQualification->records[abs_off::Off]);
  absQualificationFinish(okay,okay?(manual?"Stop acknowledged; ECU reports stopped. Verify the test light/pump is off":
    "Automatic OFF acknowledged; ECU reports stopped. Verify the test light/pump is off"):
    "ECU reports stopped, but a command reply was not recognized. No ON retry was sent");
}
void absQualificationPulse(){
  absQualificationExchange(abs_pulse::On);
  if(!absQualificationRoutineAcknowledged(absQualification->records[abs_pulse::On])){
    absQualificationEndPulse();return;
  }
  absQualification->pulseHolding=true;
  snprintf(absQualification->message,sizeof(absQualification->message),
    "Start acknowledged. Watch the test light; press Stop. Automatic OFF requested after two seconds");
}
void absQualificationStop(){
  if(!absQualificationAvailable())return;
  if(absQualification->state==AQ_RUNNING){absQualification->cancel=true;}
  else if(absQualification->state==AQ_ATTENTION){absQualification->stopRequested=true;}
  else{web.send(200,"application/json","{\"queued\":false,\"message\":\"No active pump test\"}");return;}
  web.send(202,"application/json","{\"queued\":true,\"message\":\"Stop requested\"}");
}
#endif
void absQualificationTick(){
  if(!absQualification)return;
#ifdef T1N_ABS_PULSE_QUALIFICATION
  if(absQualification->stopRequested){absQualificationEndPulse();return;}
  if(absQualification->pulseHolding){
    if(absQualificationNeedsPriority()){absQualificationEndPulse();return;}
    uint32_t budget=abs_off::kReplyTimeoutMs+2*cfg.p3MinMs+(7*cfg.byteSpacingUs+999)/1000+12;
    if(!absQualification->records[abs_pulse::During].attempted&&
       millis()-absQualification->onTxAtMs+budget<abs_pulse::kOffDueMs){
      absQualificationExchange(abs_pulse::During);
    }
    return;
  }
#endif
  if(absQualification->state!=AQ_RUNNING)return;
  if(millis()-absQualification->startedMs>20000){
    bool offSent=absQualification->records[abs_off::Off].attempted;
    absQualificationFinish(false,"Qualification exceeded its 20-second limit",offSent);return;
  }
  if(absQualification->cancel&&absQualification->index<=4){
    absQualificationFinish(false,"Qualification cancelled before any further request");return;
  }
  if(absQualification->index==0&&!diagnosticSession){
    absQualificationDropSession();
    if(!connectModule(MOD_ABS)){
      absQualificationFinish(false,"ABS connection failed; no routine sent");return;
    }
    livePolling=false;
    snprintf(absQualification->part,sizeof(absQualification->part),"%s",absPartId.c_str());
    if(!absKm20){absQualificationFinish(false,"ABS is not the independently identified KM20 variant");return;}
  }
  if(activeModule!=MOD_ABS||!diagnosticSession||!absKm20){
    absQualificationFinish(false,"ABS session unavailable",absQualification->index>4);return;
  }
  uint8_t step=absQualificationPlan[absQualification->index];
  if(step==abs_off::Off&&(millis()-absQualification->finishedAt[abs_off::Engine]>3000||
                        millis()-absQualification->finishedAt[abs_off::Wheels]>5000)){
    absQualificationFinish(false,"Stationary/engine-off evidence expired; no further command sent");return;
  }
  #ifdef T1N_ABS_PULSE_QUALIFICATION
  if(step==abs_off::Off){absQualificationPulse();return;}
#endif
  absQualificationExchange(step);
  const abs_off::Record&r=absQualification->records[step];
  if(step==abs_off::Before&&abs_off::feedback(r)!=0){
    absQualificationFinish(false,"Initial pump feedback is not confirmed stopped; routine not sent");return;
  }
  if(step==abs_off::Wheels&&!abs_off::stationary(r)){
    absQualificationFinish(false,"Fresh stationary wheel readings are required; routine not sent");return;
  }
  if(step==abs_off::Engine&&!abs_off::engineStopped(r)){
    absQualificationFinish(false,"Fresh zero engine RPM from ABS is required; routine not sent");return;
  }
  if(step==abs_off::Download&&r.outcome!=abs_off::Observed){
    absQualificationFinish(false,"Routine download not acknowledged; OFF not sent");return;
  }
  if(step==abs_off::Off&&r.outcome==abs_off::PendingTimeout){
    absQualificationFinish(false,"OFF reply remained pending; no further request sent. Stop unconfirmed",true);return;
  }
  if(step==abs_off::After){
    if(abs_off::feedback(r)!=0){
      absQualificationFinish(false,"Fresh stopped feedback not confirmed after OFF. Physically verify the pump is stopped",true);return;
    }
    bool observed=absQualification->records[abs_off::Off].outcome==abs_off::Observed;
    absQualificationFinish(observed,observed?"OFF reply captured; ECU reports stopped. No ON command was sent":
      "ECU reports stopped, but OFF reply was not recognized; raw evidence retained");return;
  }
  absQualification->index++;
}
void absQualificationSink(const char*data,size_t size,void*){web.sendContent(data,size);}
void absQualificationHex(BoundedJson&out,const uint8_t*data,size_t size){
  static const char digits[]="0123456789ABCDEF";
  out.character('"');
  for(size_t i=0;i<size;i++){
    if(i)out.character(' ');out.character(digits[data[i]>>4]);out.character(digits[data[i]&15]);
  }
  out.character('"');
}
bool absQualificationAvailable(){
  if(absQualification)return true;
  web.send(503,"application/json","{\"error\":\"OFF-only capture buffer unavailable; no qualification started\"}");
  return false;
}
void absQualificationStatus(){
  if(!absQualificationAvailable())return;
  static const char*states[]={"idle","collecting","captured","failed","stop unconfirmed"};
  web.sendHeader("Cache-Control","no-store");web.setContentLength(CONTENT_LENGTH_UNKNOWN);
  web.send(200,"application/json","");BoundedJson out(absQualificationSink);
  out.raw("{\"firmware\":");out.string(FIRMWARE_VERSION);
  out.raw(",\"state\":");out.string(states[absQualification->state]);
  out.raw(",\"ownsUart\":");out.raw(absQualificationOwnsUart()?"true":"false");
  out.raw(",\"hasOnCommand\":" ABS_QUAL_HAS_ON ",\"message\":");out.string(absQualification->message);
  out.raw(",\"part\":");out.string(absQualification->part);
  out.raw(",\"startedUptimeMs\":");out.integer(absQualification->startedMs);
  out.raw(",\"onRequestOutstanding\":");out.raw(absQualificationHolding()?"true":"false");
  out.raw(",\"onTxAtUptimeMs\":");out.integer(absQualification->onTxAtMs);
  out.raw(",\"offTxAtUptimeMs\":");out.integer(absQualification->offTxAtMs);
  out.raw(",\"records\":[");
  for(uint8_t i=0;i<absQualificationRecordCount;i++){
    if(i)out.raw(",");const auto&r=absQualification->records[i];
    size_t size=0;const uint8_t*q=absQualificationRequest(i,size);
    out.raw("{\"step\":");out.string(absQualificationStepName(i));
    out.raw(",\"outcome\":");out.string(abs_off::outcomeName(r.outcome));
    out.raw(",\"attempted\":");out.raw(r.attempted?"true":"false");
    out.raw(",\"request\":");absQualificationHex(out,q,size);
    out.raw(",\"rawRx\":");absQualificationHex(out,r.raw,r.length);
    out.raw(",\"payload\":");absQualificationHex(out,r.payload,r.size);
    out.raw(",\"pendingReplies\":");out.integer(r.pending);
    out.raw(",\"nrc\":");if(r.outcome==abs_off::Rejected)out.integer(r.nrc);else out.raw("null");
    out.raw(",\"elapsedMs\":");out.integer(r.elapsedMs);
    out.raw(",\"observedAtUptimeMs\":");out.integer(absQualification->finishedAt[i]);out.raw("}");
  }
  out.raw("]}");out.flush();web.sendContent("");
}
void absQualificationStart(){
  if(!absQualificationAvailable())return;
  if(web.arg("confirm")!=ABS_QUAL_CONFIRM){
    web.send(400,"application/json","{\"error\":\"Confirm parked, ignition ON, engine stopped and OBD connected\"}");return;
  }
  if(absQualificationOwnsUart()||busy||dtcScan.pending||hzrFanOverrideActive){
    web.send(409,"application/json","{\"error\":\"Diagnostics busy; qualification not started\"}");return;
  }
  if(cfg.baud!=10400||cfg.testerAddr!=0xf3||cfg.p3MinMs>250||cfg.byteSpacingUs<5000||cfg.byteSpacingUs>10000){
    web.send(409,"application/json","{\"error\":\"Transport settings differ from the qualified ABS setup\"}");return;
  }
  *absQualification=AbsQualification{};
  absQualification->state=AQ_RUNNING;absQualification->startedMs=millis();
  snprintf(absQualification->message,sizeof(absQualification->message),"Connecting ABS; autonomous engine visits temporarily paused");
  monOwnSession=false;absQualificationDropSession();
  web.send(202,"application/json","{\"queued\":true,\"hasOnCommand\":" ABS_QUAL_HAS_ON "}");
}
void absQualificationPage(){
  web.sendHeader("Cache-Control","no-store");
  web.send_P(200,"text/html; charset=utf-8",R"QUAL(<!doctype html><meta name="viewport" content="width=device-width,initial-scale=1"><title>)QUAL" ABS_QUAL_TITLE R"QUAL(</title><link rel="stylesheet" href="/t1n-ui.css">
<style>body{font:17px system-ui;background:#0b1420;color:#e5edf7;max-width:850px;margin:auto;padding:20px}button,label{font:inherit;display:block;padding:14px;margin:10px 0}button{min-height:48px}pre{white-space:pre-wrap;overflow-wrap:anywhere}input{width:22px;height:22px}#release{border:2px solid #e55353;padding:14px}#start,#cancel{display:inline-block;min-width:125px}#cancel{background:#a52635;color:white;border:1px solid #e55353}</style>
<a href="/">Back to scanner</a><h1>)QUAL" ABS_QUAL_TITLE R"QUAL(</h1><p>)QUAL" ABS_QUAL_DESCRIPTION R"QUAL( It temporarily pauses autonomous diagnostic visits while it owns the single UART. Opening this page does not start anything.</p>
<label><input id="parked" type="checkbox"> I authorize the operation described above: van parked, ignition ON, engine stopped, OBD connected, and I can observe the pump.</label><button id="start"> )QUAL" ABS_QUAL_BUTTON R"QUAL(</button><button id="cancel"> )QUAL" ABS_QUAL_CANCEL R"QUAL(</button><p id="summary" role="status">Reading status…</p>
<section id="release" hidden><p>Stop is unconfirmed. Physically verify the pump is stopped. Ignition or a browser reset alone is not proof that the motor stopped.</p><label><input id="stopped" type="checkbox"> Ignition is OFF and I have physically verified the pump is stopped.</label><button id="end">End qualification and resume monitoring</button></section>
<button id="download">Download collected JSON</button><details><summary>Raw collected evidence</summary><pre id="evidence"></pre></details>
<script>
const $=id=>document.getElementById(id);let evidence=null,inFlight=false,action=false,stopPosting=false,generation=0;
async function read(){if(inFlight||action||stopPosting)return;inFlight=true;const token=generation;try{const r=await fetch(')QUAL" ABS_QUAL_PATH R"QUAL(',{cache:'no-store'});if(!r.ok)throw Error('HTTP '+r.status);const fresh=await r.json();if(token!==generation)return;evidence=fresh;$('summary').textContent=evidence.state+': '+evidence.message;$('evidence').textContent=JSON.stringify(evidence,null,2);$('release').hidden=evidence.state!=='stop unconfirmed';$('start').disabled=evidence.ownsUart;$('cancel').disabled=evidence.state!=='collecting'&&evidence.state!=='stop unconfirmed';}catch(e){$('summary').textContent='Scanner request failed: '+e.message;}finally{inFlight=false;}}
async function post(path,body,stop=false){if((action&&!stop)||(stop&&stopPosting))return;const token=++generation;action=true;if(stop){stopPosting=true;$('cancel').disabled=true;}$('start').disabled=true;if(!stop)$('cancel').disabled=false;$('summary').textContent=stop?'Sending Stop…':'Starting—checking ABS…';try{const r=await fetch(path,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});if(!r.ok)throw Error(await r.text());if(token===generation)$('summary').textContent=stop?'Stop requested; checking feedback…':'Start requested; checking ABS…';}catch(e){if(token===generation)$('summary').textContent=e.message;}finally{if(stop)stopPosting=false;action=false;setTimeout(read,500);}}
$('start').onclick=()=>{if(!$('parked').checked){$('summary').textContent='Confirm the parked conditions first.';return;}$('parked').checked=false;post(')QUAL" ABS_QUAL_PATH R"QUAL(','confirm=)QUAL" ABS_QUAL_CONFIRM R"QUAL(');};
$('cancel').onclick=()=>post(')QUAL" ABS_QUAL_PATH ABS_QUAL_STOP_PATH R"QUAL(','',true);$('end').onclick=()=>{if(!$('stopped').checked){$('summary').textContent='Physical stopped confirmation is required.';return;}post(')QUAL" ABS_QUAL_PATH R"QUAL(/release','confirm=ignition-off-pump-stopped');};
$('download').onclick=()=>{if(!evidence)return;const u=URL.createObjectURL(new Blob([JSON.stringify(evidence,null,2)],{type:'application/json'})),a=document.createElement('a');a.href=u;a.download='abs-off-qualification.json';a.click();setTimeout(()=>URL.revokeObjectURL(u),1000);};read();setInterval(()=>{if(evidence?.ownsUart)read();},500);setInterval(read,2000);
</script>)QUAL");
}
void absQualificationRoutes(){
  if(!absQualification)absQualification=new(std::nothrow) AbsQualification;
#ifdef T1N_ABS_PULSE_QUALIFICATION
  // Standard WebServer middleware: defer large/SD responses during the brief ON window.
  web.addMiddleware([](WebServer&server,Middleware::Callback next){
    if(absQualificationNeedsPriority())absQualificationTick();
    if(absQualificationHolding()&&server.uri()!=ABS_QUAL_PATH&&server.uri()!=ABS_QUAL_PATH "/stop"&&server.uri()!=ABS_QUAL_PATH "/cancel"){
      server.send(409,"application/json","{\"error\":\"Pump test active; press Stop or wait for automatic OFF\"}");return true;
    }
    return next();
  });
  web.on(ABS_QUAL_PATH "/stop",HTTP_POST,absQualificationStop);
#endif
  web.on(ABS_QUAL_PAGE,HTTP_GET,absQualificationPage);
  web.on(ABS_QUAL_PATH,HTTP_GET,absQualificationStatus);
  web.on(ABS_QUAL_PATH,HTTP_POST,absQualificationStart);
  web.on(ABS_QUAL_PATH "/cancel",HTTP_POST,[]{
    if(!absQualificationAvailable())return;
    if(absQualification->state==AQ_ATTENTION){web.send(409,"text/plain","Physically verify stopped before releasing ownership");return;}
    absQualification->cancel=true;web.send(200,"text/plain","Cancellation requested");
  });
  web.on(ABS_QUAL_PATH "/release",HTTP_POST,[]{
    if(!absQualificationAvailable())return;
    if(absQualification->state!=AQ_ATTENTION||web.arg("confirm")!="ignition-off-pump-stopped"){
      web.send(409,"text/plain","Confirm ignition OFF and pump physically stopped");return;
    }
    absQualificationFinish(false,"Operator confirmed ignition OFF and pump physically stopped; qualification ended");
    web.send(200,"text/plain","Diagnostic ownership released");
  });
}
#endif
