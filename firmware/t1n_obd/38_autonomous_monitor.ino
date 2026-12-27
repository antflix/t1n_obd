// Read-only autonomous logger. Four physical K-line channels share ONE UART:
// sessions are time-sliced; engine is intentionally prioritized.
// No actuator commands, DTC clearing or unverified DTC services are issued.
#include <Preferences.h>
#include <ctype.h>
#include <time.h>
#include "monitor_dtc_diff.h"
#include "fault_inbox.h"
bool pointerOwns();
extern uint32_t lastDtcScanMs; // defined in 90_setup.ino

struct MonModule {
  uint32_t connects=0,failures=0,recentWrites=0,lastConnectionMs=0;
  uint32_t lastDtcEpoch=0,lastDtcUptimeMs=0;
  uint32_t acceptedDtcScan=0;  // RAM only; zero means no accepted scan this boot.
  bool dtcBaseline=false;
  uint8_t dtcCount=0;
  uint16_t codes[32]={};
  uint8_t statuses[32]={};
  DtcSubFault details[32];
};
static MonModule monModules[6];
static bool monOwnSession=false;
static uint32_t monStartMs=0,monRetryMs=0;
static uint32_t monEgsDue=0,monHzrDue=0;
static ModuleId monTarget=MOD_ENGINE;
static uint32_t monDtcEvents=0,monLastClockLogMs=0;
static String monLastError="";
static FaultInbox faultInbox;
static String faultInboxError="";
static bool faultInboxDirty=false;
bool faultInboxSave(){
 Preferences p;if(!p.begin("t1nnotices",false)){faultInboxError="Cannot save unread fault alerts";return false;}
 bool ok=p.putBytes("inbox",&faultInbox,sizeof(faultInbox))==sizeof(faultInbox);p.end();
 faultInboxDirty=!ok;faultInboxError=ok?"":"Cannot save unread fault alerts";return ok;
}
void faultInboxLoad(){
 Preferences p;if(!p.begin("t1nnotices",true))return;
 size_t length=p.getBytesLength("inbox");
 if(length){if(length!=sizeof(faultInbox)||p.getBytes("inbox",&faultInbox,sizeof(faultInbox))!=sizeof(faultInbox)||!faultInbox.valid()){faultInbox=FaultInbox{};faultInboxError="Unread fault alert storage is invalid";}}
 p.end();
}
bool faultAcknowledge(uint32_t id){
 for(uint32_t i=0;i<faultInbox.count;i++)if(faultInbox.items[i].id==id){
  FaultNotice previous=faultInbox.items[i];
  faultInbox.remove(id);
  if(faultInboxSave())return true;
  for(uint32_t j=faultInbox.count;j>i;j--)faultInbox.items[j]=faultInbox.items[j-1];
  faultInbox.items[i]=previous;faultInbox.count++;return false;
 }
 return true; // Already acknowledged by another display.
}

