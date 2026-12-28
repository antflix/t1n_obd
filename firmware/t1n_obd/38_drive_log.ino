// Detailed drive logs, one CSV per drive in /t1nlogs/drives: on the microSD
// card when one is mounted (200 MB kept), else in internal flash (8 MB kept).
// A drive is one engine session (engine_session.h): it starts with the first
// engine reply and ends 10 minutes after the last one. Each file holds every
// engine reading as it changes, the readings from transmission and climate
// checks, and every activity-log line (link losses, module visits, faults).
// Rows are buffered in RAM and written every 5 s, so a power cut loses at most
// a few seconds. The oldest drives are deleted past DRIVE_LOG_CAP_BYTES or when
// the card gets low on space. Main task only.
void driveLogEvent(const String &line);
void tpmsLogSample(uint32_t now);  // 39_tpms.ino: tire pressures, source TPMS
#if defined(CONFIG_IDF_TARGET_ESP32P4)
#include <FS.h>
#include <lwip/sockets.h>
#include <errno.h>
#include <vector>
#include <algorithm>
#include "engine_session.h"
#include "fuel_economy.h"
#include "drive_log_sequence.h"
#include "drive_log_summary.h"

static const char DRIVE_DIR[]="/t1nlogs/drives";
static constexpr uint64_t DRIVE_LOG_CAP_BYTES=200ULL*1048576ULL, DRIVE_LOG_MIN_FREE=48ULL*1048576ULL;
static constexpr uint64_t DRIVE_FLASH_CAP_BYTES=8ULL*1048576ULL, DRIVE_FLASH_MIN_FREE=4ULL*1048576ULL;
// The card is mounted only at boot, so the choice holds for the whole run.
bool flashStoreReady();
static bool driveOnCard(){return sdCardReady();}
static bool driveFsReady(){return sdCardReady()||flashStoreReady();}
static fs::FS &driveFs(){return driveOnCard()?(fs::FS&)SD:(fs::FS&)FFat;}
static uint64_t driveCap(){return driveOnCard()?DRIVE_LOG_CAP_BYTES:DRIVE_FLASH_CAP_BYTES;}
static uint64_t driveFree(){
  if(driveOnCard()){
    uint64_t total=0,used=0;
    // Unknown card volume: report enough room so only the size cap trims drives.
    if(!sdVolumeBytes(total,used))return DRIVE_LOG_MIN_FREE;
    return total>used?total-used:0;
  }
  return FFat.freeBytes();
}
static constexpr uint32_t DRIVE_FILE_MAX=64UL*1048576UL;
static constexpr size_t DRIVE_BUF_BYTES=16384, DRIVE_FLUSH_AT=12288;
static constexpr uint32_t DRIVE_FLUSH_MS=5000, DRIVE_SAMPLE_MS=1000, DRIVE_TRIP_ROW_MS=10000, DRIVE_FRESH_MS=15000;
static constexpr int DRIVE_KEYS=96, DRIVE_SOURCES=3;
static const ModuleId DRIVE_MODULES[DRIVE_SOURCES]={MOD_ENGINE,MOD_EGS,MOD_HZR};
static const char *const DRIVE_SOURCE_NAMES[DRIVE_SOURCES]={"ECU","TCM","HVAC"};
volatile float driveFuelCal=1.0f;  // touchscreen fill-up calibration (p4_fuel_cal.h)

struct DriveLog {
  File file;
  char *buf=nullptr; size_t used=0;
  bool open=false,full=false,writing=false;
  uint32_t seq=0,startedMs=0,epoch=0,lastFlushMs=0,lastSampleMs=0,lastTripRowMs=0;
  uint32_t rows=0,events=0,bytes=0,dropped=0,writeErrors=0,drivesClosed=0,deleted=0;
  uint32_t seen[DRIVE_SOURCES][DRIVE_KEYS]; bool wasValid[DRIVE_SOURCES][DRIVE_KEYS];
  fuel_economy::Trip econ; double meters=0,lastKph=NAN; uint32_t lastSpeedMs=0; float maxKph=0;
  char name[20]="";
};
static DriveLog driveLog;
static TaskHandle_t driveLogTask=nullptr;

