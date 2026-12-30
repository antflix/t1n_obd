#if defined(CONFIG_IDF_TARGET_ESP32P4)
#include "operator_display_bridge.h"
#include "p4_display_test.h"
#include "p4_saved_trend_bridge.h"
#include "p4_lvgl_dashboard.h"
// Keep display bring-up and touch polling out of the diagnostic loop.
static void p4DisplayTestTask(void *) {
  p4DisplayTestBegin();
  if (!lcdReady) { vTaskDelete(nullptr); return; }
  if (!p4DashboardBegin()) { vTaskDelete(nullptr); return; }
  for (;;) {
    if (p4SleepRequested) { p4DashboardSleep(); p4SleepDone=true; for (;;) vTaskDelay(pdMS_TO_TICKS(1000)); }
    p4TouchRetryTick(); p4DashboardTick(); vTaskDelay(pdMS_TO_TICKS(20));
  }
}
#endif
uint32_t lastDtcScanMs=0,lastWifiRetryMs=0;
String wifiConfigSource="none";
// Event callback runs on the Wi-Fi task: only write plain scalar fields here.
volatile int wifiEventType=0,wifiReason=-1;
volatile uint32_t wifiStaConnectedEvents=0,wifiStaGotIpEvents=0,wifiStaDisconnectEvents=0,wifiApClientJoinEvents=0,wifiApClientLeaveEvents=0;
volatile uint32_t wifiLastEventMs=0;
uint32_t wifiConnectAttempts=0;
void wifiEventLog(WiFiEvent_t event,WiFiEventInfo_t info){
 wifiLastEventMs=millis();
 if(event==ARDUINO_EVENT_WIFI_STA_CONNECTED){++wifiStaConnectedEvents;wifiEventType=1;wifiReason=-1;}
 else if(event==ARDUINO_EVENT_WIFI_STA_GOT_IP){++wifiStaGotIpEvents;wifiEventType=2;wifiReason=-1;}
 else if(event==ARDUINO_EVENT_WIFI_STA_DISCONNECTED){++wifiStaDisconnectEvents;wifiReason=info.wifi_sta_disconnected.reason;wifiEventType=3;}
 else if(event==ARDUINO_EVENT_WIFI_AP_STACONNECTED){++wifiApClientJoinEvents;}
 else if(event==ARDUINO_EVENT_WIFI_AP_STADISCONNECTED){++wifiApClientLeaveEvents;}
}
String wifiLastEventText(){
 switch(wifiEventType){
 case 1:return "Associated with router; awaiting IP";
 case 2:return "Connected and IP acquired";
 case 3:return "Station disconnected";
 default:return "No station event received";
 }
}
String wifiDisconnectExplanation(){
 switch(wifiReason){
 case 2:return "Authentication expired (router did not complete authentication)";
 case 15:return "Four-way WPA handshake timed out";
 case 201:return "No matching access point found";
 case 202:return "Router rejected authentication";
 case 203:return "Association failed";
 case 204:return "Connection/handshake timed out";
 case -1:return "No disconnect reason recorded";
 default:return "Wi-Fi reason "+String(wifiReason);
 }
}
String wifiStatusName(wl_status_t st){
  switch(st){case WL_CONNECTED:return "Connected";case WL_NO_SSID_AVAIL:return "Network not found";case WL_CONNECT_FAILED:return "Authentication/connection failed";case WL_CONNECTION_LOST:return "Connection lost";case WL_DISCONNECTED:return "Disconnected";case WL_IDLE_STATUS:return "Connecting/idle";default:return "Status "+String((int)st);}
}
// No network is built in: the list comes from 91_wifi_networks.ino.
void applyWifiSettings(){ wifiLoadSaved(); }
String wifiDiagnosticsJson(){
  String s="{";
  s+="\"ssid\":\""+jsonEscape(wifiSSID)+"\",";
  s+="\"saved\":"+wifiSavedJson()+",";
  s+="\"source\":\""+jsonEscape(wifiConfigSource)+"\",";
  s+="\"status\":\""+wifiStatusName(WiFi.status())+"\",";
  s+="\"statusCode\":"+String((int)WiFi.status())+",";
  s+="\"stationIP\":\""+WiFi.localIP().toString()+"\",";
  s+="\"apIP\":\""+WiFi.softAPIP().toString()+"\",";
  s+="\"rssi\":"+String(WiFi.status()==WL_CONNECTED?WiFi.RSSI():0)+",";
  s+="\"passwordConfigured\":"+String(wifiPASS.length()?"true":"false")+",";
  s+="\"staConnectedEvents\":"+String(wifiStaConnectedEvents)+",";s+="\"staGotIpEvents\":"+String(wifiStaGotIpEvents)+",";s+="\"staDisconnectEvents\":"+String(wifiStaDisconnectEvents)+",";s+="\"apClientJoinEvents\":"+String(wifiApClientJoinEvents)+",";s+="\"apClientLeaveEvents\":"+String(wifiApClientLeaveEvents)+",";
  s+="\"passwordLength\":"+String(wifiPASS.length())+",";s+="\"lastEvent\":\""+jsonEscape(wifiLastEventText())+"\",";s+="\"disconnectReason\":"+String(wifiReason)+",";s+="\"disconnectExplanation\":\""+jsonEscape(wifiDisconnectExplanation())+"\",";s+="\"connectAttempts\":"+String(wifiConnectAttempts)+",";s+="\"eventAgeSeconds\":"+String((millis()-wifiLastEventMs)/1000);
  return s+"}";
}
String wifiPage(){
  return R"UI(<!doctype html><html><head><meta name="viewport" content="width=device-width,initial-scale=1"><title>T1N Wi-Fi</title><style>body{font:16px system-ui;background:#091423;color:#f2f6ff;max-width:620px;margin:auto;padding:22px}section{background:#152539;border:1px solid #33506e;border-radius:15px;padding:18px;margin-top:15px}input,button{font:inherit;padding:12px;margin:7px 0;border-radius:9px}input{width:100%;box-sizing:border-box}button{background:#2779e6;color:#fff;border:0}a{color:#9fcaff}pre{white-space:pre-wrap;overflow-wrap:anywhere}</style></head><body><a href="/">Back to scanner</a><h2>Van Wi-Fi connection</h2><section><pre id="status">Checking...</pre><button onclick="refresh()">Refresh status</button><button onclick="scan()">Scan nearby networks</button><pre id="scanOutput"></pre></section><section><h3>Change Wi-Fi credentials</h3><p>Add a network the scanner should join. It remembers up to 8 and joins the strongest one in range.</p><form action="/wifi/save" method="POST"><label>Wi-Fi network<input name="ssid" id="ssid" required maxlength="32"></label><label>Wi-Fi password<input name="password" type="password" maxlength="63" placeholder="Blank for an open network or to keep a saved password"></label><button type="submit">Save and reconnect</button></form></section><script>async function scan(){let p=document.querySelector("#scanOutput");p.textContent="Scanning...";try{let d=await(await fetch("/api/wifi/scan")).json();p.textContent=d.error?d.error:(d.networks.map(x=>x.ssid+" / "+x.rssi+" dBm / channel "+x.channel).join(String.fromCharCode(10))||"Scan completed: 0 networks");}catch(e){p.textContent="Wi-Fi scan error: "+String(e)}}async function refresh(){try{let d=await(await fetch('/api/wifi',{cache:'no-store'})).json();document.querySelector('#status').textContent='Network: '+d.ssid+'\nSource: '+d.source+'\nWi-Fi: '+d.status+' (code '+d.statusCode+')\nStation IP: '+d.stationIP+'\nSignal: '+d.rssi+' dBm\nPassword configured: '+d.passwordConfigured+' ('+d.passwordLength+' characters)\nAccess point: '+d.apIP+'\nLast event: '+d.lastEvent+'\nDisconnect reason: '+d.disconnectReason+' ('+d.disconnectExplanation+')'+'\nConnection attempts: '+d.connectAttempts+'\nEvent age: '+d.eventAgeSeconds+' seconds';document.querySelector('#ssid').value=d.ssid||'';}catch(e){document.querySelector('#status').textContent='Unable to retrieve status: '+e}}refresh();setInterval(refresh,4000)</script></body></html>)UI";
}

