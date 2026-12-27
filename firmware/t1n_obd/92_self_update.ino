// Online updates. The scanner fetches a signed manifest over any Wi-Fi with
// internet, offers the new version with its notes, and installs it only when
// the driver says so with the van stopped. A newly installed build must prove
// itself (screen up, main loop running for a minute) or the bootloader goes
// back to the previous build: see selfUpdateHealthTick().
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Update.h>
#include "esp_ota_ops.h"
#include "mbedtls/pk.h"
#include "mbedtls/sha256.h"
#include "mbedtls/base64.h"
#include "self_update_bridge.h"
#include "update_public_key.h"
#include "release_profile.h"
#ifndef T1N_UPDATE_URL
#define T1N_UPDATE_URL "https://github.com/antflix/t1n_obd/releases/latest/download/update.txt"
#endif

// Arduino marks every boot valid unless this returns true; selfUpdateHealthTick()
// decides instead. The C core declares it weak with C linkage.
extern "C" bool verifyRollbackLater() { return true; }

static selfupdate::Manifest suManifest;      // written by a check, read by an install; never both at once
static volatile bool suTaskRunning=false,suOwnsLines=false,suRestartReady=false;
static char suUrl[256]=T1N_UPDATE_URL;        // a test manifest may replace it until the next restart
static bool suPendingVerify=false,suLastOk=false,suChecked=false,suWake=false;
static uint32_t suLastAttemptMs=0;
static char suBad[48];                        // a version that already failed to start here
static constexpr uint32_t SU_RETRY_MS=15UL*60000UL,SU_DAILY_MS=24UL*3600000UL,SU_WAKE_GAP_MS=30UL*60000UL;

bool selfUpdateOwnsLines() { return suOwnsLines; }

// The activity log is a String the loop owns: the update tasks leave their
// lines here and selfUpdateTick() writes them.
static char suNotes[4][160]; static uint8_t suNoteCount=0;
static void suNote(const String &text) {
  portENTER_CRITICAL(&selfUpdateMux);
  if(suNoteCount<4){ strncpy(suNotes[suNoteCount],text.c_str(),sizeof(suNotes[0])-1); suNotes[suNoteCount][sizeof(suNotes[0])-1]=0; suNoteCount++; }
  portEXIT_CRITICAL(&selfUpdateMux);
}
static void suFlushNotes() {
  char lines[4][160]; uint8_t n;
  portENTER_CRITICAL(&selfUpdateMux); n=suNoteCount; memcpy(lines,suNotes,sizeof(lines)); suNoteCount=0; portEXIT_CRITICAL(&selfUpdateMux);
  for(uint8_t i=0;i<n;i++)activity(String("Online update: ")+lines[i]);
}
bool selfUpdateBusy() { return suTaskRunning||suRestartReady; }

static void suSetState(selfupdate::State state,const char *message) {
  selfUpdateEdit([&](selfupdate::View &v){ v.state=state; selfupdate::copy(v.message,sizeof(v.message),message); });
}
static void suFail(const String &why) {
  suNote(why);
  suSetState(selfupdate::State::Failed,why.c_str());
}

static bool suBegin(HTTPClient &http,NetworkClientSecure &tls,NetworkClient &plain,const char *url) {
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setConnectTimeout(10000); http.setTimeout(15000);
  http.setUserAgent(String("T1N-Scanner/")+FIRMWARE_VERSION);
  if(!strncmp(url,"https://",8)){ tls.useBuiltinCACertBundle(); return http.begin(tls,url); }
  return http.begin(plain,url);
}
static String suNetError(int code) {
  if(code<0)return "Could not reach the update server. Check that this Wi-Fi network has internet.";
  return "The update server answered "+String(code)+".";
}