static bool driveLogNameSeq(const char *name,uint32_t &seq){
  // drive-NNNNN.csv
  if(strlen(name)!=15||strncmp(name,"drive-",6)||strcmp(name+11,".csv"))return false;
  seq=0;for(int i=6;i<11;i++){if(name[i]<'0'||name[i]>'9')return false;seq=seq*10+(name[i]-'0');}
  return true;
}
static const char *driveLogBase(const char *path){const char *s=strrchr(path,'/');return s?s+1:path;}
struct DriveFileInfo { uint32_t seq,bytes; };
static void driveLogScan(std::vector<DriveFileInfo> &out,uint64_t &total){
  out.clear();total=0;
  File dir=driveFs().open(DRIVE_DIR);
  if(!dir||!dir.isDirectory()){if(dir)dir.close();return;}
  for(File f=dir.openNextFile();f;f=dir.openNextFile()){
    uint32_t seq;
    if(!f.isDirectory()&&driveLogNameSeq(driveLogBase(f.name()),seq)){out.push_back({seq,uint32_t(f.size())});total+=f.size();}
    f.close();
    if(out.size()>=2000)break;
  }
  dir.close();
  std::sort(out.begin(),out.end(),[](const DriveFileInfo &a,const DriveFileInfo &b){return a.seq<b.seq;});
}
static void driveLogPath(uint32_t seq,char *out,size_t n){snprintf(out,n,"%s/drive-%05lu.csv",DRIVE_DIR,(unsigned long)(seq%100000UL));}

static void driveLogFlush(){
  DriveLog &d=driveLog;
  if(!d.used)return;
  if(d.open&&d.file&&!d.full){
    d.writing=true;
    const size_t w=d.file.write((const uint8_t*)d.buf,d.used);
    if(w!=d.used)d.writeErrors++;
    d.bytes+=w;d.file.flush();d.writing=false;
    if(d.bytes>=DRIVE_FILE_MAX)d.full=true;
  } else d.dropped+=d.used;
  d.used=0;d.lastFlushMs=millis();
}
static void driveLogAppend(const char *text,size_t n){
  DriveLog &d=driveLog;
  if(!d.buf||!d.open||d.full)return;
  if(d.used+n>DRIVE_BUF_BYTES){if(d.writing){d.dropped+=n;return;}driveLogFlush();}
  if(n>DRIVE_BUF_BYTES){d.dropped+=n;return;}
  memcpy(d.buf+d.used,text,n);d.used+=n;
}
// CSV field: quoted when it holds a comma, quote or line break.
static size_t driveLogField(char *out,size_t n,const char *s){
  if(!n)return 0;
  if(!strpbrk(s,",\"\r\n")){size_t len=strlen(s);if(len>=n)len=n-1;memcpy(out,s,len);out[len]=0;return len;}
  size_t o=0;out[o++]='"';
  for(;*s&&o+3<n;s++){const char c=*s=='\r'||*s=='\n'?' ':*s;if(c=='"')out[o++]='"';out[o++]=c;}
  out[o++]='"';out[o]=0;return o;
}
static int driveLogElapsed(char *out,size_t n,uint32_t now){
  const uint32_t e=now-driveLog.startedMs;
  return snprintf(out,n,"%lu.%lu",(unsigned long)(e/1000u),(unsigned long)((e%1000u)/100u));
}
static void driveLogRow(uint32_t now,const char *source,const char *key,const char *value,const char *unit){
  char row[256],v[128],u[40];
  int n=driveLogElapsed(row,sizeof(row),now);
  driveLogField(v,sizeof(v),value);driveLogField(u,sizeof(u),unit);
  n+=snprintf(row+n,sizeof(row)-n,",%s,%s,%s,%s\n",source,key,v,u);
  if(n>0)driveLogAppend(row,size_t(n)<sizeof(row)?size_t(n):sizeof(row)-1);
  driveLog.rows++;
}
void driveLogEvent(const String &line){
  if(!driveLog.open||driveLog.writing||xTaskGetCurrentTaskHandle()!=driveLogTask)return;
  char row[320],v[288];
  int n=driveLogElapsed(row,sizeof(row),millis());
  driveLogField(v,sizeof(v),line.c_str());
  n+=snprintf(row+n,sizeof(row)-n,",event,activity,%s,\n",v);
  if(n>0)driveLogAppend(row,size_t(n)<sizeof(row)?size_t(n):sizeof(row)-1);
  driveLog.events++;
}

