// Two K-line sessions at once (P4 only). Each module has its own TLIN1027
// transceiver, so only the UART was shared. The engine keeps the primary
// context on UART2. Scheduled transmission and climate checks run in an
// auxiliary context on UART3 over their own transceiver, one transaction at a
// time between engine polls, so the engine session is never closed for them.
//
// The existing session code works on globals (activeModule, diagnosticSession,
// KL, TX_PIN, ...). A context swap exchanges those globals with the parked
// copy; nothing else changes. Only the main loop swaps, and only while no
// transaction is running, so web handlers and the display bridge always see
// the engine context.
#include <utility>
bool connectModule(ModuleId module);void livePollTick();void historyObserveSensors();uint32_t historyNow();

struct KContext {
  HardwareSerial *port=nullptr;
  bool uartAttached=false,cr2Connected=false,diagnosticSession=false,livePolling=false;
  uint32_t nextPollMs=0,lastGoodTrafficMs=0,p3ReadyAtMs=0;
  uint32_t egsIdentitySession=0;
  bool egsKnownSnapshotProfile=false;
  ModuleId activeModule=MOD_EGS,requestedModule=MOD_EGS;
  uint8_t activeEcuAddr=0x20,consecutiveRequestFailures=0,keepaliveMisses=0;
  int txPin=-1,rxPin=-1,selectedKline=-1;
  String scannerStatus="DISCONNECTED",lastError="";
};
static KContext kParked;          // whichever context is not loaded
static bool kAuxLoaded=false;     // the auxiliary context is loaded now
static bool kAuxActive=false;     // the auxiliary context owns a session
static uint32_t kAuxStartedMs=0,kAuxLimitMs=0,kAuxObservedMs=0;

struct AuxLinkStats { uint32_t visits=0,failures=0,lastVisitMs=0; ModuleId lastModule=MOD_EGS; };
AuxLinkStats auxLink;

static void kSwap(){
  bool attached=uartAttached;std::swap(attached,kParked.uartAttached);uartAttached=attached;
  std::swap(klPort,kParked.port);
  std::swap(cr2Connected,kParked.cr2Connected);std::swap(diagnosticSession,kParked.diagnosticSession);
  std::swap(livePolling,kParked.livePolling);std::swap(nextPollMs,kParked.nextPollMs);
  std::swap(lastGoodTrafficMs,kParked.lastGoodTrafficMs);std::swap(p3ReadyAtMs,kParked.p3ReadyAtMs);
  std::swap(activeModule,kParked.activeModule);std::swap(requestedModule,kParked.requestedModule);
  std::swap(activeEcuAddr,kParked.activeEcuAddr);
  std::swap(egsIdentitySession,kParked.egsIdentitySession);
  std::swap(egsKnownSnapshotProfile,kParked.egsKnownSnapshotProfile);
  std::swap(consecutiveRequestFailures,kParked.consecutiveRequestFailures);
  std::swap(keepaliveMisses,kParked.keepaliveMisses);
  std::swap(TX_PIN,kParked.txPin);std::swap(RX_PIN,kParked.rxPin);std::swap(selectedKline,kParked.selectedKline);
  std::swap(scannerStatus,kParked.scannerStatus);std::swap(lastError,kParked.lastError);
  kAuxLoaded=!kAuxLoaded;
}
// Channel owned by the parked context's live UART; channel idling skips it.
int kReservedChannel(){
  return kParked.uartAttached||kParked.diagnosticSession?kParked.selectedKline:-1;
}
// True when the parked context holds a live session with this module.
bool kParkedHas(ModuleId m){return kParked.diagnosticSession&&kParked.activeModule==m;}

bool auxSupported(ModuleId m){
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(!kParked.port&&!kAuxLoaded)return false;
  const int idx=relayIndexForModule(m);
  return m!=MOD_ENGINE&&m!=MOD_ABS&&idx>=0&&idx!=relayIndexForModule(MOD_ENGINE);
#else
  (void)m;return false;
#endif
}
bool auxActive(){return kAuxActive;}
// Module of the running auxiliary session (meaningful while auxActive()).
ModuleId auxModule(){return kAuxLoaded?activeModule:kParked.activeModule;}