// Signature over every byte before the "sig" line, then the fields themselves.
static bool suVerify(const String &text,selfupdate::Manifest &m,String &why) {
  size_t bodyLen=0,sigLen=0; const char *sig=nullptr;
  if(!selfupdate::split(text.c_str(),text.length(),bodyLen,sig,sigLen)){why="The update file is not in the expected format.";return false;}
  uint8_t der[160]; size_t derLen=0;
  if(mbedtls_base64_decode(der,sizeof(der),&derLen,(const unsigned char*)sig,sigLen)){why="The update file's signature is unreadable.";return false;}
  uint8_t hash[32];
  mbedtls_sha256((const unsigned char*)text.c_str(),bodyLen,hash,0);
  mbedtls_pk_context pk; mbedtls_pk_init(&pk);
  int rc=mbedtls_pk_parse_public_key(&pk,(const unsigned char*)T1N_UPDATE_PUBLIC_KEY,sizeof(T1N_UPDATE_PUBLIC_KEY));
  if(!rc)rc=mbedtls_pk_verify(&pk,MBEDTLS_MD_SHA256,hash,sizeof(hash),der,derLen);
  mbedtls_pk_free(&pk);
  if(rc){why="The update file's signature does not match this scanner's key, so it was ignored.";return false;}
  if(!selfupdate::parse(text.c_str(),bodyLen,m)){why="The update file is missing information.";return false;}
  return true;
}

static void suCheckTask(void *) {
  String why; selfupdate::Manifest m;
  bool ok=false;
  {
    NetworkClientSecure tls; NetworkClient plain; HTTPClient http;
    if(!suBegin(http,tls,plain,suUrl))why="Could not start the update check.";
    else {
      const int code=http.GET();
      if(code==404)why="nothing published";
      else if(code!=200)why=suNetError(code);
      else if(http.getSize()>(int)selfupdate::MaxManifest)why="The update file is too large.";
      else { const String text=http.getString(); ok=suVerify(text,m,why); }
      http.end();
    }
  }
  // Nothing published yet (or the release was withdrawn) is not a fault.
  const bool nothing=!ok&&why=="nothing published";
  suLastOk=ok||nothing;
  if(nothing){
    selfUpdateEdit([](selfupdate::View &v){ v.state=selfupdate::State::UpToDate;
      selfupdate::copy(v.message,sizeof(v.message),"No update has been published yet."); v.checkedMs=millis()|1; });
  } else if(!ok){
    suFail(why);
  } else if(strcmp(m.board,T1N_UPDATE_BOARD)){
    suFail("The published update is for a different scanner board.");
  } else if(!selfupdate::newer(m.version,FIRMWARE_VERSION)||!strcmp(m.version,suBad)){
    char text[128];
    if(!strcmp(m.version,suBad))snprintf(text,sizeof(text),"Version %s did not start properly here before, so it is skipped.",m.version);
    else snprintf(text,sizeof(text),"Up to date.");
    selfUpdateEdit([&](selfupdate::View &v){ v.state=selfupdate::State::UpToDate; selfupdate::copy(v.message,sizeof(v.message),text); v.checkedMs=millis()|1; });
  } else {
    const esp_partition_t *next=esp_ota_get_next_update_partition(nullptr);
    if(!next||m.size>next->size){ suFail("The new version is too large for this scanner."); }
    else {
      suManifest=m;
      suNote(String("version ")+m.version+" is available");
      selfUpdateEdit([&](selfupdate::View &v){
        const bool same=!strcmp(v.latest,m.version);
        v.state=selfupdate::State::Available; v.percent=0; v.checkedMs=millis()|1;
        selfupdate::copy(v.latest,sizeof(v.latest),m.version);
        v.notes=m.notes; for(int i=0;i<m.notes;i++)selfupdate::copy(v.note[i],sizeof(v.note[i]),m.note[i]);
        selfupdate::copy(v.message,sizeof(v.message),"A new version is ready to install.");
        if(!same)v.dismissed=false;
      });
    }
  }
  if(!ok&&!nothing)selfUpdateEdit([](selfupdate::View &v){ v.checkedMs=millis()|1; });
  suTaskRunning=false;
  vTaskDelete(nullptr);
}

// Receives the image from HTTPClient (which undoes chunked encoding), hashes
// it and writes it to the inactive app partition.
class SuSink : public Stream {
 public:
  mbedtls_sha256_context sha; size_t written=0,total=0; bool failed=false;
  SuSink(size_t size):total(size){ mbedtls_sha256_init(&sha); mbedtls_sha256_starts(&sha,0); }
  ~SuSink(){ mbedtls_sha256_free(&sha); }
  size_t write(const uint8_t *data,size_t n) override {
    if(failed||written+n>total){failed=true;return 0;}
    mbedtls_sha256_update(&sha,data,n);
    if(Update.write(const_cast<uint8_t*>(data),n)!=n){failed=true;return 0;}
    written+=n;
    const uint8_t pct=uint8_t(written*100/total);
    if(pct!=shown){shown=pct; selfUpdateEdit([&](selfupdate::View &v){ v.percent=pct; });}
    return n;
  }
  size_t write(uint8_t b) override { return write(&b,1); }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
 private:
  uint8_t shown=255;
};