#include "operator_assets_generated.h"
void sendTextResponse(const String &text){
  web.setContentLength(text.length());
  web.send(200,"text/plain; charset=utf-8","");
  for(size_t at=0;at<text.length();at+=2048)
    web.sendContent(text.c_str()+at,min((size_t)2048,text.length()-at));
}
// Read-only CR2 identification, once per boot after its session connects.
static void engineIdentificationTick() {
  static const uint8_t ids[]={0x86,0x94,0x95,0x96,0x9e};
  static uint8_t index=0;
  if(index>=sizeof(ids)||activeModule!=MOD_ENGINE||!cr2Connected||!diagnosticSession||!livePolling||busy||dtcScan.pending) return;
  uint8_t request[]={0x1a,ids[index++]}, frame[256]; size_t length=0;
  busy=true;
  bool ok=sendKwpPayload(request,sizeof(request),frame,length,800);
  const uint8_t *payload=nullptr; size_t payloadLength=0;
  if(ok&&responsePayload(frame,length,payload,payloadLength)) activity("CR2 identification 1A "+hex2(request[1])+": "+bytesHex(payload,payloadLength));
  else activity("CR2 identification 1A "+hex2(request[1])+": no reply");
  busy=false;
}
#if defined(CONFIG_IDF_TARGET_ESP32P4)
// Touchscreen Wi-Fi setup: services p4_wifi_bridge.h from the main loop.
static void p4WifiService(){
  static p4wifi::View v{};static uint32_t scanStarted=0,lastPublish=0;static bool scanning=false;
  bool changed=false;
  p4wifi::Request r;
  if(p4WifiTake(r)){
    if(r.ask==p4wifi::Ask::Scan&&!scanning){
      const int16_t started=WiFi.scanNetworks(true,false);
      if(started==WIFI_SCAN_FAILED){WiFi.scanDelete();v.scan=p4wifi::Scan::Failed;snprintf(v.message,sizeof(v.message),"Scan failed. The radio may be busy reconnecting; try again.");}
      else {scanning=true;scanStarted=millis();v.scan=p4wifi::Scan::Running;v.message[0]=0;}
      changed=true;
    } else if(r.ask==p4wifi::Ask::Connect){
      String why;
      if(!wifiRememberAndJoin(String(r.ssid),String(r.password),"touchscreen",why))snprintf(v.message,sizeof(v.message),"%s",why.c_str());
      else snprintf(v.message,sizeof(v.message),"Saved. Connecting to %s...",r.ssid);
      changed=true;
    } else if(r.ask==p4wifi::Ask::Forget){
      if(wifiForget(String(r.ssid)))snprintf(v.message,sizeof(v.message),"Forgot %s.",r.ssid);
      else snprintf(v.message,sizeof(v.message),"%s was not saved.",r.ssid);
      changed=true;
    }
    p4wifi::wipe(r.password,sizeof(r.password));
  }
  if(scanning){
    const int16_t n=WiFi.scanComplete();
    if(n>=0){
      v.count=0;
      for(int i=0;i<n;i++)v.count=p4wifi::merge(v.networks,v.count,WiFi.SSID(i).c_str(),WiFi.RSSI(i),WiFi.encryptionType(i)==WIFI_AUTH_OPEN);
      WiFi.scanDelete();scanning=false;v.scan=p4wifi::Scan::Done;
      if(!v.count&&!wifiSavedCount())snprintf(v.message,sizeof(v.message),"No networks found. Move closer or try again.");
      changed=true;
    } else if(n==WIFI_SCAN_FAILED||millis()-scanStarted>20000){
      WiFi.scanDelete();scanning=false;v.scan=p4wifi::Scan::Failed;
      snprintf(v.message,sizeof(v.message),"Scan failed. The radio may be busy reconnecting; try again.");changed=true;
    }
  }
  if(!changed&&millis()-lastPublish<1000)return;
  lastPublish=millis();
  {
    uint8_t seen=0;
    for(int i=0;i<v.count;i++)if(v.networks[i].rssi>p4wifi::OutOfRange)seen=i+1;
    v.count=seen;
    for(int i=0;i<v.count;i++){const bool saved=wifiIsSaved(v.networks[i].ssid);if(saved!=v.networks[i].saved){v.networks[i].saved=saved;changed=true;}}
    for(int i=0;i<wifiSavedCount()&&v.count<p4wifi::MaxNetworks;i++){
      const char *name=wifiSavedName(i); bool listed=false;
      for(int j=0;j<v.count;j++)if(!strcmp(v.networks[j].ssid,name)){listed=true;break;}
      if(listed)continue;
      p4wifi::Network n{}; strncpy(n.ssid,name,32); n.rssi=p4wifi::OutOfRange; n.saved=true; v.networks[v.count++]=n;
    }
    static uint32_t savedShape=0; uint32_t shape=v.count;
    for(int i=0;i<v.count;i++)shape=shape*31+(v.networks[i].saved?1:0)+uint8_t(v.networks[i].ssid[0]);
    if(shape!=savedShape){savedShape=shape;changed=true;}
  }
  const bool connected=WiFi.status()==WL_CONNECTED;
  char ssid[33];snprintf(ssid,sizeof(ssid),"%s",wifiSSID.c_str());
  char ip[16];snprintf(ip,sizeof(ip),"%s",connected?WiFi.localIP().toString().c_str():"");
  if(connected!=v.connected||strcmp(ssid,v.ssid)||strcmp(ip,v.ip))changed=true;
  v.connected=connected;memcpy(v.ssid,ssid,sizeof(ssid));memcpy(v.ip,ip,sizeof(ip));
  if(changed)v.revision++;
  p4WifiPublish(v);
}
#endif
void setupRoutes(){
#if defined(CONFIG_IDF_TARGET_ESP32P4)
 const char* cacheHeaders[]={"If-None-Match"};
 web.collectHeaders(cacheHeaders,1);
 sessionCsvRoutes();
#endif
 driveLogRoutes();absProbeRoutes();selfUpdateRoutes();
#ifdef T1N_ABS_OFF_QUALIFICATION
 absQualificationRoutes();
#endif
 web.on("/api/alerts",HTTP_GET,criticalAlertsSend);
#if defined(CONFIG_IDF_TARGET_ESP32P4)
 web.on("/api/audio",HTTP_GET,audibleStatus);
 web.on("/api/audio",HTTP_POST,audibleAction);
#endif
 web.on("/api/alerts/ack",HTTP_POST,criticalAlertsAcknowledge);
 web.on("/api/warnings",HTTP_GET,deviationAlertsSend);dtcPackRoutes();
 // Automatic monitoring owns the UART, including between connection attempts.
 const char* manualRoutes[]={"/api/monitor/enable","/api/module/read","/api/relay/test","/api/shared-probe/run","/api/shared-probe/timing","/api/module/connect","/api/hzr/fan/status","/api/hzr/fan/on","/api/disconnect","/api/poll/start","/api/poll/stop","/api/dtc/read","/api/test","/api/test/actuator","/api/test/release","/config/save","/config/importlab","/config/defaults","/connect","/disconnect","/poll/start","/poll/stop","/dtc/read","/dtc/clear","/payload"};
 for(const char* path:manualRoutes)web.on(path,HTTP_POST,[]{
   web.send(409,"application/json","{\"ok\":false,\"code\":\"AUTOMATIC_MONITORING\",\"error\":\"Automatic monitoring owns diagnostics; manual commands are unavailable\"}");
 });


web.on("/api/sd/status",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",sdStatusJson());});
web.on("/api/sd/test",HTTP_POST,[]{String msg;bool ok=sdTestCard(msg);web.send(ok?200:409,"text/plain",msg);});
web.on("/api/sd/upload",HTTP_POST,sdUploadFinish,sdUploadChunk);
web.on("/api/sd/file",HTTP_GET,sdServeAssetDownload);
web.on("/api/history/latest",HTTP_GET,savedValuesSend);
web.on("/api/history/export",HTTP_GET,historyExportSend);
web.on("/api/monitor/faults",HTTP_GET,monitorFaultsSend);
web.on("/api/monitor/faults/ack",HTTP_POST,[]{
 String id=web.arg("id");
 if(!id.length()||id.length()>10){web.send(400,"application/json","{\"error\":\"Invalid notification id\"}");return;}
 for(size_t i=0;i<id.length();i++)if(!isdigit((unsigned char)id[i])){web.send(400,"application/json","{\"error\":\"Invalid notification id\"}");return;}
 unsigned long long value=strtoull(id.c_str(),nullptr,10);
 if(!value||value>UINT32_MAX){web.send(400,"application/json","{\"error\":\"Invalid notification id\"}");return;}
 bool ok=faultAcknowledge((uint32_t)value);
 web.send(ok?200:503,"application/json",ok?"{\"ok\":true}":"{\"error\":\"Cannot save fault acknowledgment; alert remains unread\"}");
});
web.on("/api/monitor/faults/clear",HTTP_POST,faultClearRequest);
web.on("/api/monitor/status",HTTP_GET,[]{
  web.sendHeader("Cache-Control","no-store");
  web.send(200,"application/json",monitorStatusJson());
});
web.on("/api/monitor/clock",HTTP_GET,[]{
  web.sendHeader("Cache-Control","no-store");
  web.send(200,"application/json",historyClockJson());
});
web.on("/api/monitor/selftest",HTTP_POST,[]{
  String result;
  bool ok=monitorStorageSelfTest(result);
  web.send(ok?200:409,"text/plain",result);
});
web.on("/api/monitor/dtc/selftest",HTTP_POST,[]{
  String result;
  bool ok=monitorDtcSelfTest(result);
  web.send(ok?200:500,"text/plain",result);
});

web.on("/api/power/status",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",ignitionSleepJson());});
web.on("/api/hardware/lines",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",klineLogicJson());});
// Legacy blower button delegates to the same bounded job; no duplicate runner.
web.on("/api/hzr/blower/pulse",HTTP_POST,[]{bool ok=operatorAction("start",1,0,web.arg("confirmed")=="yes");operatorSendStatus(ok?202:409);});
operatorRoutes();
web.on("/operator-tests.json",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send_P(200,"application/json",OP_CATALOG);});
web.on("/api/tests/pointer/status",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",pointerStatusJson());});
web.on("/api/tests/pointer/start",HTTP_POST,[]{bool ok=web.arg("confirmed")=="yes"&&pointerStart();web.send(ok?200:409,"application/json",pointerStatusJson());});
web.on("/api/tests/pointer/stop",HTTP_POST,[]{bool ok=pointerStop();web.send(ok?200:409,"application/json",pointerStatusJson());});
web.on("/api/tests/pointer/finish",HTTP_POST,[]{bool ok=web.arg("confirmed")=="yes"&&operatorRun.id==10&&pointerFinish();web.send(ok?200:409,"application/json",pointerStatusJson());});
web.on("/api/modules",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",modulesCatalogJson());});
web.on("/api/module/groups",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",moduleGroupsJson());});

web.on("/wifi",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"text/html; charset=utf-8",wifiPage());});
web.on("/api/wifi",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",wifiDiagnosticsJson());});
web.on("/api/wifi/scan",HTTP_GET,[]{
 // Scan results must distinguish a radio/busy error from genuinely zero networks.
 int n=WiFi.scanNetworks(false,true);
 if(n<0){WiFi.scanDelete();web.send(503,"application/json","{\"error\":\"Scan failed or station radio is busy; try again after reconnect settles\"}");return;}
 String s="{\"networks\":[";
 for(int i=0;i<n;i++){if(i)s+=",";s+="{\"ssid\":\""+jsonEscape(WiFi.SSID(i))+"\",\"rssi\":"+String(WiFi.RSSI(i))+",\"channel\":"+String(WiFi.channel(i))+"}";}
 s+="]}";WiFi.scanDelete();web.send(200,"application/json",s);
});
web.on("/wifi/save",HTTP_POST,[]{
  String ssid=web.arg("ssid"),password=web.arg("password");ssid.trim();
  String why;
  if(!wifinet::valid(ssid.c_str(),password.c_str())&&!(password.length()==0&&wifiIsSaved(ssid.c_str()))){web.send(400,"text/plain","The network name must be 1 to 32 characters and the password 8 to 63 (blank for an open network).");return;}
  web.sendHeader("Location","/wifi",true);web.send(303,"text/plain","Saved; reconnecting");
  // Answer first: joining may drop the connection this request came in on.
  if(!wifiRememberAndJoin(ssid,password,"web app",why))activity("Wi-Fi save failed: "+why);
});
web.on("/api/wifi/forget",HTTP_POST,[]{
  const String ssid=web.arg("ssid");
  if(!wifiForget(ssid)){web.send(404,"application/json","{\"error\":\"That network is not saved\"}");return;}
  web.send(200,"application/json",wifiDiagnosticsJson());
});
web.on("/",HTTP_GET,webAppServeIndex);
webAppRoutes();
web.on("/update",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store, no-cache, must-revalidate");web.sendHeader("Pragma","no-cache");web.send(200,"text/html; charset=utf-8",updatePage());});
web.on("/api/status",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",moduleStatusJson());});
#if defined(CONFIG_IDF_TARGET_ESP32P4)
web.on("/api/display/status",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",String("{\"uiLayout\":\"handheld-1\",\"stage\":")+lcdTestStage+",\"initialStatus\":"+lcdInitialStatus+",\"registerCheck\":"+lcdRegisterCheck+",\"touchStage\":"+touchTestStage+",\"touchProbeResult\":"+touchProbeResult+",\"touchFailure\":"+touch.failureStage+",\"touchI2cError\":"+touch.lastI2cError+",\"touchSignature\":"+touch.readyValue+",\"touchReady\":"+(touchReady?"true":"false")+",\"touchStartAttempts\":"+touchStartAttempts+",\"touchReads\":"+p4TouchStats.reads+",\"touchReadFailures\":"+p4TouchStats.failures+",\"touchContacts\":"+p4TouchStats.contacts+",\"touchPresses\":"+p4TouchStats.presses+",\"touchOffPanel\":"+p4TouchStats.offPanel+",\"touchLastX\":"+p4TouchStats.lastX+",\"touchLastY\":"+p4TouchStats.lastY+",\"touchLastCount\":"+p4TouchStats.lastCount+",\"touchLastAgoMs\":"+(p4TouchStats.lastAt?String(millis()-p4TouchStats.lastAt):String("null"))+",\"uiStage\":"+p4UiStage+",\"uiReady\":"+(p4UiReady?"true":"false")+",\"uiMemory\":\""+(t1n_lvgl_pool_location()==1?"psram":t1n_lvgl_pool_location()==2?"internal":"unallocated")+"\",\"psramBytes\":"+ESP.getPsramSize()+",\"psramFree\":"+ESP.getFreePsram()+"}");});
#endif
web.on("/api/sensors",HTTP_GET,[]{sensorsSend();});
web.on("/api/startup-check",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",startupCheckJson());});
web.on("/api/wheels",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",wheelsJson());});
web.on("/api/tpms",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",tpmsJson());});
web.on("/api/tpms/config",HTTP_POST,tpmsConfigureRoute);web.on("/api/tpms/alert",HTTP_POST,tpmsAlertRoute);
web.on("/api/history/status",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",historyStatusJson());});
web.on("/api/history/data",HTTP_GET,[]{
  web.sendHeader("Cache-Control","no-store");
  String module=web.arg("module");
  if(module.length()!=1||module[0]<'0'||module[0]>'5'){
    web.send(400,"application/json","{\"ok\":false,\"code\":\"INVALID_MODULE\",\"error\":\"Module must be 0 through 5\",\"points\":[]}");return;
  }
  historyDataSend((uint8_t)(module[0]-'0'),web.arg("id"),web.arg("range"));
});
web.on("/api/history/clock",HTTP_POST,[]{
  String epoch=web.arg("epoch");
  if(epoch.length()<10||epoch.length()>10){web.send(400,"text/plain","Invalid UTC time");return;}
  char *end=nullptr;unsigned long long value=strtoull(epoch.c_str(),&end,10);
  if(!end||*end||value>UINT32_MAX||!historySetClock((uint32_t)value)){web.send(400,"text/plain","Invalid UTC time");return;}
  web.send(200,"text/plain","Clock synchronized");
});

web.on("/sensors",HTTP_GET,[]{sensorsSend();});
web.on("/api/dtc",HTTP_GET,[]{sendTextResponse(dtcText);});
web.on("/api/activity-log",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");sendTextResponse(activityLogText);});
web.on("/api/activity-log.txt",HTTP_GET,[]{web.sendHeader("Content-Disposition","attachment; filename=t1n_scanner_activity_log.txt");sendTextResponse(activityLogText);});
web.on("/api/activity-log/clear",HTTP_POST,[]{activityLogText="";activity("Activity log cleared");web.send(200,"text/plain","Cleared");});
web.on("/api/relay/status",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",relayDiagnosticsJson());});

web.on("/api/shared-probe/targets",HTTP_GET,[]{web.send(200,"application/json",sharedProbeListJson());});

#ifdef T1N_ENABLE_PIN15_TIMING_LAB

#endif

 web.on("/api/hzr/fan/state",HTTP_GET,[]{web.send(200,"application/json",hzrFanFeedbackJson());});

web.on("/status",HTTP_GET,[]{web.send(200,"application/json",statusJson());});web.on("/live",HTTP_GET,[]{web.send(200,"application/json",liveJson());});web.on("/dtc",HTTP_GET,[]{sendTextResponse(dtcText);});web.on("/log",HTTP_GET,[]{sendTextResponse(logText);});web.on("/api/raw-log.txt",HTTP_GET,[]{web.sendHeader("Content-Disposition","attachment; filename=t1n_scanner_raw_log.txt");sendTextResponse(logText);});web.on("/log/clear",HTTP_POST,[]{logText="";web.send(200,"text/plain","CLEARED");});web.on("/config",HTTP_GET,[]{web.send(200,"application/json",configJson());});

web.on("/api/update",HTTP_POST,[]{
#ifdef T1N_ABS_OFF_QUALIFICATION
if(absQualificationRejectUpdate())return;
#endif
if(operatorOwns()){web.send(409,"text/plain","Stop the active test or recover first");return;}if(selfUpdateBusy()){web.send(409,"text/plain","An online update is in progress");return;}bool ok=!Update.hasError();web.sendHeader("Connection","close");web.send(ok?200:500,"text/plain",ok?"Firmware installed. Rebooting...":String("Update failed: ")+Update.errorString());if(ok){delay(700);ESP.restart();}},[]{HTTPUpload&up=web.upload();
#ifdef T1N_ABS_OFF_QUALIFICATION
if(absQualificationOwnsUart())return;
#endif
if(operatorOwns()||selfUpdateBusy()){Update.abort();return;}if(up.status==UPLOAD_FILE_START){livePolling=false;diagnosticSession=false;releaseKL();if(!up.filename.endsWith(".bin")){Update.abort();return;}Update.begin(UPDATE_SIZE_UNKNOWN,U_FLASH);}else if(up.status==UPLOAD_FILE_WRITE){if(!Update.hasError())Update.write(up.buf,up.currentSize);}else if(up.status==UPLOAD_FILE_END){if(!Update.hasError())Update.end(true);}else if(up.status==UPLOAD_FILE_ABORTED)Update.abort();});
}
void setup(){Serial.begin(115200);logText.reserve(RAW_LOG_BYTES);activityLogText.reserve(ACTIVITY_LOG_BYTES);selfUpdateBegin();ignitionSleepBegin();pinMode(RX_PIN,INPUT);loadAllSettings();applyWifiSettings();initRelayRouting();kContextBegin();releaseKL();// Connect the station *before* starting SoftAP. A single-radio ESP32 otherwise
// has to arbitrate channels while authenticating to AntNet.
WiFi.mode(WIFI_STA);WiFi.setSleep(false);WiFi.onEvent(wifiEventLog);
WiFi.setAutoReconnect(true);
lastWifiRetryMs=millis();
wifiStartStation();
if(wifiSSID.length()){
 uint32_t t=millis();while(WiFi.status()!=WL_CONNECTED&&millis()-t<12000)delay(100);
}
// Always bring up the recovery AP, regardless of station success.
WiFi.mode(WIFI_AP_STA);WiFi.softAP(apSSID.c_str(),apPASS.c_str());
#if defined(CONFIG_IDF_TARGET_ESP32P4)
p4SessionCsvMutex.begin();
p4HistoryMutex.begin();
#endif
flashInitialize();sdInitialize();storeMoveBegin();dtcPackLoad();driveLogBegin();if(storeMoving())hError="Copying saved history from microSD to internal flash";else historyBegin();pointerBegin();monitorBegin();setupRoutes();web.begin();activity("T1N Scanner "+String(FIRMWARE_VERSION)+" booted");logx(String("T1N Scanner ")+FIRMWARE_VERSION+" ready");logx(String("AP http://")+WiFi.softAPIP().toString()+" | station "+(WiFi.status()==WL_CONNECTED?WiFi.localIP().toString():String("not connected")));setStatus("DISCONNECTED - SELECT MODULE");
#if defined(CONFIG_IDF_TARGET_ESP32P4)
audibleBegin();
if(xTaskCreatePinnedToCore(p4DisplayTestTask,"display-ui",12288,nullptr,1,nullptr,0)!=pdPASS)
  Serial.println("Could not start display test task");
#endif
}
void loop(){lastMainLoopMs=millis();
#if defined(CONFIG_IDF_TARGET_ESP32P4)
operatorDisplayTick();
p4HistoryBridge.tick(millis());
audibleTick();
p4WifiService();
p4ApplyAlertAck();p4ApplyFaultClear();p4ApplyFaultSeen();
storeMoveTick();
static uint32_t p4PublishedAt=0;
if(millis()-p4PublishedAt>=250){p4PublishedAt=millis();p4PublishReadings();}
#endif
#ifdef T1N_ABS_PULSE_QUALIFICATION
if(absQualificationNeedsPriority())absQualificationTick();
#endif
web.handleClient();
#if defined(CONFIG_IDF_TARGET_ESP32P4)
sessionCsvTick();
#endif
driveSendTick();webAppSendTick();driveLogTick();tpmsTick();
#ifdef T1N_ABS_OFF_QUALIFICATION
if(absQualificationOwnsUart()){
 absQualificationTick();if(!absQualificationHolding()){criticalAlertsTick();historyQueryTick();}
}else
#endif
{operatorTick();if(operatorOwns())auxStop("a guided test owns the K-lines");else if(selfUpdateOwnsLines())auxStop("an update is downloading");else if(ignitionKeyOff()){auxStop("the ignition is off");livePollTick();historyTick();}else{hzrFanTick();dtcDetailTick();engineIdentificationTick();livePollTick();auxTick();criticalAlertsTick();deviationAlertsTick();vehicleChecksTick();historyTick();historyQueryTick();monitorTick();if(diagnosticSession&&!busy&&!dtcScan.pending&&(activeModule==MOD_ENGINE||activeModule==MOD_EGS)&&millis()-lastDtcScanMs>=60000){readDTCs();lastDtcScanMs=millis();}if(diagnosticSession&&activeModule!=MOD_ABS&&!busy&&!livePolling&&!pointerOwns()&&millis()-lastGoodTrafficMs>=cfg.keepaliveIntervalMs){busy=true;testerPresent();busy=false;}}}wifiNetworksTick();selfUpdateTick();ignitionSleepTick();delay(2);}
