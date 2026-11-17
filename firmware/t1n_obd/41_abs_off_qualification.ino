#ifdef T1N_ABS_OFF_QUALIFICATION
// Experimental research build only. Exactly one fixed OFF request is possible;
// opening the page/status endpoint never changes the diagnostic connection.
enum AbsQualificationState { AQ_IDLE, AQ_RUNNING, AQ_DONE, AQ_FAILED, AQ_ATTENTION };
struct AbsQualification {
  AbsQualificationState state=AQ_IDLE;
  uint8_t index=0;
  uint32_t startedMs=0;
  bool cancel=false;
  char message[160]="No qualification has run",part[32]={};
  uint32_t finishedAt[abs_off::Count]={};
  abs_off::Record records[abs_off::Count];
};
// Allocated once in the experimental profile; do not consume scarce static DRAM.
static AbsQualification* absQualification=nullptr;
static const uint8_t absQualificationPlan[]={abs_off::Before,abs_off::Wheels,abs_off::Engine,
                                           abs_off::Download,abs_off::Off,abs_off::After};
bool absQualificationOwnsUart(){return absQualification&&(absQualification->state==AQ_RUNNING||absQualification->state==AQ_ATTENTION);}
void absQualificationDropSession(){
  // Do not send the configurable legacy disconnect payload to an ABS ECU.
  livePolling=false;diagnosticSession=false;cr2Connected=false;
  releaseKL();allRelaysOff();
}
void absQualificationFinish(bool okay,const char*message,bool attention=false){
  snprintf(absQualification->message,sizeof(absQualification->message),"%s",message);
  absQualification->state=attention?AQ_ATTENTION:okay?AQ_DONE:AQ_FAILED;
  busy=false;
  activity(String("ABS OFF-only qualification: ")+message);
  if(attention){setStatus("ABS QUALIFICATION - STOP UNCONFIRMED");return;}
  absQualificationDropSession();
  monOwnSession=false;monTarget=MOD_ENGINE;monRetryMs=millis();
  setStatus("ABS qualification ended - automatic monitoring resumes");
}
void absQualificationExchange(uint8_t step){
  abs_off::Record &record=absQualification->records[step];record=abs_off::Record{};
  uint8_t tx[117];size_t size=abs_off::frame(step,tx,sizeof(tx));
  if(!size||activeModule!=MOD_ABS||!diagnosticSession||!absKm20||cfg.testerAddr!=0xf3){
    record.outcome=abs_off::Unexpected;return;
  }
  busy=true;
  const uint32_t started=millis();
  waitP3Ready();uartOn();flushRx();record.attempted=true;
  // Keep allocations and UART0 debug output out of the TX-to-RX window.
  const uint32_t txStart=micros();
  for(size_t i=0;i<size;i++){
    if(i)waitUntilUs(txStart+i*cfg.byteSpacingUs);
    KL.write(tx[i]);KL.flush();
  }
  const uint32_t rxStart=millis();
  bool finished=false;
  while(millis()-rxStart<abs_off::kReplyTimeoutMs&&!finished){
    while(KL.available()&&!finished){
      finished=abs_off::append(record,step,(uint8_t)KL.read());
      if(millis()-rxStart>=abs_off::kReplyTimeoutMs)break;
    }
    if(!finished)delay(1);
  }
  abs_off::expire(record);record.elapsedMs=millis()-started;
  absQualification->finishedAt[step]=millis();
  lastTxHex=bytesHex(tx,size);lastRxHex=bytesHex(record.raw,record.length);
  if(record.outcome==abs_off::Observed){lastGoodTrafficMs=millis();keepaliveMisses=0;}
  p3ReadyAtMs=millis()+cfg.p3MinMs;
  busy=false;
}
void absQualificationTick(){
  if(!absQualification||absQualification->state!=AQ_RUNNING)return;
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
    absQualificationFinish(false,"Stationary/engine-off evidence expired; OFF not sent");return;
  }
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
  out.raw(",\"hasOnCommand\":false,\"message\":");out.string(absQualification->message);
  out.raw(",\"part\":");out.string(absQualification->part);
  out.raw(",\"startedUptimeMs\":");out.integer(absQualification->startedMs);
  out.raw(",\"records\":[");
  for(uint8_t i=0;i<abs_off::Count;i++){
    if(i)out.raw(",");const auto&r=absQualification->records[i];
    size_t size=0;const uint8_t*q=abs_off::request(i,size);
    out.raw("{\"step\":");out.string(abs_off::stepName(i));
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
  if(web.arg("confirm")!="parked-key-on-engine-off"){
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
  web.send(202,"application/json","{\"queued\":true,\"hasOnCommand\":false}");
}
void absQualificationPage(){
  web.sendHeader("Cache-Control","no-store");
  web.send_P(200,"text/html; charset=utf-8",R"QUAL(<!doctype html><meta name="viewport" content="width=device-width,initial-scale=1"><title>ABS OFF-only qualification</title><link rel="stylesheet" href="/t1n-ui.css">
<style>body{font:17px system-ui;background:#0b1420;color:#e5edf7;max-width:850px;margin:auto;padding:20px}button,label{font:inherit;display:block;padding:14px;margin:10px 0}button{min-height:48px}pre{white-space:pre-wrap;overflow-wrap:anywhere}input{width:22px;height:22px}#release{border:2px solid #e55353;padding:14px}</style>
<a href="/">Back to scanner</a><h1>ABS OFF-only qualification</h1><p>This research tool records the factory routine's replies. It has no pump-ON command. It temporarily pauses autonomous diagnostic visits while it owns the single UART. Opening this page does not start anything.</p>
<label><input id="parked" type="checkbox"> I confirm the van is parked, ignition is ON, engine is stopped and OBD wiring is connected.</label><button id="start">Collect OFF-only replies</button><button id="cancel">Cancel collection</button><p id="summary" role="status">Reading status…</p>
<section id="release" hidden><p>Stop is unconfirmed. Physically verify the pump is stopped. Ignition or a browser reset alone is not proof that the motor stopped.</p><label><input id="stopped" type="checkbox"> Ignition is OFF and I have physically verified the pump is stopped.</label><button id="end">End qualification and resume monitoring</button></section>
<button id="download">Download collected JSON</button><details><summary>Raw collected evidence</summary><pre id="evidence"></pre></details>
<script>
const $=id=>document.getElementById(id);let evidence=null,inFlight=false,action=false;
async function read(){if(inFlight||action)return;inFlight=true;try{const r=await fetch('/api/abs/off-qualification',{cache:'no-store'});if(!r.ok)throw Error('HTTP '+r.status);evidence=await r.json();$('summary').textContent=evidence.state+': '+evidence.message;$('evidence').textContent=JSON.stringify(evidence,null,2);$('release').hidden=evidence.state!=='stop unconfirmed';$('start').disabled=evidence.ownsUart;$('cancel').disabled=evidence.state!=='collecting';}catch(e){$('summary').textContent='Scanner request failed: '+e.message;}finally{inFlight=false;}}
async function post(path,body){if(action)return;action=true;$('start').disabled=true;try{const r=await fetch(path,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});if(!r.ok)throw Error(await r.text());$('summary').textContent='Request accepted; collecting status…';}catch(e){$('summary').textContent=e.message;}finally{action=false;setTimeout(read,500);}}
$('start').onclick=()=>{if(!$('parked').checked){$('summary').textContent='Confirm the parked conditions first.';return;}$('parked').checked=false;post('/api/abs/off-qualification','confirm=parked-key-on-engine-off');};
$('cancel').onclick=()=>post('/api/abs/off-qualification/cancel','');$('end').onclick=()=>{if(!$('stopped').checked){$('summary').textContent='Physical stopped confirmation is required.';return;}post('/api/abs/off-qualification/release','confirm=ignition-off-pump-stopped');};
$('download').onclick=()=>{if(!evidence)return;const u=URL.createObjectURL(new Blob([JSON.stringify(evidence,null,2)],{type:'application/json'})),a=document.createElement('a');a.href=u;a.download='abs-off-qualification.json';a.click();setTimeout(()=>URL.revokeObjectURL(u),1000);};read();setInterval(read,2000);
</script>)QUAL");
}
void absQualificationRoutes(){
  if(!absQualification)absQualification=new(std::nothrow) AbsQualification;
  web.on("/abs-off-qualification",HTTP_GET,absQualificationPage);
  web.on("/api/abs/off-qualification",HTTP_GET,absQualificationStatus);
  web.on("/api/abs/off-qualification",HTTP_POST,absQualificationStart);
  web.on("/api/abs/off-qualification/cancel",HTTP_POST,[]{
    if(!absQualificationAvailable())return;
    if(absQualification->state==AQ_ATTENTION){web.send(409,"text/plain","Physically verify stopped before releasing ownership");return;}
    absQualification->cancel=true;web.send(200,"text/plain","Cancellation requested");
  });
  web.on("/api/abs/off-qualification/release",HTTP_POST,[]{
    if(!absQualificationAvailable())return;
    if(absQualification->state!=AQ_ATTENTION||web.arg("confirm")!="ignition-off-pump-stopped"){
      web.send(409,"text/plain","Confirm ignition OFF and pump physically stopped");return;
    }
    absQualificationFinish(false,"Operator confirmed ignition OFF and pump physically stopped; qualification ended");
    web.send(200,"text/plain","Diagnostic ownership released");
  });
}
#endif
