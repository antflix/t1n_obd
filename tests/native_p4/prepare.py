"""Compile the existing native P4 UI against LVGL's software framebuffer.
No ESP hardware functions, network sockets or services are used.
"""
from pathlib import Path
import os
r=Path(__file__).resolve().parents[2];s=(r/'firmware/t1n_obd/p4_lvgl_dashboard.h').read_text()
head=s[s.index('struct P4Metric'):s.index('static P4Metric p4Metric')]
globals=s[s.index('static lv_obj_t *p4Status'):s.index('// Initialize the LT7381')]
body=s[s.index('static void p4RefreshMonitor'):]
pre='''#include <lvgl.h>
#include <cmath>
using std::isfinite;
#include <cstdio>
#include <cstring>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include "p4_lvgl_memory.h"
#include "p4_press_feedback.h"
#include "p4_display_perf.h"
#include "session_csv.h"
#include "health_limits.h"
#include "p4_trip.h"
#include "p4_fuel_cal.h"
#include "p4_boot_logo.h"
#include <map>
#include <string>
#include <vector>
#include "operator_runner.h"
#include "audible_bridge.h"
static audible::View fixtureView;
static audible::Request fixtureRequest;
static unsigned fixtureRequests=0;
static audible::View audibleRead(){return fixtureView;}
static bool audibleEnqueue(const audible::Request &r){fixtureRequest=r;++fixtureRequests;return true;}
#define P4_NATIVE_UI_TEST 1
#define portMUX_TYPE int
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) ((void)(x))
#define portEXIT_CRITICAL(x) ((void)(x))
// In-memory NVS: one namespace is enough for the dashboard.
static std::map<std::string,std::vector<uint8_t>> nvs;static unsigned nvsWrites=0;
struct Preferences {
 bool begin(const char *ns,bool){return !strcmp(ns,"p4dashboard");}
 size_t getBytesLength(const char *k){auto i=nvs.find(k);return i==nvs.end()?0:i->second.size();}
 size_t getBytes(const char *k,void *out,size_t n){auto i=nvs.find(k);if(i!=nvs.end()&&i->second.size()==n){memcpy(out,i->second.data(),n);return n;}return 0;}
 void putBytes(const char *k,const void *in,size_t n){nvs[k].assign((const uint8_t*)in,(const uint8_t*)in+n);++nvsWrites;}
 uint8_t getUChar(const char *k,uint8_t d){auto i=nvs.find(k);return i==nvs.end()||i->second.size()!=1?d:i->second[0];}
 void putUChar(const char *k,uint8_t v){putBytes(k,&v,1);}
 bool getBool(const char *k,bool d){return getUChar(k,d);}
 void putBool(const char *k,bool v){putUChar(k,v);}
 void end(){}
};
struct Log {void println(const char *s){puts(s);}} Serial;
static const char *FIRMWARE_VERSION="1.10.83-native";
static volatile float driveFuelCal=1.0f;  // 38_drive_log.ino
// Fault-reference pack (40_dtc_pack.ino): a synthetic pack from tests/dtc_pack.py, when run.py built one.
#include "dtc_pack.h"
static std::vector<uint8_t> nativePackBytes;static bool nativePackTried=false;
dtc_pack::Pack dtcPackRead(){
 if(!nativePackTried){nativePackTried=true;const char *path=getenv("P4_NATIVE_DTC_PACK");
  if(path){FILE *f=fopen(path,"rb");if(f){int c;while((c=fgetc(f))!=EOF)nativePackBytes.push_back(uint8_t(c));fclose(f);}}}
 return dtc_pack::open(nativePackBytes.data(),nativePackBytes.size());
}
static uint32_t now=100;static uint32_t millis(){return now;}
static uint32_t micros(){return 1000u*now;}
struct NativeCsvLock {bool held=false;bool tryLock(){if(held)return false;held=true;return true;}void unlock(){held=false;}};
static NativeCsvLock nativeCsvLock;
static session_csv::Mailbox<NativeCsvLock> p4SessionCsvMailbox(nativeCsvLock);
static unsigned csvKeys=0;
static void p4SessionCsvKey(char *out){snprintf(out,33,"%032x",++csvKeys);}


constexpr unsigned HISTORY_QUERY_LIMIT=200;
struct P4SavedTrendJob {
 enum class State : uint8_t { None,Reading,Empty,Ready,Unavailable,ClockRequired,Busy,Failed,Invalid };
 enum class Range : uint8_t { Hour,Day,Week,Month,All };
 struct Point {uint32_t epoch; float minimum,average,maximum;};
 struct View {uint32_t generation=0,start=0,end=0;uint16_t count=0;State state=State::None;bool truncated=false;};
};
struct FakeHistory {
 unsigned serial=0,cancels=0;bool ready=false;uint8_t selected=255;
 P4SavedTrendJob::State state=P4SavedTrendJob::State::Ready;
 uint32_t submit(uint8_t metric,P4SavedTrendJob::Range,bool cancel=false){ready=false;selected=metric;if(cancel)cancels++;return ++serial;}
 bool read(uint32_t token,P4SavedTrendJob::View &out,P4SavedTrendJob::Point *points,unsigned){
   if(!ready||token!=serial)return false;
   out={serial,1793300000,1793303600,0,state,false};
   if(state==P4SavedTrendJob::State::Ready){out.count=3;
    points[0]={1793300300,70,72,75};points[1]={1793301000,75,79,82};points[2]={1793303300,82,85,90};}
   return true;
 }
}p4HistoryBridge;


struct OperatorDisplayView {int id=0,observation=0;uint32_t job=1,revision=1;bool pending=false,active=false,fresh=false,hasSample=false;optest::State state=optest::State::Idle;uint8_t sample[4]{};char message[240]="Choose a guide.",command[24]="not sent",cleanup[24]="not attempted";};
static OperatorDisplayView view;static int queued=0,lastAction=-1,lastId=-1;static uint32_t lastJob;
static OperatorDisplayView operatorDisplayRead(){return view;}
static bool operatorDisplayEnqueue(int action,int id,uint32_t job,bool,int=0){queued++;lastAction=action;lastId=id;lastJob=job;return true;}
static lv_disp_draw_buf_t p4DrawBuffer;static lv_disp_drv_t p4DisplayDriver;static lv_indev_drv_t p4InputDriver;
static lv_color_t pixels[1024*8],*p4Pixels=pixels,frame[1024*600];
static bool p4BeginBus(){return true;}
static unsigned p4Backlight=0;static bool p4SetBacklight(uint8_t p){p4Backlight=p;return true;}
static bool nativeTouch=false;static lv_point_t nativePoint{};
static void p4TouchRead(lv_indev_drv_t*,lv_indev_data_t *d){d->point=nativePoint;d->state=nativeTouch?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;}
static uint64_t fixtureFlushPixels=0;
static void p4Flush(lv_disp_drv_t *d,const lv_area_t *a,lv_color_t *c){fixtureFlushPixels+=uint64_t(a->x2-a->x1+1)*(a->y2-a->y1+1);for(int y=a->y1;y<=a->y2;y++)for(int x=a->x1;x<=a->x2;x++)if(x>=0&&x<1024&&y>=0&&y<600)frame[y*1024+x]=*c++;lv_disp_flush_ready(d);}
'''
main=open(Path(__file__).with_name('native_main.cpp')).read()
output=Path(os.environ.get('P4_NATIVE_WORK_DIR','/tmp')).resolve()
output.mkdir(parents=True,exist_ok=True)
main=main.replace('"/tmp/p4-', '"'+str(output)+'/p4-')
(output/'p4-operator-native.cpp').write_text(pre+head+globals+body+main)