void monitorPersistedSample(uint8_t mod){
  if(mod<6)monModules[mod].recentWrites++;
}
void monitorLog(const String &type,ModuleId mod,const String &detail){
  if(!storeReady())return;
  File f=store().open("/t1nlogs/monitor_events.csv","a");
  if(!f){monLastError="Cannot append monitor events to storage";return;}
  const uint32_t t=historyNow();
  f.print(t);f.print(',');f.print(millis());f.print(',');
  f.print((int)mod);f.print(',');f.print(type);f.print(',');
  // bounded, single-line output. Do not log private configuration data.
  String safe=detail.substring(0,95);
  safe.replace(",",";");safe.replace("\r"," ");safe.replace("\n"," ");
  f.println(safe);f.flush();f.close();
}
String monitorEncodeDtc(const MonModule &m){
  String s="2:";s.reserve(450);
  for(uint8_t i=0;i<m.dtcCount;i++){
    const DtcSubFault &d=m.details[i];char item[15];
    snprintf(item,sizeof(item),"%04X%02X%02X%02X%02X%02X",m.codes[i],m.statuses[i],d.kind,d.value,d.state,d.nrc);s+=item;
  }
  return s;
}
void monitorLoadDtcSnapshots(){
  Preferences p;if(!p.begin("t1ndtc",true))return;
  for(uint8_t mod:{0,2}){
    String raw=p.getString(mod==0?"cr2":"egs","");
    if(!raw.startsWith("2:")||(raw.length()-2)%14||raw.length()>450)continue;
    bool valid=true;for(size_t i=2;i<raw.length();i++)if(!isxdigit((unsigned char)raw[i]))valid=false;
    if(!valid)continue;
    MonModule &m=monModules[mod];m.dtcCount=(raw.length()-2)/14;
    for(uint8_t i=0;i<m.dtcCount;i++){
      size_t at=2+i*14;
      m.codes[i]=(uint16_t)strtoul(raw.substring(at,at+4).c_str(),nullptr,16);
      m.statuses[i]=(uint8_t)strtoul(raw.substring(at+4,at+6).c_str(),nullptr,16);
      uint8_t fields[4];for(uint8_t j=0;j<4;j++)fields[j]=(uint8_t)strtoul(raw.substring(at+6+j*2,at+8+j*2).c_str(),nullptr,16);
      m.details[i]={fields[0],fields[1],fields[2],fields[3]};
      if(fields[0]>DTC_EGS_SYMPTOM||fields[2]>DTC_DETAIL_UNSUPPORTED||
         (fields[2]==DTC_DETAIL_OK&&fields[0]!=(mod==0?DTC_CR2_MASK:DTC_EGS_SYMPTOM)))valid=false;
    }
    if(!valid){m.dtcCount=0;continue;}
    m.dtcBaseline=true;m.lastDtcEpoch=p.getUInt(mod==0?"cr2time":"egstime",0);
  }
  p.end();
}
void monitorSaveDtcSnapshot(uint8_t mod){
  Preferences p;if(!p.begin("t1ndtc",false))return;
  p.putString(mod==0?"cr2":"egs",monitorEncodeDtc(monModules[mod]));
  p.putUInt(mod==0?"cr2time":"egstime",monModules[mod].lastDtcEpoch);p.end();
}
bool monitorDtcEvent(uint8_t mod,uint16_t code,uint8_t status,const char *change,const DtcSubFault &detail){
  if(!storeReady()){
    monLastError="Cannot persist DTC changes: no storage";
    return false;
  }
  File f=store().open("/t1nlogs/dtc_events.csv","a");
  if(!f){monLastError="DTC event log open failed";return false;}
  size_t before=f.size();
  const uint32_t epoch=historyNow();
  f.print(epoch);f.print(',');f.print(millis());f.print(',');
  f.print(mod);f.print(',');f.print(change);f.print(',');
  char raw[15];snprintf(raw,sizeof(raw),"%04X%02X%02X%02X%02X%02X",code,status,detail.kind,detail.value,detail.state,detail.nrc);
  f.println(raw);f.flush();
  bool okay=f.size()>before;
  f.close();
  if(okay){monDtcEvents++;return true;}
  monLastError="DTC event log write failed";
  return false;
}
uint32_t monitorDtcSnapshot(uint8_t mod,const uint16_t *codes,const uint8_t *statuses,uint8_t count,const DtcSubFault *details){
  if((mod!=0&&mod!=2)||count>32||(count&&(!codes||!statuses||!details)))return 0;
  MonModule &m=monModules[mod];
  MonitorDtcItem previous[32],current[32];
  for(uint8_t j=0;j<m.dtcCount;j++)previous[j]={m.codes[j],m.statuses[j],m.details[j]};
  for(uint8_t i=0;i<count;i++){
    current[i]={codes[i],statuses[i],details[i]};
    // Retain the last verified value for change detection across a failed
    // optional detail read. Its current state remains failed/unknown and the
    // API returns value:null, so it cannot be presented as a current subtype.
    if(details[i].state!=DTC_DETAIL_OK)for(uint8_t j=0;j<m.dtcCount;j++)if(m.codes[j]==codes[i]&&m.details[j].kind){
      current[i].detail.kind=m.details[j].kind;current[i].detail.value=m.details[j].value;break;
    }
  }
  MonitorDtcChange events[64];
  size_t n=monitorDiffDtc(previous,m.dtcCount,m.dtcBaseline,
                          current,count,events,64);
  bool changed=!m.dtcBaseline || count!=m.dtcCount || n!=0;
  for(uint8_t i=0;i<count&&!changed;i++){
    bool same=false;for(uint8_t j=0;j<m.dtcCount;j++)if(m.codes[j]==codes[i]&&m.statuses[j]==statuses[i]&&dtcDetailEqual(m.details[j],current[i].detail)){same=true;break;}
    if(!same)changed=true;
  }
  bool allEventsSaved=true;
  for(size_t i=0;i<n;i++){
    const char *kind=events[i].kind==MON_DTC_NEW?"NEW":
                     events[i].kind==MON_DTC_STATUS_CHANGED?"STATUS_CHANGED":
                     events[i].kind==MON_DTC_NOT_REPORTED?"NOT_REPORTED":
                     events[i].kind==MON_DTC_SUBFAULT_CHANGED?"SUBFAULT_CHANGED":"BASELINE";
    if(!monitorDtcEvent(mod,events[i].code,events[i].status,kind,events[i].detail))
      allEventsSaved=false;
  }
  bool noticesChanged=false,noticesFull=false;
  for(size_t i=0;i<n;i++)if(events[i].kind==MON_DTC_NEW&&!faultInbox.find(mod,events[i].code)){
    if(!faultInbox.add(mod,events[i].code,events[i].status,events[i].detail,historyNow())){
      noticesFull=true;allEventsSaved=false;
    }else{noticesChanged=true;faultInboxDirty=true;}
  }
  if((noticesChanged||faultInboxDirty)&&!faultInboxSave())allEventsSaved=false;
  if(noticesFull)faultInboxError="Unread fault alerts full; open alerts to acknowledge them";
  // Keep previous successful baseline if an event could not be persisted;
  // the next ECU scan can retry rather than silently losing a new fault.
  if(!allEventsSaved)return 0;
  m.dtcCount=count;
  for(uint8_t i=0;i<count;i++){m.codes[i]=codes[i];m.statuses[i]=statuses[i];m.details[i]=current[i].detail;}
  m.dtcBaseline=true;
  m.lastDtcUptimeMs=millis();m.lastDtcEpoch=historyNow();
  if(changed)monitorSaveDtcSnapshot(mod);
  // Advance even when the codes did not change: future freeze frames can
  // change without a new DTC. Never stamp a rejected or boot-restored list.
  if(++m.acceptedDtcScan==0)++m.acceptedDtcScan;
  return m.acceptedDtcScan;
}
void monitorBegin(){
  monitorLoadDtcSnapshots();
  faultInboxLoad();
  uint32_t now=millis();
  monRetryMs=now+1000UL;monEgsDue=now+240000UL;
  monHzrDue=now+900000UL;
}

