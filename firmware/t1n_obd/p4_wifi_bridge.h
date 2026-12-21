#pragma once
// Fixed-size mailbox between the touchscreen task and the main loop for Wi-Fi
// setup. LVGL never calls WiFi or Preferences; the loop never touches LVGL.
// The password travels only in the request and is wiped once the loop takes it.
#include <stdint.h>
#include <string.h>
namespace p4wifi {
constexpr int MaxNetworks=16;
constexpr int8_t OutOfRange=-128;  // a saved network the last scan did not hear
enum class Ask : uint8_t { None, Scan, Connect, Forget };
enum class Scan : uint8_t { Idle, Running, Done, Failed };
struct Network { char ssid[33]; int8_t rssi; bool open; bool saved; };
struct View {
  uint32_t revision;          // bumps when the network list or message changes
  Scan scan;
  uint8_t count;
  Network networks[MaxNetworks];
  bool connected;
  char ssid[33];              // configured network (connected or being tried)
  char ip[16];
  char message[96];
};
struct Request { Ask ask; char ssid[33]; char password[64]; };
// Same limits as the web form: WPA needs 8-63 characters; open networks none.
// A saved network may be joined with a blank password: the saved one is used.
inline bool valid(const char *ssid,const char *password) {
  const size_t s=strlen(ssid),p=strlen(password);
  return s>0&&s<=32&&(p==0||(p>=8&&p<=63));
}
// Strongest entry per name, strongest first; hidden (empty) names dropped.
inline uint8_t merge(Network *out,uint8_t count,const char *ssid,int rssi,bool open) {
  if(!ssid||!ssid[0]||strlen(ssid)>32)return count;
  if(rssi<-127)rssi=-127; if(rssi>0)rssi=0;
  int at=-1;
  for(int i=0;i<count;i++)if(!strcmp(out[i].ssid,ssid)){at=i;break;}
  if(at>=0){
    if(rssi<=out[at].rssi)return count;
    for(int i=at;i+1<count;i++)out[i]=out[i+1];
    count--;
  }
  int pos=count;
  while(pos>0&&out[pos-1].rssi<rssi)pos--;
  if(pos>=MaxNetworks)return count;
  const int last=count<MaxNetworks?count:MaxNetworks-1;
  for(int i=last;i>pos;i--)out[i]=out[i-1];
  Network n{}; strncpy(n.ssid,ssid,32); n.rssi=(int8_t)rssi; n.open=open; out[pos]=n;
  return count<MaxNetworks?count+1:count;
}
inline void wipe(volatile char *p,size_t n) { while(n--)*p++=0; }
}  // namespace p4wifi

static portMUX_TYPE p4WifiMux=portMUX_INITIALIZER_UNLOCKED;
static p4wifi::View p4WifiShared{};
static p4wifi::Request p4WifiPending{};
static bool p4WifiQueued=false;
static bool p4WifiEnqueue(const p4wifi::Request &r) {
  bool ok; portENTER_CRITICAL(&p4WifiMux); ok=!p4WifiQueued;
  if(ok){p4WifiPending=r;p4WifiQueued=true;}
  portEXIT_CRITICAL(&p4WifiMux); return ok;
}
static bool p4WifiTake(p4wifi::Request &r) {
  bool ok; portENTER_CRITICAL(&p4WifiMux); ok=p4WifiQueued;
  if(ok){r=p4WifiPending;p4WifiQueued=false;p4wifi::wipe(p4WifiPending.password,sizeof(p4WifiPending.password));}
  portEXIT_CRITICAL(&p4WifiMux); return ok;
}
static void p4WifiRead(p4wifi::View &out) { portENTER_CRITICAL(&p4WifiMux); out=p4WifiShared; portEXIT_CRITICAL(&p4WifiMux); }
static void p4WifiPublish(const p4wifi::View &v) { portENTER_CRITICAL(&p4WifiMux); p4WifiShared=v; portEXIT_CRITICAL(&p4WifiMux); }