static void suInstallTask(void *) {
  String why;
  const selfupdate::Manifest m=suManifest;
  bool ok=false;
  {
    NetworkClientSecure tls; NetworkClient plain; HTTPClient http;
    if(!suBegin(http,tls,plain,m.url))why="Could not start the download.";
    else {
      const int code=http.GET();
      const int size=code==200?http.getSize():-1;
      if(code!=200)why=suNetError(code);
      else if(size>=0&&uint32_t(size)!=m.size)why="The download is not the size the update file promised.";
      else if(!Update.begin(m.size,U_FLASH))why=String("Could not prepare the update: ")+Update.errorString();
      else {
        SuSink sink(m.size);
        http.writeToStream(&sink);
        uint8_t digest[32]; mbedtls_sha256_finish(&sink.sha,digest);
        char hex[65]; for(int i=0;i<32;i++)snprintf(hex+i*2,3,"%02x",digest[i]);
        if(sink.failed||sink.written!=m.size){Update.abort();why="The download stopped before it finished. Try again on a stronger connection.";}
        else if(strcmp(hex,m.sha256)){Update.abort();why="The download was damaged (its checksum did not match), so it was not installed.";}
        else if(!Update.end()){why=String("Could not finish installing: ")+Update.errorString();}
        else ok=true;
      }
      http.end();
    }
  }
  if(ok){
    Preferences p;
    if(p.begin("t1nupd",false)){p.putString("try",m.version);p.putString("from",FIRMWARE_VERSION);p.end();}
    suNote(String("version ")+m.version+" installed; restarting into it when the van is stopped");
    selfUpdateEdit([](selfupdate::View &v){ v.state=selfupdate::State::Restarting; v.percent=100;
      selfupdate::copy(v.message,sizeof(v.message),"Installed. Restarting..."); });
    suRestartReady=true;
  } else {
    suFail(why);
    // Back to Available so the driver can retry without another check.
    selfUpdateEdit([&](selfupdate::View &v){ v.state=selfupdate::State::Available; v.percent=0;
      selfupdate::copy(v.message,sizeof(v.message),why.c_str()); });
    suOwnsLines=false;
  }
  suTaskRunning=false;
  vTaskDelete(nullptr);
}

static bool suSpawn(TaskFunction_t task,const char *name) {
  suTaskRunning=true;
  if(xTaskCreatePinnedToCore(task,name,16384,nullptr,1,nullptr,1)==pdPASS)return true;
  suTaskRunning=false; return false;
}

bool selfUpdateCheckNow(const char *source,String &why) {
  if(suTaskRunning||suRestartReady){why="An update is already in progress.";return false;}
  if(WiFi.status()!=WL_CONNECTED){why="Connect the scanner to a Wi-Fi network with internet first.";return false;}
  suLastAttemptMs=millis(); suChecked=true; suWake=false;
  suSetState(selfupdate::State::Checking,"Checking for updates...");
  if(!suSpawn(suCheckTask,"update-check")){suFail("Could not start the update check.");why="Could not start the update check.";return false;}
  activity(String("Online update: checking (")+source+")");
  return true;
}

bool selfUpdateInstall(String &why) {
  selfupdate::View v; selfUpdateRead(v);
  if(suTaskRunning||suRestartReady){why="An update is already in progress.";return false;}
  if(v.state!=selfupdate::State::Available){why="There is no update waiting to be installed.";return false;}
  if(faultVehicleMoving()){why="Stop the van to install the update.";return false;}
  if(operatorOwns()){why="Finish the guided test first.";return false;}
  if(WiFi.status()!=WL_CONNECTED){why="The scanner is not connected to Wi-Fi.";return false;}
  // Same as a manual upload: release the K-lines for the download.
  suOwnsLines=true; livePolling=false; diagnosticSession=false; releaseKL();
  selfUpdateEdit([](selfupdate::View &v){ v.state=selfupdate::State::Downloading; v.percent=0;
    selfupdate::copy(v.message,sizeof(v.message),"Downloading the update..."); });
  if(!suSpawn(suInstallTask,"update-install")){suOwnsLines=false;suFail("Could not start the download.");why="Could not start the download.";return false;}
  activity(String("Online update: installing ")+v.latest);
  return true;
}

