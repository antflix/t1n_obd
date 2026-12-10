// Adapter to the proven scheduler / transport. No diagnostic route or pins are
// inferred from the DRB's logical module numbers.
optest::Reply operatorAbsRequest(const uint8_t *q,size_t qn,uint8_t *out,size_t &on){
 on=0;const uint8_t step=operator_abs::step(q,qn);uint8_t tx[117];
 const size_t size=operator_abs::frame(q,qn,tx,sizeof(tx));
 if(!size||step==abs_off::Count||activeModule!=MOD_ABS||!diagnosticSession||!absKm20||activeEcuAddr!=0x34||cfg.testerAddr!=0xf3)return optest::Reply::Invalid;
 abs_off::Record record;busy=true;waitP3Ready();uartOn();flushRx();
 const uint32_t txStart=micros();
 for(size_t i=0;i<size;i++){if(i)waitUntilUs(txStart+i*cfg.byteSpacingUs);KL.write(tx[i]);KL.flush();}
 const uint32_t rxStart=millis();bool finished=false;
 while(millis()-rxStart<abs_off::kReplyTimeoutMs&&!finished){
  while(KL.available()&&!finished){finished=abs_off::append(record,step,(uint8_t)KL.read());if(millis()-rxStart>=abs_off::kReplyTimeoutMs)break;}
  if(!finished)delay(1);
 }
 abs_off::expire(record);p3ReadyAtMs=millis()+cfg.p3MinMs;busy=false;
 lastTxHex=bytesHex(tx,size);lastRxHex=bytesHex(record.raw,record.length);
 if(record.outcome==abs_off::PendingTimeout)return optest::Reply::PendingTimeout;
 if(record.outcome==abs_off::Timeout)return optest::Reply::NoResponse;
 if(record.outcome!=abs_off::Observed&&record.outcome!=abs_off::Rejected)return optest::Reply::Invalid;
 memcpy(out,record.payload,record.size);on=record.size;
 if(record.outcome==abs_off::Rejected)return optest::Reply::Rejected;
 if(step==abs_off::Off&&(on!=3||out[0]!=0x73||out[1]!=0x23||out[2]!=0))return optest::Reply::Invalid;
 if(step==abs_off::Download&&(on!=2||out[0]!=0x7b||out[1]!=0))return optest::Reply::Invalid;
 lastGoodTrafficMs=millis();keepaliveMisses=0;
 return optest::Reply::Accepted;
}
class OperatorIO final : public optest::IO {
public:
 int absRoute=0;
 bool hbmAddressHeld=false;
 uint8_t hbmPreviousTester=0xf3;
 uint32_t hbmPreviousBaud=10400;
 bool hbmCurrent() const {
  return hbmAddressHeld&&diagnosticSession&&activeModule==MOD_HBM&&activeEcuAddr==operator_hbm::address&&
   moduleObdPin(MOD_HBM)==operator_hbm::obd&&cfg.testerAddr==operator_hbm::tester&&cfg.baud==operator_hbm::baud;
 }
 bool tempmatikRoute=false;
 int engineOutputRoute=0;
 bool engineOutputSessionCurrent(int id) override{
  return operator_engine_output::guide(id)&&engineOutputRoute==id&&diagnosticSession&&cr2Connected&&
   activeModule==MOD_ENGINE&&activeEcuAddr==moduleAddr(MOD_ENGINE);
 }
 bool available() override {
#ifdef T1N_ABS_OFF_QUALIFICATION
  if(absQualificationOwnsUart())return false;
#endif
  return !busy&&!hzrFanOverrideActive&&!dtcScan.pending;
 }
 bool connect(int id) override {
  if(operator_abs::guide(id)){
   if(hbmAddressHeld)return false;
   absRoute=id;tempmatikRoute=false;engineOutputRoute=0;
   if(cfg.testerAddr!=0xf3)return false;
   if(activeModule!=MOD_ABS||!diagnosticSession||!absKm20){
    if(diagnosticSession&&activeModule==MOD_ABS){
     diagnosticSession=false;cr2Connected=false;livePolling=false;releaseKL();allRelaysOff();
    }else if(diagnosticSession)disconnectCurrentModule();
    requestedModule=MOD_ABS;if(!connectModule(MOD_ABS))return false;
   }
   livePolling=false;return diagnosticSession&&absKm20&&activeEcuAddr==0x34;
  }
  if(absRoute)return false;
  if(id==operator_hbm::id){
   tempmatikRoute=false;engineOutputRoute=0;
   if(!hbmAddressHeld){
    if(diagnosticSession)disconnectCurrentModule();
    hbmPreviousTester=cfg.testerAddr;hbmPreviousBaud=cfg.baud;
    hbmAddressHeld=true;cfg.testerAddr=operator_hbm::tester;cfg.baud=operator_hbm::baud;
   }
   requestedModule=MOD_HBM;
   if(activeModule!=MOD_HBM||!diagnosticSession){if(!connectModule(MOD_HBM))return false;}
   livePolling=false;return hbmCurrent();
  }
  if(hbmAddressHeld)return false;
  engineOutputRoute=operator_engine_output::guide(id)?id:0;
  tempmatikRoute=id==operator_tempmatik::id;
  if(engineOutputRoute){
   if(!engineOutputSessionCurrent(id)){
    if(diagnosticSession)disconnectCurrentModule();
    requestedModule=MOD_ENGINE;if(!connectModule(MOD_ENGINE))return false;
   }
   livePolling=false;
   return engineOutputSessionCurrent(id);
  }
  const bool hvac=optest::Runner::hvacGuide(id)||tempmatikRoute,cluster=optest::Runner::clusterGuide(id);
  if(!hvac&&!cluster&&id!=28&&id!=29)return false;
  ModuleId module=hvac?MOD_HZR:cluster?MOD_KI:MOD_EWM;
  if(activeModule!=module||!diagnosticSession){if(diagnosticSession)disconnectCurrentModule();requestedModule=module;if(!connectModule(module))return false;}
  livePolling=false;return diagnosticSession&&activeModule==module&&(!tempmatikRoute||activeEcuAddr==moduleAddr(MOD_HZR));
 }
 optest::Reply request(const uint8_t *q,size_t qn,uint8_t *out,size_t &on) override {
  on=0;
  if(absRoute||activeModule==MOD_ABS){
   if(!operator_abs::allows(absRoute,q,qn))return optest::Reply::Invalid;
   return operatorAbsRequest(q,qn,out,on);
  }
  if((hbmAddressHeld||activeModule==MOD_HBM)&&(!hbmCurrent()||!operator_hbm::allowed(q,qn)))return optest::Reply::Invalid;
  if(engineOutputRoute&&(!engineOutputSessionCurrent(engineOutputRoute)||!operator_engine_output::allows(engineOutputRoute,q,qn)))return optest::Reply::Invalid;
  if(tempmatikRoute&&(!diagnosticSession||activeModule!=MOD_HZR||activeEcuAddr!=moduleAddr(MOD_HZR)||
    !operator_tempmatik::allows(q,qn)))return optest::Reply::Invalid;
  uint8_t frame[256];size_t n=0;
  busy=true;bool got=sendKwpPayload(q,qn,frame,n,1200);busy=false;
  if(!got)return optest::Reply::NoResponse;
  const uint8_t *p=nullptr;size_t pn=0;
  if(!responsePayload(frame,n,p,pn)||!pn||pn>256)return optest::Reply::Invalid;
  memcpy(out,p,pn);on=pn;
  return optest::classify(q,qn,p,pn);
 }
 bool persist(int guide) override {Preferences p;if(!p.begin("t1nopt",false))return false;bool ok=p.putUChar("pending",guide)==1;p.end();
  if(ok&&!guide){Preferences old;if(!old.begin("t1npointer",false))return false;if(old.getBool("pending",false))ok=old.putBool("pending",false)==1;old.end();}return ok;}
 void teardown() override {
  if(absRoute){
   // The source Off belongs to the runner. Never send the engine disconnect
   // command to ABS, including when a recovery lock remains.
   if(activeModule==MOD_ABS){
    diagnosticSession=false;cr2Connected=false;livePolling=false;releaseKL();allRelaysOff();
    activeModule=requestedModule=MOD_ENGINE;activeEcuAddr=moduleAddr(MOD_ENGINE);
   }
   absRoute=0;
  }else if(hbmAddressHeld){
   // Dedicated exit belongs to the runner. Never send a generic disconnect
   // or an engine keepalive to the heater, even after its exit reply is lost.
   diagnosticSession=false;cr2Connected=false;livePolling=false;releaseKL();allRelaysOff();
   cfg.testerAddr=hbmPreviousTester;cfg.baud=hbmPreviousBaud;hbmAddressHeld=false;
   activeModule=requestedModule=MOD_ENGINE;activeEcuAddr=moduleAddr(MOD_ENGINE);
  }else if((tempmatikRoute||engineOutputRoute)&&diagnosticSession)disconnectCurrentModule();
 }
 void release() override {
  livePolling=false;
  if(absRoute||hbmAddressHeld||tempmatikRoute||engineOutputRoute){teardown();tempmatikRoute=false;engineOutputRoute=0;}
  monitorStart(MOD_ENGINE);
 }
 uint32_t afterRequest(uint32_t) override{return millis();}
 void keepalive() override {if(absRoute||hbmAddressHeld||activeModule==MOD_HBM||activeModule==MOD_ABS)return;busy=true;testerPresent();busy=false;}
};
static OperatorIO operatorIO;
static optest::Runner operatorRun(operatorIO);
uint32_t operatorCurrentJob(){return operatorRun.job;}
bool operatorOwns(){return operatorRun.owns();}
void operatorBegin(){
 operatorRun.job=(esp_random()&0x3FFFFFFF)+1;
 Preferences p;int id=0;
 if(p.begin("t1nopt",true)){id=p.getUChar("pending",0);p.end();}
 // Migrate existing pointer safety marker. Never replay Start at boot.
 Preferences old;if(old.begin("t1npointer",false)){if(old.getBool("pending",false)){
  if(!id)id=10;if(operatorIO.persist(id))old.putBool("pending",false);
 }old.end();}
 if(id){uint32_t job=operatorRun.job;operatorRun.restore(id);operatorRun.job=job;}
}
String operatorStatusJson(){
 const auto &r=operatorRun;String j;j.reserve(1500);
 j="{\"id\":"+String(r.id)+",\"job\":"+String(r.job)+",\"state\":\""+optest::name(r.state)+"\",\"pending\":"+(r.owns()?"true":"false");
 j+=",\"active\":"+String(r.active()?"true":"false")+",\"message\":\""+jsonEscape(r.message)+"\",\"command\":\""+(r.commandSent?optest::name(r.command):"not sent")+"\",\"cleanup\":\""+(r.stopAttempted?optest::name(r.cleanup):"not attempted")+"\",\"observation\":"+String(r.observation);
 j+=",\"startReply\":\""+jsonEscape(r.startRaw)+"\",\"stopReply\":\""+jsonEscape(r.stopRaw)+"\",\"fresh\":"+(r.fresh&&millis()-r.sampledAt<=3000?"true":"false");
 j+=",\"hasSample\":"+String(r.hasSample?"true":"false");
 if(r.hasSample){j+=",\"sample\":{\"selectorRaw\":"+String(r.sample[0])+",\"supplyV\":"+String(r.sample[1]*0.0692f,2)+",\"actualLamp\":"+((r.sample[2]&2)?"true":"false")+",\"guidedLampCommand\":"+((r.sample[2]&0x20)?"true":"false")+",\"plus\":"+((r.sample[2]&4)?"true":"false")+",\"minus\":"+((r.sample[2]&8)?"true":"false")+"}";}
 return j+"}";
}
void operatorSendStatus(int code=200){web.sendHeader("Cache-Control","no-store");web.send(code,"application/json",operatorStatusJson());}
bool operatorAction(const String &action,int id,uint32_t job,bool confirmed,int observation){
 if(action=="start"){auxStop("a guided test is starting");return operatorRun.start(id,confirmed,millis());}
 if(action=="stop"||action=="cancel")return operatorRun.stop(job);
 if(action=="next")return operatorRun.next(job,millis());
 if(action=="recover")return operatorRun.recover(job,confirmed);
 if(action=="observe")return operatorRun.observe(job,observation);
 return false;
}
void operatorRoutes(){
 web.on("/api/tests/status",HTTP_GET,[]{operatorSendStatus();});
 web.on("/api/tests/action",HTTP_POST,[]{
  const String action=web.arg("action");int id=web.arg("id").toInt();
  const OperatorGuide *g=operatorGuide(id);String error;
  if(action=="start"){
   if(!g)error="Choose a supported test.";
   else if(!g->enabled)error=g->reason;
   else if(operatorOwns())error="Stop the current test or confirm its physical recovery first.";
   else if(web.arg("confirmed")!="yes")error="Confirm the displayed setup and fitted equipment before Run.";
   else if(!operatorIO.available())error="A diagnostic request is finishing. Wait, then press Run once.";
  }
  bool ok=!error.length()&&operatorAction(action,id,web.arg("job").toInt(),web.arg("confirmed")=="yes",web.arg("observation").toInt());
  if(ok){operatorSendStatus();return;}
  if(!error.length())error="Action declined. Refresh test status; use the current job and required physical confirmation. A lamp ON step needs a fresh baseline.";
  String json=operatorStatusJson();json.remove(json.length()-1);json+=",\"error\":\""+jsonEscape(error)+"\"}";
  web.sendHeader("Cache-Control","no-store");web.send(409,"application/json",json);
 });
}
void operatorTick(){
 operatorRun.tick(millis());
 static uint32_t job=0;static optest::State state=optest::State::Idle;static int observation=0;
 if(job!=operatorRun.job||state!=operatorRun.state||observation!=operatorRun.observation){
  job=operatorRun.job;state=operatorRun.state;observation=operatorRun.observation;
  activity("Test #"+String(operatorRun.id)+" / "+optest::name(state)+" / command "+optest::name(operatorRun.command)+" / cleanup "+(operatorRun.stopAttempted?optest::name(operatorRun.cleanup):"not attempted")+" / operator observation "+String(observation));
 }
}