// Make room: oldest drives go first, never the one being written.
static void driveLogTrim(std::vector<DriveFileInfo> &files,uint64_t &total){
  size_t i=0;
  while(i<files.size()&&i<200){
    const uint64_t freeBytes=driveFree();
    if(total<=driveCap()&&freeBytes>=(driveOnCard()?DRIVE_LOG_MIN_FREE:DRIVE_FLASH_MIN_FREE))break;
    char path[48];driveLogPath(files[i].seq,path,sizeof(path));
    if(driveFs().remove(path)){total-=files[i].bytes;driveLog.deleted++;}
    else break;
    i++;
  }
}
// A drive whose file was never closed (scanner restart, firmware install,
// card dropout) has no index.csv row: rebuild it from the file's header and
// its last trip rows. Runs before a new drive opens, a few files at a time.
static void driveLogRecover(const std::vector<DriveFileInfo> &files){
  char path[48];snprintf(path,sizeof(path),"%s/index.csv",DRIVE_DIR);
  std::vector<uint32_t> listed;
  if(File f=driveFs().open(path,FILE_READ)){
    char line[64];size_t n=0;bool first=true;
    while(f.available()){
      const int c=f.read();
      if(c=='\n'||n+1>=sizeof(line)){
        line[n]=0;uint32_t seq;char *comma=strchr(line,',');if(comma)*comma=0;
        if(!first&&driveLogNameSeq(line,seq))listed.push_back(seq);
        first=false;n=0;
        if(c!='\n')while(f.available()&&f.read()!='\n'){}
      } else line[n++]=char(c);
    }
    f.close();
  }
  constexpr size_t TAIL=65536;
  char *tail=nullptr;int done=0;
  for(const DriveFileInfo &info:files){
    if(info.bytes<200||std::find(listed.begin(),listed.end(),info.seq)!=listed.end())continue;
    if(done>=8)break;  // bound the delay before a new drive starts; the rest next time
    if(!tail){tail=(char*)heap_caps_malloc(TAIL,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!tail)return;}
    char file[48];driveLogPath(info.seq,file,sizeof(file));
    File f=driveFs().open(file,FILE_READ);
    if(!f)continue;
    char head[400];const size_t hn=f.read((uint8_t*)head,sizeof(head)-1);head[hn]=0;
    const uint32_t size=f.size();const bool whole=size<=TAIL;
    f.seek(whole?0:size-TAIL);
    const size_t tn=f.read((uint8_t*)tail,whole?size:TAIL);f.close();
    drive_log::Summary sum;drive_log::summarizeTail(tail,tn,whole,sum);
    char row[200];
    drive_log::indexRow(row,sizeof(row),driveLogBase(file),drive_log::startedEpoch(head),sum,driveFuelCal,size);
    const bool fresh=!driveFs().exists(path);
    File idx=driveFs().open(path,FILE_APPEND);
    if(!idx){driveLog.writeErrors++;break;}
    if(fresh)idx.print("file,started_utc_epoch,duration_s,miles,gallons_ecu,gallons_calibrated,mpg_calibrated,max_mph,rows,events,bytes\n");
    idx.print(row);idx.close();done++;
    activity("Drive log "+String(driveLogBase(file))+" was not closed (restart or card dropout); summary rebuilt from the file");
  }
  if(tail)heap_caps_free(tail);
}
static void driveLogOpen(uint32_t now){
  DriveLog &d=driveLog;
  if(!driveFsReady()||!d.buf)return;
  if(!driveFs().exists("/t1nlogs"))driveFs().mkdir("/t1nlogs");
  if(!driveFs().exists(DRIVE_DIR)&&!driveFs().mkdir(DRIVE_DIR))return;
  std::vector<DriveFileInfo> files;uint64_t total=0;
  driveLogScan(files,total);
  driveLogTrim(files,total);
  driveLogRecover(files);
  const uint32_t scanned=files.empty()?0:files.back().seq;
  Preferences pref;
  const bool havePrefs=pref.begin("drivelog",false);
  const uint32_t saved=havePrefs?pref.getUInt("seq",0):0;
  char path[48];
  const uint32_t seq=drive_log::nextAvailable(saved,scanned,[&](uint32_t candidate){
    driveLogPath(candidate,path,sizeof(path));
    return driveFs().exists(path);
  });
  if(!seq){if(havePrefs)pref.end();d.writeErrors++;return;}
  File f=driveFs().open(path,FILE_WRITE);
  if(havePrefs){if(f)pref.putUInt("seq",seq);pref.end();}
  if(!f){d.writeErrors++;return;}
  d.file=f;d.open=true;d.full=false;d.used=0;d.seq=seq;d.startedMs=now;d.epoch=historyNow();
  d.lastFlushMs=now;d.lastSampleMs=0;d.lastTripRowMs=now;d.rows=0;d.events=0;d.bytes=0;
  d.econ.reset();d.meters=0;d.lastKph=NAN;d.lastSpeedMs=0;d.maxKph=0;
  snprintf(d.name,sizeof(d.name),"%s",driveLogBase(path));
  char when[40];
  if(d.epoch){time_t t=d.epoch;struct tm tm;gmtime_r(&t,&tm);strftime(when,sizeof(when),"%Y-%m-%d %H:%M:%S UTC",&tm);}
  else snprintf(when,sizeof(when),"clock not set");
  char head[512];
  const int n=snprintf(head,sizeof(head),
    "# T1N drive log %lu, firmware %s\n# Started %s, scanner uptime %lu s\n"
    "# One row per new reading: seconds since start, source, reading, value, unit.\n"
    "# A blank value means the reading was lost. Event rows copy the activity log.\n"
    "elapsed_s,source,key,value,unit\n",(unsigned long)seq,FIRMWARE_VERSION,when,(unsigned long)(now/1000u));
  if(n>0)driveLogAppend(head,size_t(n)<sizeof(head)?size_t(n):sizeof(head)-1);
  // Readings already in memory from before this drive are not new; skip them
  // unless they arrived in the last few seconds (the connection itself).
  for(int m=0;m<DRIVE_SOURCES;m++){
    int idx=0;
    forEachSensor([&](const char *,const char *,const ValueState &v){
      if(idx<DRIVE_KEYS){const bool recent=v.valid&&v.updatedMs&&uint32_t(now-v.updatedMs)<DRIVE_FRESH_MS&&DRIVE_MODULES[m]==MOD_ENGINE;
        d.seen[m][idx]=recent?0:v.updatedMs;d.wasValid[m][idx]=recent?false:v.valid;}
      idx++;
    },DRIVE_MODULES[m]);
  }
  driveLogFlush();
  activity("Drive log "+String(d.name)+" started");
}
static void driveLogIndex(uint32_t now){
  DriveLog &d=driveLog;
  // Started before the clock was set: date it back from the time now.
  if(!d.epoch){const uint32_t t=historyNow();const uint32_t age=uint32_t(now-d.startedMs)/1000u;if(t>1577836800u&&t>age)d.epoch=t-age;}
  char path[48];snprintf(path,sizeof(path),"%s/index.csv",DRIVE_DIR);
  const bool fresh=!driveFs().exists(path);
  File f=driveFs().open(path,FILE_APPEND);
  if(!f){d.writeErrors++;return;}
  if(fresh)f.print("file,started_utc_epoch,duration_s,miles,gallons_ecu,gallons_calibrated,mpg_calibrated,max_mph,rows,events,bytes\n");
  const double miles=d.meters/1609.344,gal=d.econ.liters()/fuel_economy::litersPerUsGallon,cal=driveFuelCal;
  double mpg=NAN;const double econMiles=d.econ.km()/fuel_economy::kmPerMile;
  if(gal*cal>0.01)mpg=econMiles/(gal*cal);
  char row[200];
  snprintf(row,sizeof(row),"%s,%lu,%lu,%.2f,%.3f,%.3f,%s,%.0f,%lu,%lu,%lu\n",d.name,(unsigned long)d.epoch,(unsigned long)engineRecordedDurationSeconds(d.startedMs,engineLastContactMs,now),
    miles,gal,gal*cal,isfinite(mpg)?String(mpg,1).c_str():"",d.maxKph/1.609344,(unsigned long)d.rows,(unsigned long)d.events,(unsigned long)d.bytes);
  f.print(row);f.close();
}
static void driveLogClose(uint32_t now,const char *why){
  DriveLog &d=driveLog;
  if(!d.open)return;
  char line[96];snprintf(line,sizeof(line),"Drive log %s ended: %s",d.name,why);
  activity(line);
  driveLogFlush();
  d.file.close();d.open=false;d.drivesClosed++;
  driveLogIndex(now);
}
// Distance and economy for the index summary, from the raw ECU fuel estimate.
static void driveLogEconomy(uint32_t now){
  DriveLog &d=driveLog;
  auto fresh=[&](const ValueState &v){return v.valid&&v.updatedMs&&uint32_t(now-v.updatedMs)<DRIVE_FRESH_MS;};
  if(fresh(engSpeed)){
    const double kph=engSpeed.value;
    if(d.lastSpeedMs&&isfinite(d.lastKph)&&uint32_t(now-d.lastSpeedMs)<DRIVE_FRESH_MS)d.meters+=(d.lastKph+kph)*0.5/3.6*(now-d.lastSpeedMs)/1000.0;
    d.lastKph=kph;d.lastSpeedMs=now;if(kph>d.maxKph)d.maxKph=kph;
  } else {d.lastSpeedMs=0;d.lastKph=NAN;}
  if(fresh(engSpeed)&&fresh(engFuelRate)&&fresh(engRpm))d.econ.addFlow({now,engSpeed.value,engFuelRate.value,engRpm.value>0},DRIVE_FRESH_MS);
  else d.econ.gap();
  if(uint32_t(now-d.lastTripRowMs)>=DRIVE_TRIP_ROW_MS){
    d.lastTripRowMs=now;
    char v[24];
    snprintf(v,sizeof(v),"%.3f",d.meters/1609.344);driveLogRow(now,"trip","miles",v,"mi");
    const double gal=d.econ.liters()/fuel_economy::litersPerUsGallon*driveFuelCal;
    snprintf(v,sizeof(v),"%.4f",gal);driveLogRow(now,"trip","gallons",v,"gal");
    snprintf(v,sizeof(v),"%.0f",d.maxKph/1.609344);driveLogRow(now,"trip","max_mph",v,"mph");
  }
}
static void driveLogSample(uint32_t now){
  DriveLog &d=driveLog;
  for(int m=0;m<DRIVE_SOURCES;m++){
    int idx=0;
    forEachSensor([&](const char *id,const char *,const ValueState &v){
      if(idx<DRIVE_KEYS){
        if(v.valid&&v.updatedMs&&v.updatedMs!=d.seen[m][idx]){
          d.seen[m][idx]=v.updatedMs;d.wasValid[m][idx]=true;
          driveLogRow(now,DRIVE_SOURCE_NAMES[m],id,v.text.c_str(),v.unit.c_str());
        } else if(!v.valid&&d.wasValid[m][idx]){
          d.wasValid[m][idx]=false;driveLogRow(now,DRIVE_SOURCE_NAMES[m],id,"","");
        }
      }
      idx++;
    },DRIVE_MODULES[m]);
  }
  tpmsLogSample(now);
}
// Before deep sleep: end the drive now and write its summary.
void driveLogSleep(){driveLogClose(millis(),"ignition off, going to sleep");}
void driveLogBegin(){
  driveLogTask=xTaskGetCurrentTaskHandle();
  driveLog.buf=(char*)heap_caps_malloc(DRIVE_BUF_BYTES,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!driveLog.buf)driveLog.buf=(char*)malloc(DRIVE_BUF_BYTES);
}
void driveLogTick(){
  DriveLog &d=driveLog;
  const uint32_t now=millis();
  const bool session=engineSessionContinues(now,engineLastContactMs,engineContacted);
  if(!d.open){
    // Retry a failed open at most every 30 s.
    static uint32_t lastTry=0;
    if(session&&driveFsReady()&&(!lastTry||uint32_t(now-lastTry)>=30000u)){lastTry=now?now:1;driveLogOpen(now);}
    return;
  }
  if(!session){driveLogClose(now,"no engine reply for 10 minutes");return;}
  if(!driveFsReady()){d.file.close();d.open=false;d.used=0;return;}
  if(uint32_t(now-d.lastSampleMs)>=DRIVE_SAMPLE_MS){d.lastSampleMs=now;driveLogSample(now);driveLogEconomy(now);}
  if(d.used>=DRIVE_FLUSH_AT||(d.used&&uint32_t(now-d.lastFlushMs)>=DRIVE_FLUSH_MS))driveLogFlush();
}

