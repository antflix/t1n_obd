// Bluetooth tire sensors. The P4's radio co-processor listens in short rounds
// for sensor broadcasts (tpms.h); each wheel takes readings from the sensor
// whose ID the driver entered, as shown in the sensor maker's app. Readings
// arrive on the Bluetooth host task and are copied under a spinlock.
#include "p4_vehicle_view.h"
#if defined(CONFIG_IDF_TARGET_ESP32P4) && defined(CONFIG_ESP_HOSTED_ENABLE_BT_NIMBLE)
#define T1N_TPMS_RADIO 1
#include <BLEDevice.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#endif

struct TpmsHeard { tpms::Reading r; uint32_t at; int8_t rssi; bool used; };
static constexpr uint8_t TPMS_HEARD=P4_TPMS_NEARBY;
static constexpr uint32_t TPMS_START_AFTER_MS=20000, TPMS_ROUND_S=30;
static portMUX_TYPE tpmsLock=portMUX_INITIALIZER_UNLOCKED;
static TpmsHeard tpmsHeard[TPMS_HEARD];
static uint32_t tpmsPackets=0, tpmsAdverts=0, tpmsRounds=0;  // tire packets, all Bluetooth advertisements, scan rounds
static uint8_t tpmsId[tpms::Wheels][6], tpmsIdLen[tpms::Wheels];
static bool tpmsLoaded=false, tpmsStarted=false, tpmsFailed=false;
static volatile bool tpmsScanning=false;

static int8_t tpmsWheelFor(const uint8_t addr[6]){
  for(uint8_t w=0;w<tpms::Wheels;w++)if(tpms::matches(tpmsId[w],tpmsIdLen[w],addr))return int8_t(w);
  return -1;
}
// Newest reading per sensor; when full, the oldest sensor no wheel uses goes.
static void tpmsStore(const tpms::Reading &r,int rssi,uint32_t now){
  portENTER_CRITICAL(&tpmsLock);
  int slot=-1,empty=-1,oldest=-1;
  for(int i=0;i<TPMS_HEARD;i++){
    if(!tpmsHeard[i].used){if(empty<0)empty=i;continue;}
    if(!memcmp(tpmsHeard[i].r.addr,r.addr,6)){slot=i;break;}
    if(tpmsWheelFor(tpmsHeard[i].r.addr)<0&&(oldest<0||int32_t(tpmsHeard[i].at-tpmsHeard[oldest].at)<0))oldest=i;
  }
  if(slot<0)slot=empty>=0?empty:oldest;
  if(slot>=0){tpmsHeard[slot].r=r;tpmsHeard[slot].at=now;tpmsHeard[slot].rssi=int8_t(rssi<-127?-127:rssi>0?0:rssi);tpmsHeard[slot].used=true;}
  tpmsPackets++;
  portEXIT_CRITICAL(&tpmsLock);
}

#ifdef T1N_TPMS_RADIO
class TpmsListener : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice d) override {
    tpms::Reading r;
    if(tpms::parse(d.getPayload(),d.getPayloadLength(),r))tpmsStore(r,d.getRSSI(),millis());
    else{portENTER_CRITICAL(&tpmsLock);tpmsAdverts++;portEXIT_CRITICAL(&tpmsLock);}
  }
};
static TpmsListener tpmsListener;
static void tpmsRoundDone(BLEScanResults){tpmsScanning=false;}
#endif