void monitorStart(ModuleId mod){
#ifdef T1N_ABS_OFF_QUALIFICATION
  if(absQualificationOwnsUart())return;
#endif
  // Never switch during an active diagnostic/test operation.
  if(busy||hzrFanOverrideActive||pointerOwns())return;
  if(diagnosticSession)disconnectCurrentModule();
  requestedModule=mod;
  bool ok=connectModule(mod);
  uint32_t now=millis();
  if(!ok){
    monModules[(uint8_t)mod].failures++;
    monLastError=lastError;
    monitorLog("CONNECT_FAILED",mod,lastError);
    // A failed secondary visit must not leave the engine offline for 30 s.
    monTarget=MOD_ENGINE;
    monRetryMs=now+(mod==MOD_ENGINE?30000UL:1000UL);
    monOwnSession=false;
    return;
  }
  monTarget=mod;monOwnSession=true;monStartMs=now;monLastError="";
  MonModule &m=monModules[(uint8_t)mod];
  m.connects++;m.lastConnectionMs=now;
  monitorLog("CONNECTED",mod,moduleName(mod));
  if(mod==MOD_ABS)absProbeRun();  // 37_abs_fault_probe.ino: the only reason to visit the ABS
  if(mod==MOD_ENGINE||mod==MOD_EGS){
    // Only previously verified service 18 paths are used.
    dtcDetailBeginSession((uint8_t)mod);readDTCs();lastDtcScanMs=millis();
  }
}
// A scheduled check on the auxiliary K-line session; the engine keeps running.
void monitorBeside(ModuleId mod,uint32_t limitMs){
  MonModule &m=monModules[(uint8_t)mod];
  if(auxStart(mod,limitMs)){
    m.connects++;m.lastConnectionMs=millis();
    monitorLog("CONNECTED",mod,moduleName(mod)+String(" (second K-line)"));
  } else {
    m.failures++;
    monitorLog("CONNECT_FAILED",mod,"second K-line: "+lastError);
  }
}
void monitorTick(){
#ifdef T1N_ABS_OFF_QUALIFICATION
  if(absQualificationOwnsUart())return;
#endif
  // A heartbeat records whether real UTC was available when monitoring ran.
  // The clock API clearly marks hard power-loss recovery as unsupported.
  if(storeReady() && millis()-monLastClockLogMs>=300000UL){
    monLastClockLogMs=millis();
    monitorLog("CLOCK",monTarget,
      String("epoch=")+historyNow()+";source="+historyClockJson());
  }
  if(busy||hzrFanOverrideActive||pointerOwns())return;
  if(absProbeTick())return;
  uint32_t now=millis();
  if(!diagnosticSession){
    // A dropped session is not a clean scheduled disconnect. Back off
    // instead of retrying on every 2-ms loop iteration.
    if(monOwnSession){
      monModules[(uint8_t)monTarget].failures++;
      monitorLog("SESSION_LOST",monTarget,lastError);
      monOwnSession=false;
      monTarget=MOD_ENGINE;
      // Reconnect quickly: a brief engine dropout should cost seconds, not 10 s.
      monRetryMs=now+3000UL;
    }
    if((int32_t)(now-monRetryMs)>=0)monitorStart(monTarget);
    return;
  }
  if(activeModule!=monTarget)return;
  if(activeModule!=MOD_ENGINE){
    uint32_t limit=activeModule==MOD_EGS?12000UL:8000UL;
    if(now-monStartMs>=limit)monitorStart(MOD_ENGINE);
    return;
  }
  // With a second UART (21_kline_context.ino) the transmission stays connected
  // beside the engine for live gear and fluid temperature, its faults re-read
  // every 4 minutes. Every 15 minutes it pauses about 8 s for the climate check
  // on the same UART. A transmission that does not answer is retried every 30 s.
  // A board without the HVAC/cluster channel (R12) skips the climate check.
  const bool hvacWired=moduleWired(MOD_HZR);
  const bool beside=auxSupported(MOD_EGS)&&(!hvacWired||auxSupported(MOD_HZR));
  if(beside){
    static uint32_t egsRetryAt=0;
    if(now-monStartMs<5000UL)return;
    const bool hvacDue=hvacWired&&(int32_t)(now-monHzrDue)>=0&&now-monStartMs>=120000UL;
    if(auxActive()){
      if(auxModule()!=MOD_EGS)return;
      if(hvacDue)auxStop("climate check");
      else if((int32_t)(now-monEgsDue)>=0){monEgsDue=now+240000UL;auxReadFaults();}
      return;
    }
    if(hvacDue){monHzrDue=now+900000UL;monitorBeside(MOD_HZR,8000UL);return;}
    if((int32_t)(now-egsRetryAt)>=0){
      monitorBeside(MOD_EGS,0);monEgsDue=now+240000UL;  // connecting reads its faults
      if(!auxActive())egsRetryAt=now+30000UL;
    }
    return;
  }
  // At least 120 s engine duty before any intermittent diagnostic window.
  if(now-monStartMs<120000UL)return;
  // Without it, each visit pauses engine data for about 15 s. A trend chart
  // open on the touchscreen means someone is watching the engine, so hold
  // visits while it stays open, for at most 15 minutes at a time.
  static uint32_t monDeferSince=0;
  const LiveFocus focus=liveFocusRead();
  if(focus.actual&&int32_t(focus.until-now)>0){
    if(!monDeferSince)monDeferSince=now?now:1;
    if(now-monDeferSince<900000UL)return;
  } else monDeferSince=0;
  if((int32_t)(now-monEgsDue)>=0){
    monEgsDue=now+240000UL;monDeferSince=0;
    engineLink.visits++;monitorStart(MOD_EGS);
    return;
  }
  if(hvacWired&&(int32_t)(now-monHzrDue)>=0){
    monHzrDue=now+900000UL;monDeferSince=0;
    engineLink.visits++;monitorStart(MOD_HZR);
    return;
  }
}
String monitorStatusJson(){
  String s=String("{\"enabled\":true")
#ifdef T1N_ABS_OFF_QUALIFICATION
    +",\"owner\":\""+String(absQualificationOwnsUart()?"abs-off-qualification":"autonomous")+"\""
#endif
    +",\"active\":"+String(monOwnSession?"true":"false")
    +",\"target\":"+String((int)monTarget)
    +",\"clock\":"+historyClockJson()
    +",\"dtcEventsSinceBoot\":"+String(monDtcEvents)
    +",\"error\":\""+jsonEscape(monLastError)+"\",\"modules\":[";
  const uint8_t ids[4]={0,2,1,3};
  for(int i=0;i<4;i++){
    if(i)s+=",";
    uint8_t id=ids[i];const MonModule &m=monModules[id];
    s+="{\"id\":"+String(id)+",\"name\":\""+jsonEscape(moduleName((ModuleId)id))+"\""
      +",\"connects\":"+String(m.connects)+",\"failures\":"+String(m.failures)
      +",\"historyWrites\":"+String(m.recentWrites)
      +",\"lastConnectionUptimeMs\":"+String(m.lastConnectionMs)
      +",\"dtcSupported\":"+String((id==0||id==2)?"true":"false")
      +",\"dtcBaseline\":"+String(m.dtcBaseline?"true":"false")
      +",\"dtcLastEpoch\":"+String(m.lastDtcEpoch)
      +",\"dtcLastUptimeMs\":"+String(m.lastDtcUptimeMs)
      +",\"dtcCount\":"+String(m.dtcCount)+"}";
  }
  return s+"]}";
}

