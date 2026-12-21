// Saved Wi-Fi networks (wifi_networks.h), newest first, in the "t1nwifi"
// Preferences namespace as n, s0..s7 and p0..p7. Networks are added from the
// touchscreen or the web app; none is built into the firmware. The station
// joins the strongest saved network in range and stays on it while connected.
static wifinet::List wifiSaved{};
static bool wifiJoinScanning=false;
static uint32_t wifiJoinScanAt=0;

static void wifiKey(char *key,char kind,int i) { key[0]=kind; key[1]=char('0'+i); key[2]=0; }
static void wifiStoreSaved() {
  Preferences wp;
  if(!wp.begin("t1nwifi",false))return;
  wp.putUChar("n",wifiSaved.count);
  for(int i=0;i<wifinet::Max;i++){
    char s[3],p[3]; wifiKey(s,'s',i); wifiKey(p,'p',i);
    if(i<wifiSaved.count){ wp.putString(s,wifiSaved.item[i].ssid); wp.putString(p,wifiSaved.item[i].pass); }
    else { if(wp.isKey(s))wp.remove(s); if(wp.isKey(p))wp.remove(p); }
  }
  wp.end();
}
// Older firmware kept one network as "ssid"/"password"; it becomes the first entry.
void wifiLoadSaved() {
  for(int i=0;i<wifinet::Max;i++)wifinet::wipe(wifiSaved.item[i].pass,sizeof(wifiSaved.item[i].pass));
  wifiSaved={};
  Preferences wp;
  if(!wp.begin("t1nwifi",false))return;
  bool migrated=false;
  if(wp.isKey("n")){
    int n=wp.getUChar("n",0); if(n>wifinet::Max)n=wifinet::Max;
    for(int i=0;i<n;i++){
      char s[3],p[3]; wifiKey(s,'s',i); wifiKey(p,'p',i);
      if(!wp.isKey(s))continue;
      const String ssid=wp.getString(s,""),pass=wp.isKey(p)?wp.getString(p,""):String();
      if(wifinet::valid(ssid.c_str(),pass.c_str())&&wifinet::find(wifiSaved,ssid.c_str())<0){
        wifinet::Saved &e=wifiSaved.item[wifiSaved.count++];
        strncpy(e.ssid,ssid.c_str(),32); strncpy(e.pass,pass.c_str(),63);
      }
    }
  } else if(wp.isKey("ssid")){
    const String ssid=wp.getString("ssid",""),pass=wp.isKey("password")?wp.getString("password",""):String();
    migrated=wifinet::remember(wifiSaved,ssid.c_str(),pass.c_str());
  }
  if(migrated||wp.isKey("ssid")){ wp.remove("ssid"); if(wp.isKey("password"))wp.remove("password"); }
  wp.end();
  if(migrated)wifiStoreSaved();
}
static void wifiJoin(int i) {
  if(i<0||i>=wifiSaved.count)return;
  const bool other=wifiSSID!=wifiSaved.item[i].ssid;
  wifiSSID=wifiSaved.item[i].ssid; wifiPASS=wifiSaved.item[i].pass;
  wifiConfigSource=wifiSaved.count==1?"Saved network":"Saved networks ("+String(wifiSaved.count)+")";
  lastWifiRetryMs=millis(); wifiConnectAttempts++;
  if(other)WiFi.disconnect();
  WiFi.begin(wifiSSID.c_str(),wifiPASS.c_str());
}
// Strongest saved network in a finished scan, or -1.
static int wifiBestInScan(int n) {
  const char *names[32]; int rssi[32]; String keep[32];
  if(n>32)n=32;
  for(int i=0;i<n;i++){ keep[i]=WiFi.SSID(i); names[i]=keep[i].c_str(); rssi[i]=WiFi.RSSI(i); }
  return wifinet::best(wifiSaved,names,rssi,n);
}
// Boot: with several saved networks, look first, then join the strongest.
void wifiStartStation() {
  wifiSSID=""; wifiPASS="";
  if(!wifiSaved.count){ wifiConfigSource="No saved network: join one from the screen or 192.168.4.1"; return; }
  int pick=0;
  if(wifiSaved.count>1){
    const int n=WiFi.scanNetworks(false,false);
    if(n>0){ const int best=wifiBestInScan(n); if(best>=0)pick=best; }
    WiFi.scanDelete();
  }
  wifiJoin(pick);
}
void wifiNetworksTick() {
  if(WiFi.status()==WL_CONNECTED){ wifiJoinScanning=false; return; }
  if(!wifiSaved.count)return;
  if(wifiJoinScanning){
    const int n=WiFi.scanComplete();
    if(n==WIFI_SCAN_RUNNING&&millis()-wifiJoinScanAt<20000)return;
    wifiJoinScanning=false;
    const int best=n>0?wifiBestInScan(n):-1;
    WiFi.scanDelete();
    if(best>=0)wifiJoin(best); else lastWifiRetryMs=millis();
    return;
  }
  if(millis()-lastWifiRetryMs<=90000)return;
  // One saved network: keep asking for it, as before.
  if(wifiSaved.count==1){ wifiJoin(0); return; }
  // Several: find out which are in range. Leave a touchscreen scan alone.
  if(WiFi.scanComplete()==WIFI_SCAN_RUNNING)return;
  lastWifiRetryMs=millis();
  if(WiFi.scanNetworks(true,false)==WIFI_SCAN_FAILED){ WiFi.scanDelete(); wifiJoin(0); return; }
  wifiJoinScanning=true; wifiJoinScanAt=millis();
}
// Save (or move to the top) and join now. A blank password keeps the saved one.
bool wifiRememberAndJoin(const String &ssid,const String &password,const char *source,String &why) {
  char pass[64]; snprintf(pass,sizeof(pass),"%s",password.c_str());
  const int at=wifinet::find(wifiSaved,ssid.c_str());
  if(!pass[0]&&at>=0)memcpy(pass,wifiSaved.item[at].pass,sizeof(pass));
  const bool ok=wifinet::remember(wifiSaved,ssid.c_str(),pass);
  wifinet::wipe(pass,sizeof(pass));
  if(!ok){ why="The network name must be 1 to 32 characters and the password 8 to 63 (blank for an open network)."; return false; }
  wifiStoreSaved();
  wifiJoinScanning=false;
  wifiSSID=""; wifiJoin(0);
  wifiConfigSource=source;
  activity("Wi-Fi network "+ssid+" saved from the "+source+"; connecting");
  return true;
}
bool wifiForget(const String &ssid) {
  if(!wifinet::forget(wifiSaved,ssid.c_str()))return false;
  wifiStoreSaved();
  activity("Wi-Fi network "+ssid+" forgotten");
  if(ssid==wifiSSID){
    WiFi.disconnect(); wifiSSID=""; wifiPASS=""; lastWifiRetryMs=millis()-90001;  // pick another now
    if(!wifiSaved.count)wifiConfigSource="No saved network: join one from the screen or 192.168.4.1";
  }
  return true;
}
bool wifiIsSaved(const char *ssid) { return wifinet::find(wifiSaved,ssid)>=0; }
int wifiSavedCount() { return wifiSaved.count; }
const char *wifiSavedName(int i) { return i>=0&&i<wifiSaved.count?wifiSaved.item[i].ssid:""; }
String wifiSavedJson() {
  String s="[";
  for(int i=0;i<wifiSaved.count;i++){ if(i)s+=","; s+="\""+jsonEscape(wifiSaved.item[i].ssid)+"\""; }
  return s+"]";
}