static void tpmsLoad(){
  tpmsLoaded=true;
  Preferences pref;
  if(!pref.begin("tpms",true))return;
  for(uint8_t w=0;w<tpms::Wheels;w++){
    const String text=pref.getString(tpms::wheelId(w),"");
    tpmsIdLen[w]=tpms::parseId(text.c_str(),tpmsId[w]);
  }
  pref.end();
}
static void tpmsSave(){
  Preferences pref;
  if(!pref.begin("tpms",false))return;
  for(uint8_t w=0;w<tpms::Wheels;w++){
    char text[20];tpms::formatId(tpmsId[w],tpmsIdLen[w],text,sizeof(text));
    pref.putString(tpms::wheelId(w),text);
  }
  pref.end();
}
// New IDs for all four wheels ("" clears one). Rejects text that is not an ID
// and the same sensor on two wheels; nothing changes unless all four are valid.
bool tpmsConfigure(const String ids[tpms::Wheels],String &error){
  uint8_t bytes[tpms::Wheels][6],len[tpms::Wheels];
  for(uint8_t w=0;w<tpms::Wheels;w++){
    String t=ids[w];t.trim();
    len[w]=t.length()?tpms::parseId(t.c_str(),bytes[w]):0;
    if(t.length()&&!len[w]){error=String(tpms::wheelName(w))+": enter the sensor ID as the app shows it, for example AA:75:00";return false;}
  }
  for(uint8_t a=0;a<tpms::Wheels;a++)for(uint8_t b=a+1;b<tpms::Wheels;b++){
    const uint8_t n=len[a]<len[b]?len[a]:len[b];
    if(n&&!memcmp(bytes[a],bytes[b],n)){error=String(tpms::wheelName(a))+" and "+tpms::wheelName(b)+" have the same sensor";return false;}
  }
  portENTER_CRITICAL(&tpmsLock);
  memcpy(tpmsId,bytes,sizeof(tpmsId));memcpy(tpmsIdLen,len,sizeof(tpmsIdLen));
  portEXIT_CRITICAL(&tpmsLock);
  tpmsSave();
  return true;
}
static void tpmsIdText(uint8_t w,char *out,size_t n){tpms::formatId(tpmsId[w],tpmsIdLen[w],out,n);}

// One wheel's change from the touchscreen. A sensor already on another wheel
// moves to this one, so a mix-up is fixed by tapping the right wheel.
static void tpmsTakeScreenRequests(){
  char asked[24];
  for(uint8_t w=0;w<tpms::Wheels;w++){
    if(!p4TpmsTake(w,asked,sizeof(asked)))continue;
    uint8_t bytes[6];const uint8_t len=tpms::parseId(asked,bytes);
    String ids[tpms::Wheels];
    for(uint8_t i=0;i<tpms::Wheels;i++){
      char t[20];tpmsIdText(i,t,sizeof(t));ids[i]=t;
      const uint8_t n=len<tpmsIdLen[i]?len:tpmsIdLen[i];
      if(i!=w&&n&&!memcmp(bytes,tpmsId[i],n))ids[i]="";
    }
    ids[w]=asked;
    String error;
    if(!tpmsConfigure(ids,error))activity("Tire sensor not saved: "+error);
    else activity(String("Tire sensor for ")+tpms::wheelName(w)+(ids[w].length()?" set to "+ids[w]:" cleared"));
  }
}

void tpmsTick(){
  if(!tpmsLoaded)tpmsLoad();
  tpmsTakeScreenRequests();
#ifdef T1N_TPMS_RADIO
  if(tpmsFailed)return;
  if(!tpmsStarted){
    if(millis()<TPMS_START_AFTER_MS)return;
    tpmsStarted=true;
    if(!BLEDevice::init("")){tpmsFailed=true;activity("Tire sensors: Bluetooth did not start");return;}
    BLEScan *scan=BLEDevice::getScan();
    scan->setAdvertisedDeviceCallbacks(&tpmsListener,true);
    // Passive and a 30% duty cycle: sensors repeat their broadcasts, and the
    // shared radio keeps most of its time for Wi-Fi.
    scan->setActiveScan(false);scan->setInterval(100);scan->setWindow(30);
    activity("Tire sensors: listening");
  }
  if(!tpmsScanning){
    BLEScan *scan=BLEDevice::getScan();
    scan->clearResults();  // the library keeps every advertiser until cleared
    tpmsScanning=scan->start(TPMS_ROUND_S,tpmsRoundDone,false);
    if(tpmsScanning)tpmsRounds++;
  }
#endif
}