// Non-vehicle self-test: exercise each module's namespaced checksummed record on the
// mounted card, then remove temporary files. This never invents ECU samples.
bool monitorStorageSelfTest(String &report){
  if(!storeReady()||!hReady){
    report="History storage unavailable";return false;
  }
  if(busy||diagnosticSession){
    report="Disconnect ECU before storage self-test";return false;
  }
  const uint8_t modules[]={0,2,1,3};
  for(uint8_t mod:modules){
    String label="/.module"+String(mod)+".test";
    String path=historyPath(label.c_str());
    store().remove(path);
    // Exercise exactly the same SD File modes and CRC routines as real
    // history journals: append twice, wrap and overwrite an existing slot.
    HistoryRing ring={label.c_str(),2};
    bool ok=true;
    for(uint32_t step=0;step<3;step++){
      HistoryRecord record=historyMake(historyKey(mod,"storage-selftest"),
        1760000000UL+step,mod+step,mod+step,mod+step,1);
      record.serial=step+1;
      if(!historyWrite(ring,ring.next,record,true)){ok=false;break;}
    }
    HistoryRecord check={};
    if(ok){
      ok=ring.used==2 && ring.next==1 &&
        historyRead(ring,0,check) && check.serial==3 &&
        check.key==historyKey(mod,"storage-selftest");
    }
    File file=store().open(path,FILE_READ);
    if(ok)ok=file&&file.size()==2*sizeof(HistoryRecord);
    if(file)file.close();
    store().remove(path);
    if(!ok){
      report="CRC append/overwrite/readback failed for module "+String(mod);
      return false;
    }
  }
  report="4/4 modules verified actual CRC ring append, wrap, overwrite and readback";
  return true;
}

