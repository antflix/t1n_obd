String boolState(uint8_t raw,const char*offText,const char*onText){if(raw==0)return String(offText);if(raw==0xFF)return String(onText);return"Raw 0x"+hex2(raw);}
void markSessionLost(const String&why){if(activeModule==MOD_ENGINE){engineLink.sessionLosses++;engineLink.lastLossMs=millis();}if(activeModule==MOD_HZR&&hzrFanOverrideActive){hzrFanOverrideActive=false;activity("WARNING: HVAC session lost during fan override. If fan continues, cycle ignition to restore normal control.");}diagnosticSession=false;cr2Connected=false;livePolling=false;lastError=why;releaseKL();allRelaysOff();activity("Diagnostic session lost: "+why);setStatus("SESSION LOST");}
void notePollResult(bool ok){if(ok){consecutiveRequestFailures=0;return;}if(++consecutiveRequestFailures>=3)markSessionLost("Three consecutive diagnostic requests failed");}
String egsAsciiId(const uint8_t*p,size_t n){String s="";for(size_t i=0;i<n&&i<4;i++){uint8_t b=p[i];s+=(b>=32&&b<=126)?String((char)b):".";}return s;}
bool readEgsIdentification(){
  if(activeModule!=MOD_EGS||!diagnosticSession)return false;
  // New generation even for a failed identification; never reuse old qualification.
  static uint32_t nextEgsIdentity=0;
  if(++nextEgsIdentity==0)++nextEgsIdentity;
  egsIdentitySession=nextEgsIdentity;
  egsKnownSnapshotProfile=false;
  bool identityMatched=false;
  egsVariantId="";egsVariantRaw="";egsIdentRaw="";
  uint8_t r[256];size_t rn=0;const uint8_t*p=nullptr;size_t pn=0;
  // AP200 transmission_recording.sr: 1A 86 identification immediately precedes 30 01 01 variant read.
  uint8_t identReq[2]={0x1A,0x86};
  if(sendKwpPayload(identReq,sizeof(identReq),r,rn,900)&&responsePayload(r,rn,p,pn)&&pn>=2&&p[0]==0x5A&&p[1]==0x86){
    egsIdentRaw=pn>2?bytesHex(p+2,pn-2):"";
    identityMatched=egs_snapshot::matchRecordedIdentity(p,pn);
    activity("EGS ECU identification 1A 86 accepted"+(egsIdentRaw.length()?": "+egsIdentRaw:""));
  }else{
    String why=lastError.length()?lastError:"unexpected response";
    logx("EGS identification 1A 86 not accepted: "+why);
    lastError="";
  }
  uint8_t variantReq[3]={0x30,0x01,0x01};
  if(!sendKwpPayload(variantReq,sizeof(variantReq),r,rn,1000)){
    String why=lastError;activity("EGS variant read 30 01 01 failed: "+why);lastError="";return false;
  }
  if(!responsePayload(r,rn,p,pn)||pn<3||p[0]!=0x70||p[1]!=0x01||p[2]!=0x01){
    activity("EGS variant read returned unexpected response: "+bytesHex(r,rn));lastError="";return false;
  }
  egsVariantRaw=pn>3?bytesHex(p+3,pn-3):"";
  egsKnownSnapshotProfile=activeEcuAddr==0x20&&identityMatched&&egs_snapshot::matchRecordedVariant(p,pn);
  if(pn>=7)egsVariantId=egsAsciiId(p+3,4);
  activity("EGS variant identified via 30 01 01"+(egsVariantId.length()?": "+egsVariantId:"")+(egsVariantRaw.length()?" · raw "+egsVariantRaw:""));
  lastError="";return true;
}
bool connectFastModule(ModuleId module){if(module==MOD_ENGINE&&!engineSessionContinues(millis(),engineLastContactMs,engineContacted))sessionCsvNewConnection();activity("Connecting to "+moduleName(module)+" at address 0x"+hex2(moduleAddr(module))+" on OBD pin "+String(moduleObdPin(module)));busy=true;livePolling=false;diagnosticSession=false;cr2Connected=false;activeModule=module;requestedModule=module;activeEcuAddr=moduleAddr(module);consecutiveRequestFailures=0;keepaliveMisses=0;lastError="";setStatus("CONNECTING - "+moduleName(module));releaseKL();delay(cfg.preIdleMs);int rxIdle=digitalRead(RX_PIN);pinMode(TX_PIN,OUTPUT);uint8_t startPayload[1]={0x81},tx[16];size_t tn=buildKwpFrame(startPayload,1,tx,sizeof(tx));uint8_t raw[256],frame[128];size_t fn=0,rn=0;int rxLow,rxRelease;if(useP4Pin15Uart(module)){digitalWrite(TX_PIN,gpioForKLow());uint32_t wakeUs=micros();delayMicroseconds(2000);rxLow=digitalRead(RX_PIN);waitUntilUs(wakeUs+25007);digitalWrite(TX_PIN,gpioForKHigh());uartOn();flushRx();delayMicroseconds(2000);rxRelease=digitalRead(RX_PIN);waitUntilUs(wakeUs+50083);sendSpacedBytes(tx,tn);rn=readUntilEcuFrame(raw,sizeof(raw),frame,fn,sizeof(frame),900);}else{digitalWrite(TX_PIN,gpioForKLow());delayMicroseconds(2000);rxLow=digitalRead(RX_PIN);delayMicroseconds(23000);digitalWrite(TX_PIN,gpioForKHigh());delayMicroseconds(2000);rxRelease=digitalRead(RX_PIN);delayMicroseconds(23000);if(moduleObdPin(module)==15){sendPin15CompensatedFrame(tx,tn);}else{uartOn();flushRx();sendSpacedBytes(tx,tn);}rn=moduleObdPin(module)==15?readPin15CompensatedResponse(raw,sizeof(raw),frame,fn,sizeof(frame),900):readUntilEcuFrame(raw,sizeof(raw),frame,fn,sizeof(frame),900);}lastRxHex=bytesHex(raw,rn);activity("K-line RXD levels: idle="+String(rxIdle==HIGH?"HIGH":"LOW")+", driven low="+String(rxLow==HIGH?"HIGH":"LOW")+", released="+String(rxRelease==HIGH?"HIGH":"LOW")+" (RX GPIO"+String(RX_PIN)+", TX GPIO"+String(TX_PIN)+")");logx(rn?"START RX RAW "+lastRxHex:"START RX RAW <nothing>");if(!rn||!fn){lastError="No valid StartCommunication response from "+moduleName(module);logx("START RX ECU <none>");activity("Connection failed: "+lastError+(rn?"; raw RX "+lastRxHex:"; no RX bytes"));setStatus("CONNECT FAILED");releaseKL();busy=false;return false;}logx("START RX ECU "+bytesHex(frame,fn));const uint8_t*rp=nullptr;size_t rpn=0;if(!responsePayload(frame,fn,rp,rpn)||rpn<1||rp[0]!=0xC1){lastError="Unexpected StartCommunication response: "+bytesHex(frame,fn);logx("START response rejected; expected positive service C1");activity("Connection failed: "+lastError);setStatus("CONNECT FAILED");releaseKL();busy=false;return false;}logx("START response accepted: positive service C1 from 0x"+hex2(moduleAddr(module)));activity("StartCommunication accepted by "+moduleName(module)+": "+bytesHex(frame,fn));lastRxHex=bytesHex(frame,fn);lastGoodTrafficMs=millis();p3ReadyAtMs=millis()+cfg.p3MinMs;diagnosticSession=true;cr2Connected=(module==MOD_ENGINE);keepaliveMisses=0;if(module==MOD_HBM){livePolling=false;setStatus("CONNECTED - HBM FAN SESSION");busy=false;return true;}if(module==MOD_EGS)readEgsIdentification();if(module==MOD_HZR||module==MOD_KI||module==MOD_EWM){livePolling=true;nextPollMs=millis()+150;lastError="";activity(moduleName(module)+" connected; verified read-only data groups available.");setStatus("CONNECTED - "+moduleName(module));busy=false;return true;}if(module==MOD_ABS){absKm20=false;absPartId="";uint8_t q[2]={0x3C,0x00},r[96];size_t n=0;const uint8_t*p=nullptr;size_t pn=0;if(sendKwpPayload(q,2,r,n,900)&&responsePayload(r,n,p,pn)&&pn>=7&&p[0]==0x7C&&p[1]==0){absPartId=bytesHex(p+2,5);absKm20=p[2]==0&&p[3]==4&&p[4]==0x46&&p[5]==0x64&&p[6]==0x89;}livePolling=true;nextPollMs=millis()+150;lastError="";activity("ABS "+absPartId+(absKm20?" KM20":" variant not mapped"));setStatus("CONNECTED - ABS LIVE DATA");busy=false;return true;}activity("Connected to "+moduleName(module)+". Live polling started.");setStatus("CONNECTED - "+moduleName(module));livePolling=true;nextPollMs=millis()+80;busy=false;return true;}
bool connectModule(ModuleId module){
  // A manual or test connection to the auxiliary session's channel takes it over.
  if(auxActive()&&relayIndexForModule(module)==kReservedChannel())auxStop("its channel was requested");
  if(!selectRelayForModule(module)){setStatus("K-LINE CHANNEL ERROR");return false;}
  if(module!=MOD_ENGINE)return connectFastModule(module);
  // Retain the vehicle-verified quick handshake and verify a real live reply.
  bool fast=connectFastModule(MOD_ENGINE);
  if(fast){
    livePolling=false;
    if(cfg.sendPostC1)sendPostC1Request();
    const uint8_t req[]={0x21,0x12};
    uint8_t resp[256];size_t rn=0;const uint8_t *p=nullptr;size_t pn=0;
    if(sendKwpPayload(req,sizeof(req),resp,rn,900)
       &&responsePayload(resp,rn,p,pn)&&pn>=3&&p[0]==0x61&&p[1]==0x12){
      activity("CR2 initialization verified by successful 21 12 live-data reply.");
      livePolling=true;nextPollMs=millis()+80;lastError="";
      setStatus("CONNECTED - CR2");return true;
    }
    if(!lastError.length())lastError="CR2 live-data verification failed";
  }
  diagnosticSession=false;cr2Connected=false;livePolling=false;
  releaseKL();allRelaysOff();
  setStatus("CR2 CONNECTION FAILED - AUTOMATIC RETRY");
  return false;
}
bool absPayload(uint8_t group,const uint8_t*frame,size_t fn,const uint8_t*&p,size_t&pn){if(!responsePayload(frame,fn,p,pn)||pn<3)return false;return p[0]==0x6A&&p[1]==group&&p[2]==0x00;}
uint16_t absLE16(const uint8_t*p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
double absWheelSpeed(uint16_t raw){return raw<=38?0.0:raw<=4800?raw*0.0625:-1.0;}
struct AbsExtraDef{uint8_t group,offset,kind;const char *id,*label;};
static const AbsExtraDef absDefs[]={
{2,5,0,"absOffV","ABS-off input voltage"},
{2,11,0,"ugdV","UGD_I analog voltage"},
{3,20,1,"asv1","Shutoff valve 1"},
{3,21,1,"asv2","Shutoff valve 2"},
{3,15,1,"outletRL","Rear-left outlet valve"},
{3,11,1,"outletRR","Rear-right outlet valve"},
{3,14,1,"inletRL","Rear-left inlet valve"},
{3,10,1,"inletRR","Rear-right inlet valve"},
{3,8,1,"inletFL","Front-left inlet valve"},
{3,12,1,"inletFR","Front-right inlet valve"},
{3,17,2,"pas","PAS switch"},
{3,18,1,"usv1","Switchover valve 1"},
{3,19,1,"usv2","Switchover valve 2"},
{4,3,3,"absEngineRpm","Engine RPM via ABS CAN"},
{4,11,4,"absPedal","Accelerator via ABS CAN"},
{4,5,5,"torqueStaticRaw","Static engine torque (raw)"},
{4,7,5,"torqueMaxRaw","Maximum engine torque (raw)"},
{4,9,5,"torqueMinRaw","Minimum engine torque (raw)"},
{4,12,5,"torqueDriverRaw","Driver torque request (raw)"}
};
void decodeAbsExtra(uint8_t group,const uint8_t*p,size_t n){
 if(!absKm20)return;
 for(unsigned i=0;i<sizeof(absDefs)/sizeof(absDefs[0]);i++){
 const AbsExtraDef &d=absDefs[i];if(d.group!=group||d.offset>=n)continue;
 if(d.kind==0)setNum(absExtra[i],p[d.offset]*0.02,"V",2);
 else if(d.kind==1||d.kind==2){if(p[d.offset]==0||p[d.offset]==255)setTxt(absExtra[i],d.kind==2?(p[d.offset]?"Pressed":"Released"):(p[d.offset]?"Commanded":"Not commanded"));}
 else if(d.kind==4)setNum(absExtra[i],p[d.offset]*0.4,"%",1);
 else if(d.offset+1<n){uint16_t raw=absLE16(p+d.offset);setNum(absExtra[i],raw,d.kind==3?"rpm":"raw",0);}
 }
}
bool pollABSGroup(uint8_t group){uint8_t payload[3]={0x2A,0x01,group},r[256];size_t rn=0;bool ok=sendKwpPayload(payload,sizeof(payload),r,rn,650);if(!ok){notePollResult(false);return false;}const uint8_t*p=nullptr;size_t pn=0;if(!absPayload(group,r,rn,p,pn)){lastError="Bad ABS response";notePollResult(false);return false;}if(group==1&&pn>=11){double rl=absWheelSpeed(absLE16(p+3)),fr=absWheelSpeed(absLE16(p+5)),rr=absWheelSpeed(absLE16(p+7)),fl=absWheelSpeed(absLE16(p+9));if(rl>=0)setNum(absWheelRL,rl,"km/h",1);if(fr>=0)setNum(absWheelFR,fr,"km/h",1);if(rr>=0)setNum(absWheelRR,rr,"km/h",1);if(fl>=0)setNum(absWheelFL,fl,"km/h",1);}else if(group==2&&pn>=5){setNum(absVoltage,p[3]*0.071,"V",2);setNum(absWheelSensorV,p[4]*0.0196,"V",2);}else if(group==3&&pn>=14){setTxt(absBrakeLamp,boolState(p[3],"Released","Pressed"));setTxt(absBrakeSwitch,boolState(p[4],"Pressed","Released"));setTxt(absPump,boolState(p[6],"Stopped","Running"));setTxt(absOutletFL,boolState(p[9],"Not commanded","Commanded"));setTxt(absOutletFR,boolState(p[13],"Not commanded","Commanded"));}decodeAbsExtra(group,p,pn);notePollResult(true);return true;}
// Numeric gear for the touchscreen: 1-5, 0 neutral, -1 reverse, -2 park, 99 other.
double egsGearNumber(uint8_t x){return x>=1&&x<=5?x:x==0?0:x==11||x==12?-1:x==13?-2:99;}
String egsGearName(uint8_t x){switch(x){case 0:return"N";case 1:return"1";case 2:return"2";case 3:return"3";case 4:return"4";case 5:return"5";case 11:return"R";case 12:return"R2";case 13:return"P";case 14:return"Free";case 15:return"Implausible";default:return"Raw "+String(x);}}
String egsSelectorName(uint8_t x){switch(x){case 0:return"N/A";case 1:return"1";case 2:return"2";case 3:return"3";case 4:return"4";case 5:return"D";case 6:return"N";case 7:return"R";case 8:return"P";case 9:return"+";case 10:return"-";case 11:return"N-D";case 12:return"R-N";case 13:return"P-R";case 14:return"-";case 15:return"Implausible";default:return"Raw "+String(x);}}
String egsTargetGearName(uint8_t x){switch(x){case 0x00:return"N";case 0x10:return"1";case 0x20:return"2";case 0x30:return"3";case 0x40:return"4";case 0x50:return"5";case 0xB0:return"R";case 0xC0:return"R2";case 0xD0:return"P";case 0xE0:return"Shift abort";case 0xF0:return"Implausible";default:return"Raw 0x"+hex2(x);}}
String egsRecognizedGearName(uint8_t x){switch(x){case 0:return"Inactive";case 1:return"1";case 2:return"2";case 3:return"3";case 4:return"4";case 5:return"5";case 6:return"R";case 7:return"R2";case 23:return"Wrong 3rd";case 88:return"Calculating";case 255:return"Implausible";default:return"Raw "+String(x);}}
String egsProgramName(uint8_t x){switch(x){case 0:return"S";case 1:return"W";case 2:return"A";case 3:return"M";default:return"Out of Range";}}
String egsConverterStatusName(uint8_t x){switch(x){case 0:return"Open";case 1:return"Open -> slipping";case 2:return"Slipping -> open";case 3:return"Slipping";case 4:return"Slipping -> closed";case 5:return"Closed -> slipping";case 6:return"Closed";default:return"Raw "+String(x);}}
String egsMinMaxGearName(uint8_t x){switch(x){case 0:return"Inactive";case 1:return"1";case 2:return"2";case 3:return"3";case 4:return"4";case 5:return"5";default:return"Raw "+String(x);}}
static const uint8_t EGS_GROUPS[]={0x30,0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x38,0x40,0x54};
String egsGroupLastRaw[11];
uint32_t egsGroupLastMs[11]={};
bool egsOdometerSupported=true;
int egsGroupIndex(uint8_t id){for(int i=0;i<11;i++)if(EGS_GROUPS[i]==id)return i;return -1;}
struct EgsExtraDef{const char*id;const char*label;};
static const EgsExtraDef egsExtraDef[]={
{"starterContact","Starter interlock contact"},
{"reverseSignal","Reverse input signal"},
{"starterRelay","Starter interlock relay"},
{"sol1245Feedback","Shift solenoid 1-2/4-5 feedback"},
{"sol23Feedback","Shift solenoid 2-3 feedback"},
{"sol34Feedback","Shift solenoid 3-4 feedback"},
{"programSwitch","Winter/Summer program switch"},
{"selectorPlus","Selector plus request"},
{"selectorMinus","Selector minus request"},
{"shiftInhibit","Shift inhibit"},
{"gearSignalOK","Gear selection signal valid"},
{"engineTccOpen","Engine ECU requests converter clutch open"},
{"tractionActive","Traction control active"},
{"gearboxProtectionAck","Gearbox protection acknowledged"},
{"shiftAbort","Gear shift aborted"},
{"doubleShift","Double shift in progress"},
{"converterTested","Converter clutch self-test complete"},
{"converterTestOK","Converter clutch self-test passed"},
{"downshiftDeltaRear","Rear downshift speed differential"},
{"downshiftDeltaFront","Front downshift speed differential"},
{"pedalDelta","Pedal differential"},
{"shiftProgramRaw","Shift program status (raw)"},
{"shiftClassRaw","Shift category (raw)"},
{"valveFlag","Valve status flag"},
{"sol1245Command","Solenoid 1-2/4-5 commanded"},
{"sol23Command","Solenoid 2-3 commanded"},
{"sol34Command","Solenoid 3-4 commanded"},
{"sol1245State","Solenoid 1-2/4-5 state"},
{"sol23State","Solenoid 2-3 state"},
{"sol34State","Solenoid 3-4 state"},
{"selectorInputRaw","Selector input status (raw)"},
{"selectorInput2Raw","Selector input alternate (raw)"},
{"askSwitchRaw","Drive mode / kickdown inputs (raw)"},
{"egsdigitalOutputs","EGS digital output state (raw)"}
};
static_assert(sizeof(egsExtraDef)/sizeof(egsExtraDef[0])==34,"EGS extra field count");
void egsBit(int i,uint8_t b,uint8_t mask){
  ValueState &v=egsExtra[i];v.value=(b&mask)?1:0;v.text=v.value?"On":"Off";v.unit="";v.valid=true;v.updatedMs=millis();
}
void egsRaw(int i,uint8_t b){setNum(egsExtra[i],b,"raw",0);}
static const EgsExtraDef egsCanDef[]={
{"can230Ewm","CAN 0x230 EWM status (raw)"},
{"can608Status","CAN 0x608 TCS status (raw)"},
{"can218Transmit","CAN 0x218 transmission (raw)"},
{"can218Manufacturer","CAN 0x218 manufacturer (raw)"},
{"can218Engine","CAN 0x218 engine data (raw)"},
{"can218GearCode","CAN 0x218 gear code (raw)"},
{"can218Status1","CAN 0x218 status 1 (raw)"},
{"can218Status2","CAN 0x218 status 2 (raw)"},
{"can218Kickdown","CAN 0x218 kickdown flag"},
{"can218Status3","CAN 0x218 status 3 (raw)"},
{"can218FF","CAN 0x218 FF byte (raw)"},
{"can218FaultCode","CAN 0x218 fault/code byte (raw)"},
{"can418Byte1","CAN 0x418 first byte (raw)"},
{"can418Transmit","CAN 0x418 transmission (raw)"},
{"can418Flags","CAN 0x418 selector flags (raw)"},
{"can418ActualGear","CAN 0x418 actual gear nibble (raw)"},
{"can418TargetGear","CAN 0x418 target gear nibble (raw)"},
{"can418FuelControl","CAN 0x418 fuel control (raw)"},
{"can418TempRaw","CAN 0x418 temperature data (raw)"},
{"can418Status1","CAN 0x418 status 1 (raw)"},
{"can418GearCode","CAN 0x418 gear code (raw)"},
{"can418TorqueLoss","CAN 0x418 torque loss (raw)"},
{"can418Status2","CAN 0x418 status 2 (raw)"},
{"can418WheelFactor","CAN 0x418 wheel factor (raw)"},
{"can338Transmit","CAN 0x338 transmission (raw)"},
{"can338OutputSpeed","CAN 0x338 output speed (raw)"}
};
static_assert(sizeof(egsCanDef)/sizeof(egsCanDef[0])==26,"EGS CAN field count");
void egsCanNum(int i,uint16_t raw){setNum(egsCan[i],raw,"raw",0);}

bool pollEGSGroup(uint8_t group,bool countFailure=true){uint8_t payload[2]={0x21,group},r[256];size_t rn=0;
  bool ok=sendKwpPayload(payload,sizeof(payload),r,rn,650);int idx=egsGroupIndex(group);
  if(idx>=0){egsGroupLastRaw[idx]=lastRxHex;egsGroupLastMs[idx]=millis();}
  if(!ok){if(countFailure)notePollResult(false);return false;}
  const uint8_t*p=nullptr;size_t pn=0;
  if(!responsePayload(r,rn,p,pn)||pn<2||p[0]!=0x61||p[1]!=group){lastError="Unexpected EGS response";if(countFailure)notePollResult(false);return false;}
  if(group==0x30&&pn>=24){
    setNum(egsConverterSlip,be16(p+2),"rpm",0);setNum(egsConverterTargetSlip,be16(p+4),"rpm",0);setNum(egsConverterPressure,be16(p+6),"mbar",0);setTxt(egsConverterStatus,egsConverterStatusName(p[8]));
    setTxt(egsSelector,egsSelectorName(p[9]));setTxt(egsProgram,egsProgramName(p[10]));setTxt(egsRecognizedGear,egsRecognizedGearName(p[11]));setTxt(egsGear,egsGearName(p[12]&0x0F));egsGear.value=egsGearNumber(p[12]&0x0F);setTxt(egsTargetGear,egsTargetGearName(p[12]&0xF0));
    if(p[13]!=0xFF)setNum(egsTemp,(double)p[13]-50.0,"°C",0);
    setNum(egsEngineTorque,be16(p+14),"Nm",0);setNum(egsConvertedTorque,be16(p+16),"Nm",0);setNum(egsOutputRpm,be16(p+18),"rpm",0);
    setTxt(egsKickdown,(p[20]&0x01)?"Active":"Inactive");setTxt(egsDownshift,(p[22]&0x01)?"Active":"Inactive");setTxt(egsUpshift,(p[22]&0x02)?"Active":"Inactive");setTxt(egsTccActive,(p[22]&0x80)?"Active":"Inactive");
    setTxt(egsCurrentFault,(p[23]&0x01)?"Yes":"No");setTxt(egsLimp,(p[23]&0x02)?"Yes":"No");egsLimp.value=(p[23]&0x02)?1:0;
    for(int i=0;i<6;i++)egsBit(i,p[20],(uint8_t)(1<<(i+2)));
    for(int i=0;i<6;i++)egsBit(i+6,p[21],(uint8_t)(1<<i));
    egsBit(12,p[23],4);egsBit(13,p[23],8);egsBit(14,p[23],64);egsBit(15,p[23],128);
    if(pn>=26){egsBit(16,p[25],1);egsBit(17,p[25],2);}
  }else if(group==0x31&&pn>=22){
    setNum(egsN2Rpm,be16(p+2),"rpm",0);setNum(egsN3Rpm,be16(p+4),"rpm",0);setNum(egsTurbineRpm,be16(p+6),"rpm",0);setNum(egsEngineRpm,be16(p+8),"rpm",0);
    setNum(egsWheelFLRpm,be16(p+10),"rpm",0);setNum(egsWheelFRRpm,be16(p+12),"rpm",0);setNum(egsWheelRLRpm,be16(p+14),"rpm",0);setNum(egsWheelRRRpm,be16(p+16),"rpm",0);
    setNum(egsVehicleSpeed,be16(p+18)*0.1,"km/h",1);setNum(egsFrontSpeed,be16(p+20)*0.1,"km/h",1);
  }else if(group==0x32&&pn>=14){
    setNum(egsPedal,p[2],"%",0);setNum(egsGrade,be16(p+8)*0.001,"%",3);setTxt(egsMinGear,egsMinMaxGearName(p[12]));setTxt(egsMaxGear,egsMinMaxGearName(p[13]));
    setNum(egsExtra[18],be16(p+3),"rpm",0);setNum(egsExtra[19],be16(p+5),"rpm",0);
    setNum(egsExtra[20],p[7],"%",0);egsRaw(21,p[10]);egsRaw(22,p[11]);
  }else if(group==0x33&&pn>=17){
    setNum(egsShiftPressure,be16(p+4),"mbar",0);setNum(egsModPressure,be16(p+6),"mbar",0);setNum(egsShiftCurrentTarget,be16(p+8),"mA",0);setNum(egsShiftCurrentActual,be16(p+10),"mA",0);setNum(egsModCurrentTarget,be16(p+12),"mA",0);setNum(egsModCurrentActual,be16(p+14),"mA",0);setNum(egsTccDuty,p[16],"/255",0);
    egsBit(23,p[2],1);for(int i=0;i<6;i++)egsBit(i+24,p[3],(uint8_t)(1<<i));
  }else if(group==0x34&&pn>=14){
    setNum(egsBattery,be16(p+2)*0.025,"V",2);setNum(egsAskSupply,be16(p+4)*0.0049,"V",2);setNum(egsSensorSupply,be16(p+6)*0.0075,"V",2);setNum(egsValveSupply,be16(p+8)*0.025,"V",2);
    egsRaw(30,p[10]);egsRaw(31,p[11]);egsRaw(32,p[12]);egsRaw(33,p[13]);
  }else if(group==0x35&&pn>=4){
    egsCanNum(0,p[2]);egsCanNum(1,p[3]);
  }else if(group==0x36&&pn>=11){
    for(int i=0;i<6;i++)egsCanNum(2+i,p[2+i]);
    egsCanNum(8,p[7]&1);
    for(int i=0;i<3;i++)egsCanNum(9+i,p[8+i]);
  }else if(group==0x37&&pn>=11){
    egsCanNum(12,p[2]);egsCanNum(13,p[2]);egsCanNum(14,p[3]);
    egsCanNum(15,p[3]&0x0F);egsCanNum(16,(p[3]>>4)&0x0F);
    for(int i=0;i<7;i++)egsCanNum(17+i,p[4+i]);
  }else if(group==0x38&&pn>=5){
    egsCanNum(24,p[2]);egsCanNum(25,be16(p+3));
  }else if(group==0x40&&pn>=4){
    uint16_t raw=be16(p+2);if(raw!=0xFFFF)setNum(egsOdometer,raw*2.0,"km",0);
  }else if(group==0x54&&pn>=7){
    setNum(egsCoolant,(double)p[6]-40.0,"°C",0);
  }
  if(countFailure)notePollResult(true);return true;
}
String moduleGroupsJson(){
  String result="{\"module\":\""+jsonEscape(moduleName(activeModule))+"\",\"groups\":[";
  if(activeModule==MOD_EGS){
    for(int i=0;i<11;i++){
      if(i)result+=",";
      result+="{\"id\":\"21 "+hex2(EGS_GROUPS[i])+"\",\"raw\":\""+jsonEscape(egsGroupLastRaw[i])+"\",\"lastMs\":"+String(egsGroupLastMs[i])+",\"experimental\":"+String(i>=5?1:0)+"}";
    }
  }
  if(activeModule==MOD_HZR||activeModule==MOD_KI||activeModule==MOD_EWM)return sharedGroupCatalogJson();
  return result+"]}";
}
String probeKnownModuleGroup(uint8_t group,bool&ok){
  ok=false;
  if(activeModule==MOD_ABS){
    if(group<1||group>(absKm20?4:3))return "ABS group not available.";
    uint8_t request[]={0x2A,0x01,group},reply[256];size_t count=0;
    // Autel-captured ABS read-only request framing; preserve raw response for validation.
    ok=sendKwpPayload(request,sizeof(request),reply,count,900);
    String info="ABS group "+hex2(group)+"\nRX: "+lastRxHex;
    if(!ok)info+="\nFail: "+lastError;
    else{const uint8_t*p=nullptr;size_t pn=0;
      if(responsePayload(reply,count,p,pn))info+="\nData: "+bytesHex(p,pn);
      else info+="\nBad response";
    }
    activity("ABS "+hex2(group)+" "+String(ok?"ok":"no reply")+" "+lastRxHex);
    return info;
  }
  if(activeModule==MOD_EGS){
    if(egsGroupIndex(group)<0)return "EGS read-only groups: 30-38, 40, 54.";
    ok=pollEGSGroup(group,false);
    return "EGS request 21 "+hex2(group)+"\nRaw RX: "+lastRxHex+"\n"+(ok?"Positive group response":"No positive response: "+lastError);
  }
  return "Select ABS or EGS first.";
}
uint8_t absPollIndex=0,egsPollIndex=0;
void absLivePollTick(){if(!livePolling||!diagnosticSession||busy||(int32_t)(millis()-nextPollMs)<0)return;busy=true;pollABSGroup((uint8_t)(1+(absPollIndex++%(absKm20?4:3))));busy=false;nextPollMs=millis()+cfg.pollIntervalMs;}
void egsLivePollTick(){
  if(!livePolling||!diagnosticSession||busy||(int32_t)(millis()-nextPollMs)<0)return;
  // Verified on this ECU: 21 40 odometer. Refresh at most once every 90 seconds.
  static uint32_t lastOdometerAt=0;
  if(egsOdometerSupported && millis()-lastOdometerAt>=90000){
    busy=true;bool ok=pollEGSGroup(0x40,false);busy=false;lastOdometerAt=millis();
    if(!ok){egsOdometerSupported=false;activity("EGS optional 21 40 not accepted; skipped until reboot");}
    nextPollMs=millis()+cfg.pollIntervalMs;return;
  }
  // Use only Autel-recorded groups in the fast cycle; 21 54 returned NRC 12.
  // All four additional CAN-status groups responded positively on this EGS variant.
  static uint32_t lastCanAt=0;static uint8_t canCycle=0;
  static bool canEnabled[4]={true,true,true,true};
  if(millis()-lastCanAt>=4000){
    uint8_t index=canCycle++%4;
    lastCanAt=millis();
    if(canEnabled[index]){
      busy=true;bool ok=pollEGSGroup((uint8_t)(0x35+index),false);busy=false;
      if(!ok){canEnabled[index]=false;activity("EGS optional 21 "+hex2(0x35+index)+" rejected; skipping");}
    }
    nextPollMs=millis()+cfg.pollIntervalMs;return;
  }
  // 21 30 (gear, fluid temperature, slip, limp mode) every other request.
  static const uint8_t groups[]={0x30,0x31,0x30,0x33,0x30,0x34,0x30,0x32};
  busy=true;pollEGSGroup(groups[egsPollIndex++%(sizeof(groups)/sizeof(groups[0]))]);busy=false;
  nextPollMs=millis()+cfg.pollIntervalMs;
}
void livePollTick(){if(activeModule==MOD_ENGINE)engineLivePollTick();else if(activeModule==MOD_ABS)absLivePollTick();else if(activeModule==MOD_EGS)egsLivePollTick();else if(activeModule==MOD_HZR||activeModule==MOD_KI||activeModule==MOD_EWM)sharedLivePollTick();}
String engineExpected(const char*id){
  String k=id;
  if(k=="rpm"){if(engIdleTarget.valid&&engSpeed.valid&&engSpeed.value<1.0)return"Idle target "+engIdleTarget.text+" rpm · warm idle usually ~680 rpm";return"Warm idle ~680 rpm · operating RPM varies";}
  if(k=="speed")return"Driving-dependent";
  if(k=="load")return"0–100% · operating-dependent";
  if(k=="coolant")return"Warm roughly 80–100 °C · investigate sustained >105 °C";
  if(k=="intake")return"Cold-soak ≈ ambient · rises with engine-bay heat/boost";
  if(k=="fuelTemp")return"Cold-soak ≈ ambient · rises while running";
  if(k=="oilTemp")return"Warm roughly 80–110 °C";
  if(k=="egtPre"||k=="egtPost")return"Load-dependent · use as a trend/comparison value";
  if(k=="maf"){if(engMafTarget.valid){double d=engMaf.value-engMafTarget.value;return"Target "+engMafTarget.text+" kg/h · Δ "+String(d,1)+" kg/h";}return"Load/EGR-dependent · sensor span roughly 15–480 kg/h";}
  if(k=="pedal1"){if(engPedal2.valid)return"0–100% · pedal 2 = "+engPedal2.text+"%";return"0–100% · both pedal channels should track";}
  if(k=="pedal2"){if(engPedal1.valid)return"0–100% · pedal 1 = "+engPedal1.text+"%";return"0–100% · both pedal channels should track";}
  if(k=="atmos")return"Altitude/weather-dependent · compare with local barometric pressure";
  if(k=="battery")return engRpm.valid&&engRpm.value>400?"Running roughly 13.2–14.7 V":"Engine off: ~12.6 V full; ≥12.4 V generally healthy";
  if(k=="sensor5vDiag1"||k=="sensor5vDiag2")return"Normally about 5.0 V";
  if(k=="oilQualityScaled")return"ECU oil-quality scale";
  if(k=="oilLevelMm")return"Engine-off measurement only · sensor measuring window roughly 40–120 mm";
  if(k=="lowFuel"){if(engLowFuelMin.valid)return"ECU minimum "+engLowFuelMin.text+" bar · actual should stay ≥ minimum";return"Idle typically ~2.0–2.5 bar · ECU minimum shown separately";}
  if(k=="lowFuelRaw")return"Pressure-sensor signal roughly 0.5–3.5 V";
  if(k=="lowFuelDiag"){if(engLowFuel.valid)return"Cross-check actual "+engLowFuel.text+" bar";return"Diagnostic-converted duplicate of low-side pressure";}
  if(k=="lowFuelMin")return"ECU-calculated minimum · actual low-side pressure should stay above this";
  if(k=="boost"){if(engBoostTarget.valid){double d=engBoost.value-engBoostTarget.value;return"Target "+engBoostTarget.text+" hPa · Δ "+String(d,0)+" hPa";}return"KOEO ≈ atmospheric · under load compare with boost target";}
  if(k=="boostTarget")return"ECU target · compare with actual boost";
  if(k=="rail"){if(engRailTarget.valid){double d=engRail.value-engRailTarget.value;return"Target "+engRailTarget.text+" bar · Δ "+String(d,1)+" bar";}return"Must reach ~200 bar to start · under load compare with target";}
  if(k=="railTarget")return"ECU target · compare with actual rail pressure";
  if(k=="egr"||k=="boostDuty")return"0–100% command · operating-condition dependent";
  if(k=="drvCurrent")return"ECU-controlled · use as a trend/diagnostic value";
  if(k=="fuelQty")return"Load/RPM-dependent · mm³ per stroke";
  if(k=="fuelRate")return"Estimated from fuel amount × RPM · warm idle ~0.6 L/h";
  if(k.startsWith("cylCorr"))return"Should cluster near 0 and near the other cylinders";
  if(k.startsWith("cylRpm"))return engRpm.valid?"Should stay close to overall "+engRpm.text+" rpm and other cylinders":"Should stay close to overall RPM and other cylinders";
  if(k=="idleTarget")return"Warm idle target is usually around 680 rpm";
  if(k=="diagIdleTarget")return"Compare with ECU idle target/actual RPM when active";
  if(k=="speedTarget")return"ECU target · operating-dependent";
  if(k=="mafTarget")return"ECU air-mass target as flow · compare with measured air mass";
  if(k=="airMassTarget")return"ECU air-mass target per cylinder stroke";
  if(k=="egrAirMassTarget")return"ECU EGR-control air-mass target";
  if(k.startsWith("fuelReq"))return"ECU-requested fuel quantity · operating/control-state dependent";
  return"";
}
#include "health_limits.h"
String engineHealth(const char*id,const ValueState&v,uint32_t snapshotMs){
  if(!v.valid||(uint32_t)(snapshotMs-v.updatedMs)>24000)return"stale";
  String k=id;
  // Limits live in health_limits.h so the touchscreen uses the same colors.
  if(k=="coolant")return health::name(health::coolant(v.value));
  if(k=="oilTemp")return health::name(health::oilTemp(v.value));
  if(k=="battery"&&health::engineRunning(engRpm.valid,engRpm.value))return health::name(health::battery(v.value,true));
  if(k=="lowFuel"&&engLowFuelMin.valid){if(v.value<engLowFuelMin.value)return"bad";return"ok";}
  return"neutral";
}
void historyObserve(const char *id,const ValueState &v);
#include "bounded_json.h"
// One sensor catalogue supplies both the SD logger and the live API.
// Neither browser requests nor JSON rendering create historical observations.
template <typename Add> void forEachSensor(Add add,ModuleId module=activeModule){
  if(module==MOD_ENGINE){
    add("rpm","Engine RPM",engRpm);add("speed","Vehicle speed",engSpeed);add("coolant","Coolant temperature",engCoolant);add("oilTemp","Engine oil temperature",engOilTemp);add("battery","Battery voltage",engBattery);add("lowFuel","Low-side fuel pressure",engLowFuel);
    add("boost","Boost / MAP actual",engBoost);add("boostTarget","Boost target",engBoostTarget);add("rail","Rail pressure actual",engRail);add("railTarget","Rail pressure target",engRailTarget);
    add("load","Calculated engine load",engLoad);add("intake","Intake-air temperature",engIntake);add("fuelTemp","Fuel temperature",engFuelTemp);add("egtPre","EGT before catalyst",engEgtPre);add("egtPost","EGT after catalyst",engEgtPost);add("maf","Air mass / MAF",engMaf);add("mafTarget","Air-mass target",engMafTarget);
    add("pedal1","Accelerator channel 1",engPedal1);add("pedal2","Accelerator channel 2",engPedal2);add("atmos","Atmospheric pressure",engAtmos);
    add("sensor5vDiag1","5 V sensor supply 1",engSensor5v1);add("sensor5vDiag2","5 V sensor supply 2",engSensor5v2);add("oilQualityScaled","Oil quality",engOilQuality);add("oilLevelMm","Oil level MOK",engOilLevel);
    add("lowFuelRaw","Low-side pressure sensor voltage",engLowFuelRawV);add("lowFuelDiag","Low-side pressure diagnostic",engLowFuelDiag);add("lowFuelMin","Low-side pressure ECU minimum",engLowFuelMin);
    add("egr","EGR duty",engEgr);add("boostDuty","Boost actuator duty",engBoostDuty);add("drvCurrent","Pressure-control valve current",engDrvCurrent);add("fuelQty","Momentary fuel quantity",engFuelQty);add("fuelRate","Estimated fuel flow",engFuelRate);
    for(int i=0;i<5;i++){String id="cylCorr"+String(i+1),label="Cylinder "+String(i+1)+" fuel correction";add(id.c_str(),label.c_str(),engCylCorr[i]);}
    for(int i=0;i<5;i++){String id="cylRpm"+String(i+1),label="Cylinder "+String(i+1)+" selective RPM";add(id.c_str(),label.c_str(),engCylRpm[i]);}
    add("idleTarget","Idle-speed target",engIdleTarget);add("diagIdleTarget","Diagnostic idle target",engDiagIdleTarget);add("speedTarget","Vehicle-speed target",engSpeedTarget);add("airMassTarget","Air-mass target after limiting",engAirMassTarget);add("egrAirMassTarget","EGR air-mass target",engEgrAirMassTarget);
    add("fuelReqPWG","Desired fuel quantity PWG",engFuelReqPWG);add("fuelReqFGR","Desired fuel quantity FGR",engFuelReqFGR);add("fuelReqSync","Desired fuel quantity sync",engFuelReqSync);add("fuelReqADR","Desired fuel quantity ADR",engFuelReqADR);
  }else if(module==MOD_ABS){
    add("wheelFL","Front-left wheel",absWheelFL);add("wheelFR","Front-right wheel",absWheelFR);add("wheelRL","Rear-left wheel",absWheelRL);add("wheelRR","Rear-right wheel",absWheelRR);add("voltage","ABS supply voltage",absVoltage);add("wheelSensorV","Wheel-sensor monitor voltage",absWheelSensorV);add("brakeLamp","Brake-light switch",absBrakeLamp);add("brakeSwitch","Brake switch",absBrakeSwitch);add("pump","Pump motor feedback",absPump);add("outletFL","Front-left outlet valve",absOutletFL);add("outletFR","Front-right outlet valve",absOutletFR);if(absKm20){for(unsigned i=0;i<sizeof(absDefs)/sizeof(absDefs[0]);i++)add(absDefs[i].id,absDefs[i].label,absExtra[i]);}
  }else if(module==MOD_EGS){
    add("temp","Transmission temperature",egsTemp);add("gear","Actual gear",egsGear);add("targetGear","Target gear",egsTargetGear);add("recognizedGear","Recognized gear",egsRecognizedGear);add("selector","Selector position",egsSelector);add("program","Drive program",egsProgram);add("converterStatus","Converter clutch status",egsConverterStatus);
    add("outputRpm","Output shaft RPM",egsOutputRpm);add("turbineRpm","Turbine RPM",egsTurbineRpm);add("n2","Transmission speed n2",egsN2Rpm);add("n3","Transmission speed n3",egsN3Rpm);add("engineRpm","Engine RPM received by EGS",egsEngineRpm);
    add("wheelFL","Front-left wheel RPM",egsWheelFLRpm);add("wheelFR","Front-right wheel RPM",egsWheelFRRpm);add("wheelRL","Rear-left wheel RPM",egsWheelRLRpm);add("wheelRR","Rear-right wheel RPM",egsWheelRRRpm);add("speed","Rear-wheel vehicle speed",egsVehicleSpeed);add("frontSpeed","Front-wheel vehicle speed",egsFrontSpeed);
    add("battery","TCM battery voltage",egsBattery);add("askSupply","ASK sensor supply",egsAskSupply);add("sensorSupply","Transmission sensor supply",egsSensorSupply);add("valveSupply","Valve supply",egsValveSupply);
    add("converterSlip","Converter slip actual",egsConverterSlip);add("converterTargetSlip","Converter slip target",egsConverterTargetSlip);add("converterPressure","Converter commanded pressure",egsConverterPressure);add("engineTorque","Engine torque",egsEngineTorque);add("convertedTorque","Converted engine torque",egsConvertedTorque);
    add("shiftPressure","Shift pressure",egsShiftPressure);add("modPressure","Modulating pressure",egsModPressure);add("shiftCurrentTarget","Shift regulator target current",egsShiftCurrentTarget);add("shiftCurrentActual","Shift regulator actual current",egsShiftCurrentActual);add("modCurrentTarget","Modulating regulator target current",egsModCurrentTarget);add("modCurrentActual","Modulating regulator actual current",egsModCurrentActual);add("tccDuty","Converter clutch PWM raw",egsTccDuty);
    add("pedal","Pedal value received by EGS",egsPedal);add("grade","Calculated grade",egsGrade);add("minGear","Minimum permitted gear",egsMinGear);add("maxGear","Maximum permitted gear",egsMaxGear);add("coolant","Coolant temperature received by EGS",egsCoolant);add("odometer","Odometer",egsOdometer);
    add("kickdown","Kickdown",egsKickdown);add("limp","Limp mode",egsLimp);add("currentFault","Current fault flag",egsCurrentFault);add("upshift","Upshift in progress",egsUpshift);add("downshift","Downshift in progress",egsDownshift);add("tccActive","Converter clutch active",egsTccActive);
    for(int i=0;i<34;i++)add(egsExtraDef[i].id,egsExtraDef[i].label,egsExtra[i]);
    for(int i=0;i<26;i++)add(egsCanDef[i].id,egsCanDef[i].label,egsCan[i]);
  }
  if(module==MOD_HZR||module==MOD_KI||module==MOD_EWM){
    if(module==MOD_HZR){
      const char *idsT[]={"hzOutside","hzCabin","hzEvap","hzOutlet","hzCoolant","hzSetRaw"};
      const char *labelsT[]={"Outside temperature","Cabin temperature","Evaporator temperature","Outlet temperature","Coolant temperature","Set-temperature encoding (raw)"};
      const char *idsS[]={"hzParking","hzAC","hzAuxHeat","hzIgnition","hzRecirc","hzResidual"};
      const char *labelsS[]={"Parking heater switch","A/C switch","Auxiliary heater switch","Ignition terminal 15","Recirculation switch","Residual heat switch"};
      const char *idsO[]={"hzDimmer","hzRpm","hzShutoff","hzEmergency","hzBooster","hzBlower","hzElecFan","hzPump","hzRecircValve","hzNight","hzClutch","hzWaterValve"};
      const char *labelsO[]={"Dimmer setting","Engine RPM via HVAC","Compressor shutoff","Emergency compressor shutoff","Booster heater command","Blower stage 1 command","Electric cooling fan command","Water pump command","Recirculation valve command","Night dimming command","Magnetic clutch command","Water-valve command percentage"};
      for(int i=0;i<6;i++){add(idsT[i],labelsT[i],hzTemp[i]);add(idsS[i],labelsS[i],hzSwitch[i]);}
      for(int i=0;i<12;i++)add(idsO[i],labelsO[i],hzStatus[i]);
    }
    if(module==MOD_EWM){for(int i=0;i<EWM_FIELD_COUNT;i++)add(ewmFieldDefs[i].id,ewmFieldDefs[i].label,ewmFields[i]);}
    if(module==MOD_KI){
      add("kiFuel","Fuel tank content",kiFuelLitres);add("kiOutside","Outside temperature",kiOutsideTemp);
      add("kiDimmer","Instrument dimmer",kiDimmer);add("kiSpeed","Cluster vehicle speed",kiSpeed);
      add("kiSender","Fuel sender resistance",kiSenderOhms);
    }
    for(int g=0;g<SHARED_GROUP_COUNT;g++){
      if(sharedLiveGroups[g].module!=(uint8_t)module)continue;
      SharedGroupData &d=sharedGroupData[g];
      for(int j=0;j<d.count;j++){
        String id="g"+hex2(sharedLiveGroups[g].service)+hex2(sharedLiveGroups[g].a)+
          (sharedLiveGroups[g].len==3?hex2(sharedLiveGroups[g].b):String(""))+"_b"+String(j);
        String label=String(sharedLiveGroups[g].label)+" · data byte "+String(j)+" (raw decimal)";
        add(id.c_str(),label.c_str(),d.bytes[j]);
      }
    }
  }
}
void historyObserveSensors(){
  forEachSensor([](const char *id,const char *,const ValueState &v){historyObserve(id,v);});
}
struct SensorPacket {char data[2048];size_t size=0;bool ok=true;};
static SensorPacket sensorPacket;
static uint32_t sensorSnapshotMs=0;
void sensorPacketSink(const char*data,size_t len,void*ctx){
  SensorPacket &packet=*(SensorPacket*)ctx;
  if(!packet.ok)return;
  if(len>sizeof(packet.data)-packet.size){packet.ok=false;return;}
  memcpy(packet.data+packet.size,data,len);packet.size+=len;
}
void sensorItemWrite(BoundedJson &out,const char *id,const char *label,const ValueState &v){
  const uint32_t ms=sensorSnapshotMs;
  out.raw("{\"id\":");out.string(id);
  out.raw(",\"label\":");out.string(label);
  out.raw(",\"value\":");out.string(v.text.c_str());
  out.raw(",\"unit\":");out.string(v.unit.c_str());
  out.raw(",\"valid\":");out.integer(v.valid?1:0);
  out.raw(",\"sampleMs\":");out.integer(v.updatedMs);
  out.raw(",\"ageMs\":");out.integer(v.valid?(uint32_t)(ms-v.updatedMs):0);
  out.raw(",\"stale\":");out.integer((!v.valid||(uint32_t)(ms-v.updatedMs)>24000)?1:0);
  out.raw(",\"state\":");
  String state=activeModule==MOD_ENGINE?engineHealth(id,v,ms):String((!v.valid||(uint32_t)(ms-v.updatedMs)>24000)?"stale":"neutral");
  out.string(state.c_str());
  out.raw(",\"expected\":");
  String expected=activeModule==MOD_ENGINE?engineExpected(id):String("");
  out.string(expected.c_str());out.raw("}");
}
uint32_t sensorHttpRequests=0,sensorHttpMaxMs=0,sensorHttpSlow=0,sensorHttpFailed=0;
void sensorsSend(){
  const uint32_t started=millis();sensorSnapshotMs=started;
  ++sensorHttpRequests;
  const uint8_t module=(uint8_t)activeModule;
  const String header="{\"module\":\""+jsonEscape(moduleName(activeModule))+"\",\"moduleId\":"+String(module)+",\"uptimeMs\":"+String(started)+",\"items\":[";
  web.sendHeader("Cache-Control","no-store");
  web.setContentLength(CONTENT_LENGTH_UNKNOWN);
  web.send(200,"application/json","");
  web.sendContent(header);
  size_t cursor=0;
  bool ok=true;
  for(;;){
    sensorPacket.size=0;sensorPacket.ok=true;
    size_t emitted=0,index=0;
    BoundedJson out(sensorPacketSink,&sensorPacket);
    forEachSensor([&](const char *id,const char *label,const ValueState &v){
      if(index++<cursor||emitted==4)return;
      if(cursor+emitted)out.raw(",");
      sensorItemWrite(out,id,label,v);
      emitted++;
    });
    out.flush();
    if(!sensorPacket.ok||(uint8_t)activeModule!=module){ok=false;break;}
    if(!emitted)break;
    web.sendContent(sensorPacket.data,sensorPacket.size);
    cursor+=emitted;
  }
  web.sendContent(ok?"]}": "],\"error\":\"Sensor packet exceeded bound or module changed\"}");
  web.sendContent("");
  if(!ok)++sensorHttpFailed;
  const uint32_t elapsed=millis()-started;
  if(elapsed>sensorHttpMaxMs)sensorHttpMaxMs=elapsed;
  if(elapsed>1000)++sensorHttpSlow;
}
String moduleStatusJson(){String s="{";s+="\"firmware\":\""+String(FIRMWARE_VERSION)+"\",";s+="\"loopStackMinimumBytes\":"+String(uxTaskGetStackHighWaterMark(nullptr))+",";s+="\"uptimeMs\":"+String(millis())+",\"resetReasonCode\":"+String((int)esp_reset_reason())+",\"freeHeap\":"+String(ESP.getFreeHeap())+",\"minFreeHeap\":"+String(ESP.getMinFreeHeap())+",\"maxAllocHeap\":"+String(ESP.getMaxAllocHeap())+",";s+="\"sensorHttpRequests\":"+String(sensorHttpRequests)+",\"sensorHttpMaxMs\":"+String(sensorHttpMaxMs)+",\"sensorHttpSlow\":"+String(sensorHttpSlow)+",\"sensorHttpFailed\":"+String(sensorHttpFailed)+",\"loopHeartbeatMs\":"+String(lastMainLoopMs)+",";s+="\"module\":\""+jsonEscape(moduleName(activeModule))+"\",";s+="\"moduleId\":"+String((int)activeModule)+",";s+="\"engineLink\":{\"requests\":"+String(engineLink.requests)+",\"failures\":"+String(engineLink.failures)+",\"sessionLosses\":"+String(engineLink.sessionLosses)+",\"scheduledVisits\":"+String(engineLink.visits)+",\"lastFailureAgoMs\":"+String(engineLink.lastFailureMs?millis()-engineLink.lastFailureMs:0)+",\"lastLossAgoMs\":"+String(engineLink.lastLossMs?millis()-engineLink.lastLossMs:0)+",\"lastFailure\":\""+jsonEscape(engineLink.lastFailure)+"\"},";s+="\"secondKline\":{\"supported\":"+String(auxSupported(MOD_EGS)?"true":"false")+",\"active\":"+String(auxActive()?"true":"false")+",\"visits\":"+String(auxLink.visits)+",\"failures\":"+String(auxLink.failures)+",\"lastModule\":\""+jsonEscape(moduleName(auxLink.lastModule))+"\",\"lastVisitAgoMs\":"+String(auxLink.lastVisitMs?millis()-auxLink.lastVisitMs:0)+"},";s+="\"address\":\"0x"+hex2(activeEcuAddr)+"\",";s+="\"obdPin\":"+String(moduleObdPin(activeModule))+",";int ri=relayIndexForModule(activeModule);s+="\"relay\":"+String(ri>=0?ri+1:0)+",";s+="\"relayGpio\":"+String(ri>=0?RX_PIN:255)+",";s+="\"connected\":"+String(diagnosticSession?1:0)+",";s+="\"polling\":"+String(livePolling?1:0)+",";s+="\"busy\":"+String(busy?1:0)+",";s+="\"status\":\""+jsonEscape(scannerStatus)+"\",";s+="\"error\":\""+jsonEscape(lastError)+"\",";s+="\"variant\":\""+jsonEscape(activeModule==MOD_EGS?egsVariantId:activeModule==MOD_ABS?(absKm20?"ABSR_5_7_KM20":"Unknown"):"")+"\",";s+="\"variantRaw\":\""+jsonEscape(activeModule==MOD_EGS?egsVariantRaw:activeModule==MOD_ABS?absPartId:"")+"\",";s+="\"identRaw\":\""+jsonEscape(activeModule==MOD_EGS?egsIdentRaw:"")+"\",";s+="\"wifi\":\""+jsonEscape(WiFi.status()==WL_CONNECTED?WiFi.localIP().toString():WiFi.softAPIP().toString())+"\"";s+="}";return s;}