void tpmsView(P4TpmsView &v){
  const uint32_t now=millis();
  v={};
  v.started=tpmsStarted&&!tpmsFailed;v.failed=tpmsFailed;
  TpmsHeard heard[TPMS_HEARD];
  portENTER_CRITICAL(&tpmsLock);memcpy(heard,tpmsHeard,sizeof(heard));portEXIT_CRITICAL(&tpmsLock);
  float adj[tpms::Wheels];bool flat[tpms::Wheels];
  for(uint8_t w=0;w<tpms::Wheels;w++){
    P4TpmsWheel &x=v.wheel[w];
    tpmsIdText(w,x.sensor,sizeof(x.sensor));
    x.psi=x.adjusted=x.tempC=x.volts=NAN;adj[w]=NAN;flat[w]=false;
    if(!tpmsIdLen[w])continue;
    for(int i=0;i<TPMS_HEARD;i++){
      if(!heard[i].used||!tpms::matches(tpmsId[w],tpmsIdLen[w],heard[i].r.addr))continue;
      const tpms::Reading &r=heard[i].r;
      x.heard=true;x.pressure=r.pressure;x.psi=r.psi;x.tempC=r.tempC;x.volts=r.volts;
      x.adjusted=tpms::adjusted(r.psi,r.tempC);x.ageMs=now-heard[i].at;x.rssi=heard[i].rssi;
      adj[w]=r.pressure?x.adjusted:NAN;flat[w]=!r.pressure;
      break;
    }
  }
  tpms::Level levels[tpms::Wheels];tpms::levels(adj,flat,levels);
  for(uint8_t w=0;w<tpms::Wheels;w++)v.wheel[w].level=levels[w];
  // Nearby: newest first.
  for(int i=0;i<TPMS_HEARD;i++){
    if(!heard[i].used)continue;
    P4TpmsNearby n{};
    tpms::formatId(heard[i].r.addr,3,n.id,sizeof(n.id));
    n.pressure=heard[i].r.pressure;n.psi=heard[i].r.psi;n.ageMs=now-heard[i].at;n.rssi=heard[i].rssi;
    n.wheel=tpmsWheelFor(heard[i].r.addr);
    uint8_t pos=v.nearbyCount;
    while(pos>0&&v.nearby[pos-1].ageMs>n.ageMs){v.nearby[pos]=v.nearby[pos-1];pos--;}
    v.nearby[pos]=n;v.nearbyCount++;
  }
}

static String tpmsNum(float v,int d){return isfinite(v)?String(v,d):String("null");}
String tpmsJson(){
  P4TpmsView v;tpmsView(v);
  String s="{\"started\":"+String(v.started?"true":"false")+",\"failed\":"+String(v.failed?"true":"false");
#ifdef T1N_TPMS_RADIO
  s+=",\"radio\":true";
#else
  s+=",\"radio\":false";
#endif
  portENTER_CRITICAL(&tpmsLock);const uint32_t packets=tpmsPackets,adverts=tpmsAdverts+tpmsPackets;portEXIT_CRITICAL(&tpmsLock);
  s+=",\"packets\":"+String(packets)+",\"adverts\":"+String(adverts)+",\"rounds\":"+String(tpmsRounds)+",\"wheels\":[";
  for(uint8_t w=0;w<tpms::Wheels;w++){
    const P4TpmsWheel &x=v.wheel[w];
    if(w)s+=",";
    s+="{\"id\":\""+String(tpms::wheelId(w))+"\",\"name\":\""+tpms::wheelName(w)+"\",\"sensor\":\""+x.sensor+"\",\"heard\":"+String(x.heard?"true":"false");
    if(x.heard){
      s+=",\"ageMs\":"+String(x.ageMs)+",\"rssi\":"+String(x.rssi)+",\"pressure\":"+String(x.pressure?"true":"false");
      s+=",\"psi\":"+tpmsNum(x.psi,1)+",\"adjustedPsi\":"+tpmsNum(x.adjusted,1)+",\"tempC\":"+tpmsNum(x.tempC,0)+",\"volts\":"+tpmsNum(x.volts,2);
    }
    s+=",\"level\":\""+String(tpms::levelName(x.level))+"\"}";
  }
  s+="],\"nearby\":[";
  for(uint8_t i=0;i<v.nearbyCount;i++){
    const P4TpmsNearby &n=v.nearby[i];
    if(i)s+=",";
    s+="{\"id\":\""+String(n.id)+"\",\"wheel\":"+(n.wheel>=0?"\""+String(tpms::wheelId(n.wheel))+"\"":String("null"));
    s+=",\"pressure\":"+String(n.pressure?"true":"false")+",\"psi\":"+tpmsNum(n.psi,1)+",\"ageMs\":"+String(n.ageMs)+",\"rssi\":"+String(n.rssi)+"}";
  }
  return s+"]}";
}
void tpmsConfigureRoute(){
  String ids[tpms::Wheels];
  for(uint8_t w=0;w<tpms::Wheels;w++){String key=tpms::wheelId(w);key.toLowerCase();ids[w]=web.arg(key);}
  String error;
  if(!tpmsConfigure(ids,error)){web.send(400,"application/json","{\"error\":\""+jsonEscape(error)+"\"}");return;}
  activity("Tire sensor IDs saved from the web app");
  web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",tpmsJson());
}
