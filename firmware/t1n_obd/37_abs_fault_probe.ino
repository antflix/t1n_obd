// ABS fault-memory probe (research, read-only). The ABS (ABSBR901, KM20)
// rejects the standard fault read 18 with NRC 12. The factory DRB table
// defines its fault read as the single byte A1 (clear 14, reset 11 01; never
// sent here). On request, while stopped, the monitor visits the ABS for a few
// seconds, sends A1 and, only if that gets no positive reply, the standard
// read-only requests 13 and 17 FF 00. Every reply frame is kept as raw hex for
// decoding; nothing is interpreted, cleared or written. Main loop only.
void monitorStart(ModuleId mod);
size_t readUntilEcuFrame(uint8_t*out,size_t maxn,uint8_t*frame,size_t&fn,size_t frameMax,uint32_t timeoutMs);

struct AbsProbeStep { const char *request; String reply; bool sent=false,positive=false; uint8_t nrc=0; };
struct AbsFaultProbe {
  bool asked=false,ran=false;
  uint32_t askedMs=0,ranMs=0;
  String message="Not run";
  AbsProbeStep step[3];
};
static AbsFaultProbe absProbe;
static const uint8_t ABS_PROBE_A1[]={0xA1},ABS_PROBE_13[]={0x13},ABS_PROBE_17[]={0x17,0xFF,0x00};

// One request; then up to 400 ms more for further frames (a long code list,
// or the real answer after a 7F xx 78 "busy" reply).
static void absProbeSend(AbsProbeStep &s,const uint8_t *req,size_t n){
  uint8_t r[256];size_t rn=0;
  s.sent=true;
  const bool ok=sendKwpPayload(req,n,r,rn,1500);
  if(!ok){s.reply=String("(")+lastError+")";return;}
  s.reply=bytesHex(r,rn);
  const uint8_t *p=nullptr;size_t pn=0;
  auto judge=[&](){
    if(!responsePayload(r,rn,p,pn)||pn<1)return false;
    if(p[0]==uint8_t(req[0]+0x40)){s.positive=true;return true;}
    if(p[0]==0x7F&&pn>=3&&p[2]!=0x78){s.nrc=p[2];return true;}
    return false;  // 78 pending, or something else: keep listening
  };
  bool done=judge();
  const uint32_t until=millis()+(done?400:5000);
  while(int32_t(until-millis())>0){
    uint8_t raw[512];size_t fn=0;
    const size_t got=readUntilEcuFrame(raw,sizeof(raw),r,fn,sizeof(r),done?400:1500);
    if(!got||!fn)break;
    rn=fn;s.reply+=" | "+bytesHex(r,rn);
    if(!done)done=judge();
  }
  lastGoodTrafficMs=millis();p3ReadyAtMs=millis()+cfg.p3MinMs;
}

// Called by monitorStart right after an ABS connection made for the probe.
void absProbeRun(){
  if(!absProbe.asked||activeModule!=MOD_ABS||!diagnosticSession)return;
  absProbe.asked=false;absProbe.ran=true;absProbe.ranMs=millis();
  for(auto &s:absProbe.step)s=AbsProbeStep{};
  absProbe.step[0].request="A1";absProbe.step[1].request="13";absProbe.step[2].request="17 FF 00";
  livePolling=false;busy=true;
  absProbeSend(absProbe.step[0],ABS_PROBE_A1,sizeof(ABS_PROBE_A1));
  if(!absProbe.step[0].positive){
    absProbeSend(absProbe.step[1],ABS_PROBE_13,sizeof(ABS_PROBE_13));
    if(!absProbe.step[1].positive)absProbeSend(absProbe.step[2],ABS_PROBE_17,sizeof(ABS_PROBE_17));
  }
  busy=false;
  String summary;
  for(const auto &s:absProbe.step)if(s.sent){
    if(summary.length())summary+="; ";
    String outcome=s.positive?String("positive"):String("no answer");
    if(!s.positive&&s.nrc){outcome="refused (NRC ";outcome+=hex2(s.nrc);outcome+=")";}
    summary+=String(s.request)+" -> "+outcome;
  }
  absProbe.message="ABS "+absPartId+": "+summary;
  activity("ABS fault-read probe: "+absProbe.message);
  for(const auto &s:absProbe.step)if(s.sent)activity(String("ABS probe ")+s.request+" reply: "+s.reply);
}

// Monitor hook: start the ABS visit once it is safe. True while it owns the turn.
bool absProbeTick(){
  if(!absProbe.asked)return false;
  if(uint32_t(millis()-absProbe.askedMs)>120000UL){absProbe.asked=false;absProbe.message="Not run: no safe moment within 2 minutes";return false;}
  if(busy||dtcScan.pending||faultVehicleMoving())return false;
  if(diagnosticSession&&activeModule!=MOD_ENGINE)return false;  // let another visit finish
  monitorStart(MOD_ABS);  // connects, runs absProbeRun, and returns to the engine after 8 s
  if(absProbe.asked){absProbe.asked=false;absProbe.message="Not run: ABS connection failed ("+lastError+")";}
  return true;
}

static void absProbeSendStatus(int code){
  String s="{\"asked\":"+String(absProbe.asked?"true":"false")+",\"ran\":"+String(absProbe.ran?"true":"false")
    +",\"ranAgoMs\":"+String(absProbe.ran?millis()-absProbe.ranMs:0)+",\"message\":\""+jsonEscape(absProbe.message)+"\",\"steps\":[";
  bool first=true;
  for(const auto &st:absProbe.step)if(st.sent){
    if(!first)s+=",";first=false;
    s+="{\"request\":\""+String(st.request)+"\",\"positive\":"+String(st.positive?"true":"false")
      +",\"nrc\":"+String(st.nrc)+",\"reply\":\""+jsonEscape(st.reply)+"\"}";
  }
  web.sendHeader("Cache-Control","no-store");web.send(code,"application/json",s+"]}");
}
void absProbeRoutes(){
  web.on("/api/abs/fault-probe",HTTP_GET,[]{absProbeSendStatus(200);});
  web.on("/api/abs/fault-probe",HTTP_POST,[]{
    if(web.arg("confirm")!="stationary-read-only"){web.send(400,"application/json","{\"error\":\"Confirm the van is stopped (read-only probe)\"}");return;}
    if(faultVehicleMoving()){web.send(409,"application/json","{\"error\":\"Stop the van first\"}");return;}
    if(operatorOwns()){web.send(409,"application/json","{\"error\":\"A guided test owns the K-lines\"}");return;}
    if(absProbe.asked){absProbeSendStatus(202);return;}
    absProbe.asked=true;absProbe.askedMs=millis();absProbe.message="Queued";
    absProbeSendStatus(202);
  });
}