void selfUpdateBegin() {
  const esp_partition_t *running=esp_ota_get_running_partition();
  esp_ota_img_states_t state;
  suPendingVerify=running&&esp_ota_get_state_partition(running,&state)==ESP_OK&&state==ESP_OTA_IMG_PENDING_VERIFY;
  Preferences p; String tried,bad;
  if(p.begin("t1nupd",true)){tried=p.getString("try","");bad=p.getString("bad","");p.end();}
  if(tried.length()&&tried!=FIRMWARE_VERSION){
    // The bootloader went back: the new build reset or never proved itself.
    bad=tried;
    if(p.begin("t1nupd",false)){p.putString("bad",bad);p.remove("try");p.end();}
    activity("Online update: version "+tried+" did not start properly, so the scanner went back to "+FIRMWARE_VERSION);
    char text[128]; snprintf(text,sizeof(text),"Version %s did not start properly, so the scanner went back to this version.",tried.c_str());
    selfUpdateEdit([&](selfupdate::View &v){ selfupdate::copy(v.rolledBack,sizeof(v.rolledBack),tried.c_str()); selfupdate::copy(v.message,sizeof(v.message),text); });
  }
  selfupdate::copy(suBad,sizeof(suBad),bad.c_str());
  if(suPendingVerify){
    activity(String("Online update: running new version ")+FIRMWARE_VERSION+"; confirming it starts properly");
    selfUpdateEdit([](selfupdate::View &v){ v.pendingVerify=true; selfupdate::copy(v.message,sizeof(v.message),"Checking that the new version works..."); });
  }
}

// A pending build is kept once the screen is up and the loop has run for a
// minute. A crash or reset before then, or no screen within four minutes,
// sends the scanner back to the previous build.
static void selfUpdateHealthTick() {
  if(!suPendingVerify)return;
  const uint32_t up=millis();
  bool healthy=up>60000;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  healthy=healthy&&(p4UiReady||!lcdReady);
#endif
  if(healthy){
    if(esp_ota_mark_app_valid_cancel_rollback()!=ESP_OK)return;
    suPendingVerify=false;
    Preferences p; if(p.begin("t1nupd",false)){p.remove("try");p.end();}
    activity(String("Online update: version ")+FIRMWARE_VERSION+" confirmed working");
    char text[128]; snprintf(text,sizeof(text),"Updated to %s.",FIRMWARE_VERSION);
    selfUpdateEdit([&](selfupdate::View &v){ v.pendingVerify=false; selfupdate::copy(v.message,sizeof(v.message),text); });
  } else if(up>240000){
    activity(String("Online update: version ")+FIRMWARE_VERSION+" did not finish starting; going back to the previous version");
    delay(300);
    esp_ota_mark_app_invalid_rollback_and_reboot();
  }
}

void selfUpdateTick() {
  suFlushNotes();
  // While the image downloads, hold the loop as a manual upload does: no web
  // requests, storage writes or K-line work compete with the download and the
  // flash writes. The touchscreen task keeps showing progress.
  if(suOwnsLines&&suTaskRunning){
    const uint32_t start=millis();
    while(suTaskRunning){
      // A stuck download must not leave the scanner frozen. The boot slot only
      // changes once the image is complete and checked, so a restart is safe.
      if(millis()-start>300000UL){ suFlushNotes(); activity("Online update: the download did not finish in 5 minutes; restarting"); delay(300); ESP.restart(); }
      delay(20);
    }
    suFlushNotes();
  }
  selfUpdateHealthTick();
  const selfupdate::Ask ask=selfUpdateTake();
  String why;
  if(ask==selfupdate::Ask::Check&&!selfUpdateCheckNow("touchscreen",why))suSetState(selfupdate::State::Failed,why.c_str());
  else if(ask==selfupdate::Ask::Install&&!selfUpdateInstall(why))selfUpdateEdit([&](selfupdate::View &v){ selfupdate::copy(v.message,sizeof(v.message),why.c_str()); });
  else if(ask==selfupdate::Ask::Later)selfUpdateEdit([](selfupdate::View &v){ v.dismissed=true; });

  // "Woken up": the engine answers again after being off for 10 minutes.
  static bool engineWas=false; static uint32_t engineOffAt=0;
  if(cr2Connected&&!engineWas&&engineOffAt&&millis()-engineOffAt>=600000UL){
    suWake=true;
    selfUpdateEdit([](selfupdate::View &v){ v.dismissed=false; });
  }
  if(!cr2Connected&&engineWas)engineOffAt=millis()|1;
  engineWas=cr2Connected;

  static uint32_t onlineSince=0;
  if(WiFi.status()!=WL_CONNECTED)onlineSince=0; else if(!onlineSince)onlineSince=millis()|1;
  if(!suTaskRunning&&!suRestartReady&&!suPendingVerify&&onlineSince&&millis()-onlineSince>15000){
    const uint32_t since=millis()-suLastAttemptMs;
    const bool due=!suChecked||(suWake&&since>SU_WAKE_GAP_MS)||since>(suLastOk?SU_DAILY_MS:SU_RETRY_MS);
    if(due)selfUpdateCheckNow(!suChecked?"start-up":suWake?"van woke up":"scheduled",why);
  }

  if(suRestartReady&&!faultVehicleMoving()&&!operatorOwns()){
    static uint32_t readyAt=0;
    if(!readyAt)readyAt=millis()|1;
    if(millis()-readyAt>3000){ activity("Online update: restarting into the new version"); delay(300); ESP.restart(); }
  }
}