// Connect a module on the auxiliary UART and read its faults, exactly as the
// scheduled visit did, without touching the engine session. limitMs 0 keeps
// the session until it is stopped or lost (the transmission while driving).
bool auxStart(ModuleId mod,uint32_t limitMs){
  if(kAuxActive||kAuxLoaded||busy||!auxSupported(mod))return false;
  kSwap();
  requestedModule=mod;
  const bool ok=connectModule(mod);
  if(ok){
    if(mod==MOD_EGS){dtcDetailBeginSession((uint8_t)mod);readDTCs();}
    kAuxActive=true;kAuxStartedMs=millis();kAuxLimitMs=limitMs;kAuxObservedMs=0;
    auxLink.visits++;auxLink.lastVisitMs=millis();auxLink.lastModule=mod;
  } else {
    auxLink.failures++;
    if(uartAttached){KL.end();uartAttached=false;}
  }
  kSwap();
  return ok;
}
void auxStop(const char *why){
  if(!kAuxActive||kAuxLoaded)return;
  kSwap();
  if(diagnosticSession)disconnectCurrentModule();
  else if(uartAttached){KL.end();uartAttached=false;}
  if(why&&why[0])activity(String("Auxiliary K-line session ended: ")+why);
  kAuxActive=false;
  kSwap();
}
// One auxiliary step per main-loop pass: a DTC detail read or a live poll.
void auxTick(){
  if(!kAuxActive||kAuxLoaded||busy)return;
  kSwap();
  const uint32_t now=millis(),age=now-kAuxStartedMs;
  // Let a started fault-detail scan finish, within 20 s of extra time.
  const bool scanOpen=dtcScan.pending&&dtcScan.module==(uint8_t)activeModule;
  const bool expired=kAuxLimitMs&&age>=kAuxLimitMs&&(!scanOpen||age>=kAuxLimitMs+20000UL);
  if(!diagnosticSession||expired){
    if(!diagnosticSession)activity(moduleName(activeModule)+" second K-line session lost: "+lastError);
    if(diagnosticSession)disconnectCurrentModule();
    else if(uartAttached){KL.end();uartAttached=false;}
    kAuxActive=false;
    kSwap();
    return;
  }
  dtcDetailTick();
  livePollTick();
  if(diagnosticSession&&livePolling&&now-kAuxObservedMs>=1000&&historyNow()){kAuxObservedMs=now;historyObserveSensors();}
  kSwap();
}
// Re-read the auxiliary module's faults (a kept transmission session).
bool auxReadFaults(){
  if(!kAuxActive||kAuxLoaded||busy)return false;
  kSwap();
  bool ok=false;
  if(diagnosticSession&&!dtcScan.pending){dtcDetailBeginSession((uint8_t)activeModule);ok=readDTCs();}
  kSwap();
  return ok;
}
// Make sure the auxiliary context holds a session with this module (a
// transmission clear while it is between scheduled visits).
bool auxEnsure(ModuleId mod){
  if(kAuxActive)return auxModule()==mod;
  return auxStart(mod,60000);
}
// Clear the auxiliary module's stored faults (transmission: 14 FF 00, all
// groups), then read them back. One request; never retried.
bool auxClearFaults(String &error){
  if(!kAuxActive||kAuxLoaded||busy){error="K-line busy";return false;}
  kSwap();
  bool ok=false;
  if(diagnosticSession&&activeModule==MOD_EGS){
    if(dtcScan.pending)finishDtcScan();
    const uint8_t payload[]={0x14,0xFF,0x00};uint8_t r[256];size_t n=0;
    busy=true;const bool sent=sendKwpPayload(payload,sizeof(payload),r,n,1500);busy=false;
    const uint8_t *p=nullptr;size_t pn=0;
    if(!sent)error=lastError;
    else if(!responsePayload(r,n,p,pn)||pn<1)error="unreadable reply";
    else if(p[0]==0x7F&&pn>=3)error="module refused (NRC "+hex2(p[2])+")";
    else if(p[0]!=0x54)error="unexpected reply "+bytesHex(p,pn);
    else{ok=true;dtcDetailBeginSession((uint8_t)activeModule);readDTCs();}
  } else error="transmission session not open";
  kSwap();
  return ok;
}
void kContextBegin(){
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  kParked.port=&KLAux;
#endif
}