// ---------------------------------------------------------------------------
// Downloads. The file is sent from the main loop a few KB at a time without
// blocking, so K-line polling continues during a long download.
struct DriveSend {
  NetworkClient client; File file; bool active=false;
  uint32_t left=0,lastProgressMs=0; size_t len=0,off=0; char buf[2048];
};
static DriveSend driveSend;
static void driveSendStop(){if(driveSend.file)driveSend.file.close();driveSend.client.stop();driveSend.active=false;}
static bool driveLogValidName(const String &name){uint32_t seq;return name=="index.csv"||driveLogNameSeq(name.c_str(),seq);}
static void driveLogFileSend(){
  const String name=web.arg("name");
  if(!driveLogValidName(name)){web.send(400,"text/plain","Unknown drive log");return;}
  if(!driveFsReady()){web.send(503,"text/plain","No storage is mounted");return;}
  if(driveSend.active){web.send(503,"text/plain","Another download is running. Try again shortly.");return;}
  if(driveLog.open&&name==driveLog.name)driveLogFlush();
  File f=driveFs().open(String(DRIVE_DIR)+"/"+name,FILE_READ);
  if(!f){web.send(404,"text/plain","No such drive log");return;}
  driveSend.file=f;driveSend.left=f.size();driveSend.off=0;
  driveSend.len=snprintf(driveSend.buf,sizeof(driveSend.buf),
    "HTTP/1.1 200 OK\r\nContent-Type: text/csv; charset=utf-8\r\nContent-Length: %lu\r\n"
    "Content-Disposition: attachment; filename=\"t1n-%s\"\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
    (unsigned long)driveSend.left,name.c_str());
  driveSend.client=web.client();web.client()=NetworkClient();
  driveSend.active=true;driveSend.lastProgressMs=millis();
}
void driveSendTick(){
  DriveSend &s=driveSend;
  if(!s.active)return;
  const uint32_t start=millis();
  while(uint32_t(millis()-start)<8){
    if(s.off>=s.len){
      if(!s.left){driveSendStop();return;}
      const int n=s.file.read((uint8_t*)s.buf,std::min<uint32_t>(s.left,sizeof(s.buf)));
      if(n<=0){driveSendStop();return;}
      s.len=size_t(n);s.off=0;s.left-=uint32_t(n);
    }
    const int sent=::send(s.client.fd(),s.buf+s.off,s.len-s.off,MSG_DONTWAIT);
    if(sent>0){s.off+=size_t(sent);s.lastProgressMs=millis();continue;}
    if(sent<0&&(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR))break;
    driveSendStop();return;
  }
  if(uint32_t(millis()-s.lastProgressMs)>20000u)driveSendStop();
}
static String driveLogJson(){
  DriveLog &d=driveLog;
  String out="{\"sdReady\":"+String(driveFsReady()?"true":"false")+",\"recording\":"+String(d.open?"true":"false")
    +",\"current\":\""+String(d.open?d.name:"")+"\",\"currentBytes\":"+String(d.open?d.bytes+d.used:0)
    +",\"rows\":"+String(d.rows)+",\"events\":"+String(d.events)+",\"droppedBytes\":"+String(d.dropped)
    +",\"writeErrors\":"+String(d.writeErrors)+",\"full\":"+String(d.full?"true":"false")
    +",\"deletedForSpace\":"+String(d.deleted)+",\"capBytes\":"+String((unsigned long)(driveCap()))+",\"storage\":\""+String(driveOnCard()?"microSD":"internal flash")+"\""
    +",\"bufferReady\":"+String(d.buf?"true":"false");
  std::vector<DriveFileInfo> files;uint64_t total=0;
  if(driveFsReady())driveLogScan(files,total);
  out+=",\"totalBytes\":"+String((unsigned long)total)+",\"drives\":[";
  for(size_t i=files.size();i-->0;){
    char name[20];snprintf(name,sizeof(name),"drive-%05lu.csv",(unsigned long)files[i].seq);
    out+=String(i+1<files.size()?",":"")+"{\"name\":\""+name+"\",\"bytes\":"+String(files[i].bytes)+"}";
  }
  return out+"]}";
}
void driveLogRoutes(){
  web.on("/api/drives",HTTP_GET,[]{web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",driveLogJson());});
  web.on("/api/drives/file",HTTP_GET,driveLogFileSend);
}
#else
void driveLogEvent(const String &){}
void driveLogBegin(){}
void driveLogSleep(){}
void driveLogTick(){}
void driveSendTick(){}
void driveLogRoutes(){}
#endif