String selfUpdateJson() {
  selfupdate::View v; selfUpdateRead(v);
  String s="{\"installed\":\""+jsonEscape(FIRMWARE_VERSION)+"\",\"state\":\""+selfupdate::stateName(v.state)+"\"";
  s+=",\"latest\":\""+jsonEscape(v.latest)+"\",\"percent\":"+String(v.percent);
  s+=",\"message\":\""+jsonEscape(v.message)+"\",\"notes\":[";
  for(int i=0;i<v.notes;i++){if(i)s+=",";s+="\""+jsonEscape(v.note[i])+"\"";}
  s+="],\"pendingVerify\":"+String(v.pendingVerify?"true":"false");
  s+=",\"rolledBack\":\""+jsonEscape(v.rolledBack)+"\"";
  s+=",\"checkedAgoS\":"+(v.checkedMs?String((millis()-v.checkedMs)/1000):String("null"));
  s+=",\"moving\":"+String(faultVehicleMoving()?"true":"false");
  s+=",\"online\":"+String(WiFi.status()==WL_CONNECTED?"true":"false");
  s+=",\"source\":\""+jsonEscape(suUrl)+"\"";
  // Rollback needs a bootloader built for it: a fresh install shows "pending-verify" here.
  const esp_partition_t *running=esp_ota_get_running_partition(); esp_ota_img_states_t state;
  const char *name="unknown";
  if(running&&esp_ota_get_state_partition(running,&state)==ESP_OK)
    name=state==ESP_OTA_IMG_VALID?"valid":state==ESP_OTA_IMG_PENDING_VERIFY?"pending-verify":state==ESP_OTA_IMG_NEW?"new":
         state==ESP_OTA_IMG_UNDEFINED?"undefined":"other";
  s+=",\"otaState\":\""+String(name)+"\",\"partition\":\""+String(running?running->label:"?")+"\"}";
  return s;
}

void selfUpdateRoutes() {
  web.on("/api/update/status",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",selfUpdateJson());});
  web.on("/api/update/check",HTTP_POST,[]{
    // A test manifest URL lasts until the next restart. Its signature is still required.
    const String url=web.arg("url");
    if(url.length()){
      if(url.length()>=sizeof(suUrl)||!(url.startsWith("https://")||url.startsWith("http://"))){web.send(400,"application/json","{\"error\":\"Invalid update address\"}");return;}
      if(!suTaskRunning&&!suRestartReady)selfupdate::copy(suUrl,sizeof(suUrl),url.c_str());
    }
    String why;
    if(!selfUpdateCheckNow("web app",why)){web.send(409,"application/json","{\"error\":\""+jsonEscape(why)+"\"}");return;}
    web.send(202,"application/json",selfUpdateJson());
  });
  web.on("/api/update/install",HTTP_POST,[]{
    if(web.arg("confirm")!="install"){web.send(400,"application/json","{\"error\":\"Missing confirmation\"}");return;}
    String why;
    if(!selfUpdateInstall(why)){web.send(409,"application/json","{\"error\":\""+jsonEscape(why)+"\"}");return;}
    web.send(202,"application/json",selfUpdateJson());
  });
}