bool monitorDtcSelfTest(String &report){
  // Pure in-memory comparison only: does NOT touch ECU, SD journals or NVS.
  MonitorDtcItem oldRecords[2]={{0x1187,0x60},{0x1401,0x20}};
  MonitorDtcItem reordered[2]={{0x1401,0x20},{0x1187,0x60}};
  MonitorDtcItem changed[2]={{0x1187,0x40},{0x1401,0x20}};
  MonitorDtcItem added[3]={{0x1187,0x60},{0x1401,0x20},{0x1612,0x40}};
  MonitorDtcItem removed[1]={{0x1401,0x20}};
  MonitorDtcChange output[64]={};
  bool ok=monitorDiffDtc(oldRecords,2,false,oldRecords,2,output,64)==2
    &&output[0].kind==MON_DTC_BASELINE
    &&monitorDiffDtc(oldRecords,2,true,reordered,2,output,64)==0;
  size_t n=monitorDiffDtc(oldRecords,2,true,changed,2,output,64);
  ok=ok&&n==1&&output[0].kind==MON_DTC_STATUS_CHANGED;
  n=monitorDiffDtc(oldRecords,2,true,added,3,output,64);
  ok=ok&&n==1&&output[0].kind==MON_DTC_NEW;
  n=monitorDiffDtc(oldRecords,2,true,removed,1,output,64);
  ok=ok&&n==1&&output[0].kind==MON_DTC_NOT_REPORTED;
  report=ok?"DTC baseline, reordering, new, changed and no-longer-reported: PASS (synthetic, no ECU access)"
    :"DTC comparison failed on ESP32";
  return ok;
}
