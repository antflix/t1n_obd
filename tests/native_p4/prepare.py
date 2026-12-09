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
struct Preferences {bool begin(const char*,bool){return false;}size_t getBytesLength(const char*){return 0;}void getBytes(const char*,void*,size_t){}void putBytes(const char*,void*,size_t){}void end(){}};
struct Log {void println(const char *s){puts(s);}} Serial;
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
static bool nativeTouch=false;static lv_point_t nativePoint{};
static void p4TouchRead(lv_indev_drv_t*,lv_indev_data_t *d){d->point=nativePoint;d->state=nativeTouch?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;}
static uint64_t fixtureFlushPixels=0;
static void p4Flush(lv_disp_drv_t *d,const lv_area_t *a,lv_color_t *c){fixtureFlushPixels+=uint64_t(a->x2-a->x1+1)*(a->y2-a->y1+1);for(int y=a->y1;y<=a->y2;y++)for(int x=a->x1;x<=a->x2;x++)if(x>=0&&x<1024&&y>=0&&y<600)frame[y*1024+x]=*c++;lv_disp_flush_ready(d);}
'''
main='''
static void render(const char *path){now+=100;lv_tick_inc(100);lv_refr_now(nullptr);FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P6\\n1024 600\\n255\\n");for(auto pixel:frame){uint32_t c=lv_color_to32(pixel);unsigned char rgb[]={uint8_t(c>>16),uint8_t(c>>8),uint8_t(c)};fwrite(rgb,1,3,f);}fclose(f);}
int main(){if(getenv("P4_NATIVE_NO_UI_MEMORY")){assert(!p4DashboardBegin());assert(p4UiStage==-2&&!p4UiReady);puts("Dashboard memory exhaustion: no lv_init or crash PASS");return 0;}
assert(p4DashboardBegin());assert(p4UiReady&&p4UiStage==3);
now+=30;p4DashboardTick();assert(p4DisplayPerf.handler.count==1&&p4DisplayPerf.refresh.count>0);
assert(p4DisplayPerf.lastRefreshPixels>0);
{
  // API snapshots can change generation without a visible disconnected frame.
  p4Snapshot.connected=true;p4Snapshot.generation=31;p4Snapshot.admittedAt=now;
  p4Snapshot.metric[3]={320,now,true};p4Snapshot.metric[4]={1400,now,true};
  p4Snapshot.metric[6]={330,now,true};p4Snapshot.metric[7]={1500,now,true};
  p4UpdateUi();
  assert(strstr(lv_label_get_text(p4Details[0][3]),"Target"));
  assert(strstr(lv_label_get_text(p4Details[1][4]),"Target"));
  ++p4Snapshot.generation;now+=200;p4Snapshot.admittedAt=now-150;
  p4Snapshot.metric[3].updated=now-100;p4Snapshot.metric[4].updated=now-80;
  p4UpdateUi();
  assert(!strstr(lv_label_get_text(p4Details[0][3]),"Target"));
  assert(!strstr(lv_label_get_text(p4Details[1][4]),"Target"));
  // Newly sampled readings arrived between connection admission and the LVGL tick.
  assert(strcmp(lv_label_get_text(p4Values[0][3]),"4641 psi")==0);
  assert(isfinite(p4History[0][3])&&isnan(p4History[0][6]));
  p4Snapshot.metric[6].updated=now;p4Snapshot.metric[7].updated=now;
  p4UpdateUi();assert(strstr(lv_label_get_text(p4Details[0][3]),"Target"));
  render("/tmp/p4-test-pressure-targets.ppm");
  const auto stable=fixtureFlushPixels;
  p4UpdateUi();lv_refr_now(nullptr);
  assert(fixtureFlushPixels==stable);
  p4Snapshot={};p4UpdateUi();
  puts("LVGL Health: fresh pressure targets, reconnect isolation and zero idle redraw PASS");
}


{
  assert(lv_obj_has_flag(p4SensorTabs[0],LV_OBJ_FLAG_HIDDEN));
  lv_event_send(p4Nav[1],LV_EVENT_CLICKED,nullptr);
  for(auto *tab:p4SensorTabs)assert(!lv_obj_has_flag(tab,LV_OBJ_FLAG_HIDDEN));
  p4Snapshot.connected=true;p4Snapshot.generation=50;p4Snapshot.admittedAt=now;
  p4Snapshot.metric[17]={100.f,now,true};
  p4Snapshot.metric[16]={900.f,now,true};
  const auto beforeRequests=queued;
  for(unsigned page=0;page<P4_SENSOR_GROUPS;page++){
    lv_event_send(p4SensorTabs[page],LV_EVENT_CLICKED,nullptr);p4UpdateUi();
    for(int i=0;i<6;i++)assert(strcmp(lv_label_get_text(p4Titles[1][i]),p4Names[page*6+i])==0);
  }
  assert(strcmp(lv_label_get_text(p4Values[1][4]),"900 rpm")==0);
  assert(strcmp(lv_label_get_text(p4Values[1][5]),"62 mph")==0);
  render("/tmp/p4-test-sensor-groups.ppm");
  p4Snapshot.connected=false;p4UpdateUi();
  assert(strcmp(lv_label_get_text(p4Values[1][5]),"--")==0);
  lv_event_send(p4Nav[0],LV_EVENT_CLICKED,nullptr);
  assert(lv_obj_has_flag(p4SensorTabs[2],LV_OBJ_FLAG_HIDDEN));
  assert(queued==beforeRequests&&!p4Picker);
  p4Snapshot={};p4UpdateUi();
  puts("LVGL Sensors: all 18 readings, reconnect visibility and no commands PASS");
}

lv_obj_add_state(p4Nav[2],LV_STATE_PRESSED);
assert(lv_obj_get_style_outline_width(p4Nav[2],LV_PART_MAIN)==3);
assert(lv_obj_get_style_transform_width(p4Nav[2],LV_PART_MAIN)==0);
assert(!queued);
lv_obj_add_state(p4Nav[2],LV_STATE_DISABLED);
assert(lv_obj_get_style_outline_opa(p4Nav[2],LV_PART_MAIN)==LV_OPA_TRANSP);
lv_obj_clear_state(p4Nav[2], LV_STATE_PRESSED|LV_STATE_DISABLED);assert(t1n_lvgl_pool_location()==(getenv("P4_NATIVE_NO_PSRAM")?2:1));lv_event_send(p4Nav[2],LV_EVENT_CLICKED,nullptr);render("/tmp/p4-test-catalog.ppm");
unsigned option=0,needle=0,lcd=0,shifter=0,outputs=0;
for(const auto &g:OP_GUIDES){
 if(!g.enabled||(strcmp(g.kind,"Output test")&&g.id!=29))continue;
 if(g.id==29)shifter=option;else ++outputs;
 assert(p4TestIds[option]==g.id);
 if(g.id==10)needle=option;
 if(g.id==12)lcd=option;
 lv_dropdown_set_selected(p4TestPicker,option++);
 lv_event_send(p4TestPicker,LV_EVENT_VALUE_CHANGED,nullptr);
 assert(p4TestSelected==g.id&&!queued);
 lv_obj_update_layout(p4TestContent);
 assert(lv_obj_get_width(p4TestText)<lv_obj_get_width(p4TestContent));
 assert(strstr(lv_label_get_text(p4TestText),g.id==29?"READ SHIFTER VALUES":"WHAT TO EXPECT"));
 assert(!strstr(lv_label_get_text(p4TestText),"Stop"));
 if(g.id==8){
  assert(strstr(lv_label_get_text(p4TestText),"Blower high"));
  assert(strstr(lv_label_get_text(p4TestText),"36.5"));
  assert(lv_obj_get_height(p4TestText)<=lv_obj_get_content_height(p4TestContent));
  render("/tmp/p4-test-tempmatik.ppm");
 }
}
assert(outputs==17&&p4TestCount==option&&option==outputs+1&&lv_dropdown_get_option_cnt(p4TestPicker)==option);
lv_dropdown_set_selected(p4TestPicker,0);lv_event_send(p4TestPicker,LV_EVENT_VALUE_CHANGED,nullptr);
lv_dropdown_open(p4TestPicker);render("/tmp/p4-test-picker.ppm");lv_dropdown_close(p4TestPicker);
p4UpdateUi();render("/tmp/p4-test-blower-ready.ppm");
lv_dropdown_set_selected(p4TestPicker,needle);lv_event_send(p4TestPicker,LV_EVENT_VALUE_CHANGED,nullptr);
assert(!lv_obj_has_state(p4TestRun,LV_STATE_DISABLED));
lv_event_send(p4TestRun,LV_EVENT_CLICKED,nullptr);
lv_event_send(p4TestRun,LV_EVENT_CLICKED,nullptr);assert(queued==1&&lastAction==0&&lastId==10);
view.id=10;view.pending=true;view.active=true;view.state=optest::State::Running;view.revision++;
p4TestRefresh();assert(lv_obj_has_state(p4TestRun,LV_STATE_DISABLED));assert(lv_obj_has_flag(p4TestRetry,LV_OBJ_FLAG_HIDDEN));render("/tmp/p4-test-pointer.ppm");
view.state=optest::State::StopUnconfirmed;view.active=false;view.revision++;
p4TestRefresh();assert(lv_obj_has_flag(p4TestRun,LV_OBJ_FLAG_HIDDEN));assert(!lv_obj_has_flag(p4TestRecover,LV_OBJ_FLAG_HIDDEN));
render("/tmp/p4-test-recovery.ppm");
lv_event_send(p4TestRecover,LV_EVENT_CLICKED,nullptr);assert(queued==2&&lastAction==3&&lastId==10);
view.job=63;view.revision++;p4TestRefresh();
lv_event_send(p4TestRetry,LV_EVENT_CLICKED,nullptr);
assert(queued==3&&lastAction==1&&lastId==10&&lastJob==63);
view.pending=false;view.state=optest::State::Recovered;view.revision++;p4TestRefresh();
lv_dropdown_set_selected(p4TestPicker,lcd);lv_event_send(p4TestPicker,LV_EVENT_VALUE_CHANGED,nullptr);
view.id=12;view.pending=true;view.state=optest::State::Ready;view.revision++;p4TestRefresh();
assert(!lv_obj_has_flag(p4TestNext,LV_OBJ_FLAG_HIDDEN));
lv_event_send(p4TestNext,LV_EVENT_CLICKED,nullptr);
assert(queued==4&&lastAction==2&&lastId==12&&lastJob==63);
view.pending=false;view.active=false;view.state=optest::State::Stopped;view.revision++;p4TestRefresh();
lv_dropdown_set_selected(p4TestPicker,shifter);lv_event_send(p4TestPicker,LV_EVENT_VALUE_CHANGED,nullptr);
assert(queued==4&&p4TestSelected==29);
assert(!strcmp(lv_label_get_text(lv_obj_get_child(p4TestRun,0)),"Start Read"));
assert(lv_obj_has_flag(p4TestEndRead,LV_OBJ_FLAG_HIDDEN));
lv_event_send(p4TestRun,LV_EVENT_CLICKED,nullptr);
assert(queued==5&&lastAction==0&&lastId==29);
view.id=29;view.job=64;view.pending=true;view.active=true;view.state=optest::State::Running;view.revision++;
p4TestRefresh();
assert(strstr(lv_label_get_text(p4TestText),"Waiting for a fresh shifter reply"));
view.fresh=true;view.hasSample=true;view.sample[0]=253;view.sample[1]=200;view.sample[2]=6;view.revision++;
p4TestRefresh();
assert(!lv_obj_has_flag(p4TestEndRead,LV_OBJ_FLAG_HIDDEN));
assert(lv_obj_has_flag(p4TestRun,LV_OBJ_FLAG_HIDDEN));
assert(strstr(lv_label_get_text(p4TestText),"13.84 V")&&strstr(lv_label_get_text(p4TestText),"253 (raw)"));
assert(strstr(lv_label_get_text(p4TestText),"Plus input: set"));
p4UpdateUi();assert(strstr(lv_label_get_text(p4Footer),"Read only"));
render("/tmp/p4-test-shifter-read.ppm");
view.fresh=false;p4TestRefresh(); // May expire without a new protocol revision.
assert(strstr(lv_label_get_text(p4TestText),"not live"));
lv_event_send(p4TestEndRead,LV_EVENT_CLICKED,nullptr);
lv_event_send(p4TestEndRead,LV_EVENT_CLICKED,nullptr);
assert(queued==6&&lastAction==5&&lastId==29&&lastJob==64);
view.pending=false;view.active=false;view.state=optest::State::Stopped;view.revision++;p4TestRefresh();
assert(lv_obj_has_flag(p4TestEndRead,LV_OBJ_FLAG_HIDDEN));
lv_dropdown_set_selected(p4TestPicker,needle);lv_event_send(p4TestPicker,LV_EVENT_VALUE_CHANGED,nullptr);
assert(!strstr(lv_label_get_text(p4TestText),"13.84 V")&&queued==6);
puts("LVGL Shifter Values: browse sends nothing, literal reads, freshness expiry and read-only cancellation PASS");

{
 const auto requests=fixtureRequests;
 fixtureView.settings.customMute=true;fixtureView.hardware=audible::HardwareStatus::Failed;
 fixtureView.custom[0].active=true;
 fixtureView.custom[1].active=true;fixtureView.custom[1].acknowledged=true;
 p4UpdateUi();
 assert(!lv_obj_has_flag(p4AlertNavBadge,LV_OBJ_FLAG_HIDDEN)&&!strcmp(lv_label_get_text(p4AlertNavCount),"1"));
 assert(lv_obj_get_style_bg_color(p4AlertNavBadge,0).full==lv_color_hex(0xffc15a).full);
 assert(!lv_obj_has_flag(p4AlertNavBadge,LV_OBJ_FLAG_CLICKABLE));
 lv_event_send(p4Nav[0],LV_EVENT_CLICKED,nullptr);
 p4UpdateUi();render("/tmp/p4-test-custom-alert-badge.ppm");
 assert(!lv_obj_has_flag(p4AlertNavBadge,LV_OBJ_FLAG_HIDDEN)&&fixtureRequests==requests);
 p4AlertsShared.count=1;p4AlertsShared.rows[0].active=true;
 p4UpdateUi();assert(!strcmp(lv_label_get_text(p4AlertNavCount),"2"));
 assert(lv_obj_get_style_bg_color(p4AlertNavBadge,0).full==lv_color_hex(0xff856f).full);
 fixtureView.custom[0].acknowledged=true;p4UpdateUi();
 assert(!strcmp(lv_label_get_text(p4AlertNavCount),"1"));
 p4AlertsShared={};fixtureView=audible::View{};p4UpdateUi();
 assert(lv_obj_has_flag(p4AlertNavBadge,LV_OBJ_FLAG_HIDDEN)&&fixtureRequests==requests);
 puts("LVGL alert badge: muted custom alerts, critical priority, acknowledgement and no audio side effects PASS");
}
p4AlertsShared.count=3;
P4AlertRow &alert=p4AlertsShared.rows[0];
alert.id="coolant";alert.label="Coolant temperature";alert.unit="C";alert.action="Stop safely and let the engine cool.";
alert.high=115;alert.low=-INFINITY;alert.value=118;alert.active=true;alert.fresh=true;alert.hasSample=true;alert.generation=13;
P4AlertRow &oil=p4AlertsShared.rows[1];
oil.id="oilTemp";oil.label="Engine oil temperature";oil.unit="C";oil.high=130;oil.low=-INFINITY;
P4AlertRow &battery=p4AlertsShared.rows[2];
battery.id="battery";battery.label="Charging voltage";battery.unit="V";battery.high=15.2; battery.low=12.5;
battery.value=14.1;battery.hasSample=true;battery.fresh=true;
p4TestSelected=10;view.pending=false;view.revision++;
lv_event_send(p4Nav[3],LV_EVENT_CLICKED,nullptr);
assert(p4Page==3&&!lv_obj_has_flag(p4Pages[3],LV_OBJ_FLAG_HIDDEN));
p4UpdateUi();render("/tmp/p4-test-alerts.ppm");
assert(p4AlertQueueAck(alert.id,13)&&!p4AlertQueueAck(alert.id,14));
assert(p4AlertAckRequest.generation==13&&p4AlertsShared.rows[0].active);
assert(!lv_obj_has_flag(p4SoundButton,LV_OBJ_FLAG_HIDDEN));
fixtureView.hardware=audible::HardwareStatus::Ready;fixtureView.settings.volume=40;fixtureView.settings.rules[0].debounceMs=3751;
const int operatorCount=queued;
lv_event_send(p4SoundButton,LV_EVENT_CLICKED,nullptr);assert(p4SoundOverlay&&p4SoundModal);
lv_obj_update_layout(lv_scr_act());assert(lv_obj_get_width(p4SoundOverlay)==1024&&lv_obj_get_height(p4SoundOverlay)==600);
assert(lv_obj_has_flag(p4SoundOverlay,LV_OBJ_FLAG_CLICKABLE));
assert(!lv_obj_has_state(p4SoundPreview,LV_STATE_DISABLED));
assert(lv_slider_get_max_value(p4SoundVolume)==100&&lv_slider_get_value(p4SoundVolume)==40);
lv_slider_set_value(p4SoundVolume,100,LV_ANIM_OFF);p4SoundVolumeChanged(nullptr);
lv_event_send(p4SoundPreview,LV_EVENT_CLICKED,nullptr);
assert(fixtureRequests==1&&fixtureRequest.command==audible::Command::Preview);
p4SoundSave(nullptr);assert(fixtureRequests==2&&fixtureRequest.command==audible::Command::Save&&fixtureRequest.settings.volume==100);
assert(fixtureRequest.settings.rules[0].debounceMs==3751);
lv_event_send(lv_obj_get_child(p4SoundModal,3),LV_EVENT_CLICKED,nullptr);
assert(!lv_obj_has_flag(p4SoundContent[1],LV_OBJ_FLAG_HIDDEN));
char selectedDelay[48];lv_dropdown_get_selected_str(p4SoundDebounce,selectedDelay,sizeof(selectedDelay));
assert(strcmp(selectedDelay,"3.751 seconds (saved)")==0);
render("/tmp/p4-test-custom-delay.ppm");
lv_dropdown_open(p4SoundDebounce);
render("/tmp/p4-test-custom-delay-open.ppm");
lv_dropdown_close(p4SoundDebounce);
lv_dropdown_set_selected(p4SoundDirection,1);
lv_obj_add_state(p4SoundRuleEnabled,LV_STATE_CHECKED);
lv_dropdown_set_selected(p4SoundDebounce,1);
lv_dropdown_set_selected(p4SoundSensor,(uint16_t)audible::Sensor::Battery);
lv_event_send(p4SoundSensor,LV_EVENT_VALUE_CHANGED,nullptr);
assert(lv_dropdown_get_selected(p4SoundDirection)==1);
assert(lv_obj_has_state(p4SoundRuleEnabled,LV_STATE_CHECKED));
assert(lv_dropdown_get_selected(p4SoundDebounce)==1);
p4SoundSave(nullptr);
assert(fixtureRequests==3&&fixtureRequest.settings.rules[0].debounceMs==5000&&fixtureRequest.settings.rules[0].sensor==audible::Sensor::Battery);
assert(strstr(lv_label_get_text(p4SoundMessage),"Applying"));
p4AudibleRefresh();
assert(strstr(lv_label_get_text(p4SoundMessage),"Applying"));
++fixtureView.response;snprintf(fixtureView.message,sizeof(fixtureView.message),"Request handled.");
p4AudibleRefresh();
assert(strcmp(lv_label_get_text(p4SoundMessage),"Request handled.")==0);
lv_textarea_set_text(p4SoundThreshold,"9999");
lv_event_send(lv_obj_get_child(p4SoundModal,2),LV_EVENT_CLICKED,nullptr);
p4SoundSave(nullptr);
assert(fixtureRequests==3&&!lv_obj_has_flag(p4SoundContent[1],LV_OBJ_FLAG_HIDDEN));
p4AudibleRefresh();p4AudibleRefresh();
assert(strstr(lv_label_get_text(p4SoundMessage),"Invalid rule"));
render("/tmp/p4-test-sound-validation.ppm");
lv_textarea_set_text(p4SoundThreshold,"16");
p4SoundSave(nullptr);
assert(fixtureRequests==4);
render("/tmp/p4-test-sound.ppm");
fixtureView.hardware=audible::HardwareStatus::Failed;p4AudibleRefresh();
assert(lv_obj_has_state(p4SoundPreview,LV_STATE_DISABLED));
assert(strstr(lv_label_get_text(p4SoundHardware),"Visual alerts still work"));
fixtureView.hardware=audible::HardwareStatus::Ready;p4AudibleRefresh();assert(!lv_obj_has_state(p4SoundPreview,LV_STATE_DISABLED));
assert(p4AlertsShared.rows[0].active&&queued==operatorCount);
p4SoundClose(nullptr);assert(!p4SoundOverlay&&!p4SoundModal);
lv_mem_monitor_t sm;lv_mem_monitor(&sm);const size_t soundFree=sm.free_size;
for(int i=0;i<30;++i){p4SoundOpen(nullptr);p4SoundClose(nullptr);}
lv_mem_monitor(&sm);assert(sm.free_size+1000>=soundFree);
puts("LVGL native: sound entry, full-scale controls, shared delay round-trip, sensor changes, simulated failure recovery, and critical visual alert unchanged PASS");


{
 const char key[]="0123456789abcdef0123456789abcdef";
 session_csv::Snapshot snap;
 assert(!p4SessionCsvBuildSnapshot(0,1,0,key,snap));
 const uint32_t start=UINT32_MAX-10000;
 P4Snapshot p{};p.connected=true;p.generation=1;p.admittedAt=start;
 p4Capture(p,start);assert(!p4SessionCsvBuildSnapshot(0,1,start,key,snap));
 for(uint32_t i=1;i<=96;i++){
   auto at=start+5000*i+3*i;
   p.metric[0]={i==2?0.0f:float(i),at,(i&1)==0};p4Capture(p,at);
 }
 assert(p4SessionCsvBuildSnapshot(0,1,start+500300,key,snap));
 assert(snap.count==49&&snap.elapsed[0]==0&&snap.elapsed[1]==10006&&snap.elapsed[48]==480288);
 assert(isnan(snap.value[0])&&snap.value[1]==32.f&&!strcmp(snap.unit,"F")&&!strcmp(snap.name,"Coolant"));
 assert(!p4SessionCsvBuildSnapshot(1,1,start+500300,key,snap));
 assert(!p4SessionCsvBuildSnapshot(-1,1,start+500300,key,snap));
 p.connected=false;p4Capture(p,start+505000);
 assert(p4SessionCsvBuildSnapshot(0,1,start+505000,key,snap)&&snap.count==49);
 p.connected=true;p.metric[0].valid=false;p.generation=2;p.admittedAt=start+510000;p4Capture(p,start+510000);
 assert(!p4SessionCsvBuildSnapshot(0,2,start+510000,key,snap)&&snap.count==1);
 p.generation=3;p.admittedAt=start+511000;p.metric[0]={0.0f,start+511000,true};p4Capture(p,start+511000);
 assert(!p4SessionCsvBuildSnapshot(0,2,start+511000,key,snap));
 assert(p4SessionCsvBuildSnapshot(0,3,start+511000,key,snap)&&snap.count==1&&snap.elapsed[0]==0);
 puts("Session CSV snapshot: retained timestamps and thinning, wrap, gaps, displayed units and fresh session boundary PASS");
}


{
  p4Snapshot={};p4Snapshot.connected=true;p4Snapshot.generation=4;p4Snapshot.admittedAt=now;
  p4Snapshot.metric[2]={12.9f,now,true};
  p4UpdateUi();
  const int before=queued;
  lv_event_send(p4Nav[0],LV_EVENT_CLICKED,nullptr);
  assert(lv_obj_has_flag(p4CsvButton,LV_OBJ_FLAG_HIDDEN));
  lv_event_send(p4ModeButton,LV_EVENT_CLICKED,nullptr);
  assert(!lv_obj_has_flag(p4CsvButton,LV_OBJ_FLAG_HIDDEN)&&!lv_obj_has_state(p4CsvButton,LV_STATE_DISABLED));
  assert(p4SessionCsvMailbox.setAddress("http://192.0.2.23/session"));
  lv_event_send(p4CsvButton,LV_EVENT_CLICKED,nullptr);
  assert(!lv_obj_has_flag(p4CsvPage,LV_OBJ_FLAG_HIDDEN)&&lv_obj_has_flag(p4CsvPage,LV_OBJ_FLAG_CLICKABLE));
  assert(lv_dropdown_get_option_cnt(p4CsvMetric)==P4_METRICS&&lv_dropdown_get_selected(p4CsvMetric)==2);
  assert(csvKeys==0&&!p4CsvKey[0]&&!lv_obj_has_flag(p4CsvAlarm,LV_OBJ_FLAG_HIDDEN));
  lv_dropdown_set_selected(p4CsvMetric,0);lv_event_send(p4CsvMetric,LV_EVENT_VALUE_CHANGED,nullptr);
  assert(lv_obj_has_state(p4CsvMake,LV_STATE_DISABLED));lv_event_send(p4CsvMake,LV_EVENT_CLICKED,nullptr);assert(csvKeys==0);
  lv_dropdown_set_selected(p4CsvMetric,2);lv_event_send(p4CsvMetric,LV_EVENT_VALUE_CHANGED,nullptr);
  assert(!lv_obj_has_state(p4CsvMake,LV_STATE_DISABLED));
  lv_event_send(p4CsvMake,LV_EVENT_CLICKED,nullptr);
  assert(csvKeys==1&&strlen(p4CsvKey)==32&&!strcmp(lv_label_get_text(p4CsvAddress),"http://192.0.2.23/session"));
  session_csv::Snapshot exported;
  assert(p4SessionCsvMailbox.read(p4CsvKey,4,now,&exported)==session_csv::Access::Ready);
  assert(exported.count==1&&exported.value[0]==12.9f&&!strcmp(exported.name,"Battery")&&!strcmp(exported.unit,"V"));
  char csvLine[session_csv::lineCapacity];assert(session_csv::line(exported,1,csvLine,sizeof(csvLine)));
  assert(strstr(csvLine,"Battery"));
  render("/tmp/p4-test-session-csv.ppm");
  now+=session_csv::lifetimeMs;p4CsvRefresh();assert(!p4CsvKey[0]&&!strlen(lv_label_get_text(p4CsvCode)));
  lv_event_send(p4CsvMake,LV_EVENT_CLICKED,nullptr);assert(p4CsvKey[0]);
  p4Snapshot.generation=5;p4CsvRefresh();
  assert(!p4CsvKey[0]&&lv_obj_has_state(p4CsvMake,LV_STATE_DISABLED));
  lv_event_send(p4CsvClose,LV_EVENT_CLICKED,nullptr);assert(lv_obj_has_flag(p4CsvPage,LV_OBJ_FLAG_HIDDEN)&&queued==before);
  puts("LVGL session CSV: Health Charts entry, metric selection, no-data buttons, genuine snapshot serialization, expiry and reconnect PASS");
  now+=15000;p4Snapshot.metric[0]={82.f,now,true};p4UpdateUi();
  now+=5000;p4Snapshot.metric[0]={88.f,now,true};p4UpdateUi();
  now+=30000;p4Snapshot.metric[0].valid=false;p4UpdateUi();
  now+=5000;p4Snapshot.metric[0]={93.f,now,true};p4UpdateUi();
  lv_event_send(lv_obj_get_parent(p4Charts[0]),LV_EVENT_CLICKED,nullptr);
  assert(p4ChartOverlay&&p4ChartMetric==0&&p4ChartPick==3);
  auto *x=lv_chart_get_x_array(p4ChartDetail,p4ChartDetailSeries);
  auto *y=lv_chart_get_y_array(p4ChartDetail,p4ChartDetailSeries);
  assert(x[0]==0&&x[1]==125&&x[2]==875&&x[3]==1000);
  assert(y[0]==30&&y[1]>30&&y[2]==LV_CHART_POINT_NONE&&y[3]==970);
  assert(!strcmp(lv_label_get_text(p4ChartReading),"199 F"));
  lv_obj_update_layout(p4ChartDetail);
  lv_area_t plot;lv_obj_get_content_coords(p4ChartDetail,&plot);
  nativePoint={lv_coord_t(plot.x1+(plot.x2-plot.x1)*7/8),lv_coord_t((plot.y1+plot.y2)/2)};nativeTouch=true;
  lv_tick_inc(35);lv_timer_handler();
  assert(p4ChartPick==2&&lv_obj_has_flag(p4ChartMarker,LV_OBJ_FLAG_HIDDEN)&&!strcmp(lv_label_get_text(p4ChartReading),"No reading"));
  nativePoint.x=plot.x1+(plot.x2-plot.x1)/8;
  lv_tick_inc(35);lv_timer_handler();
  assert(p4ChartPick==1&&!strcmp(lv_label_get_text(p4ChartTime),"00:00:05 into session"));
  nativeTouch=false;lv_tick_inc(35);lv_timer_handler();
  render("/tmp/p4-test-chart-detail.ppm");
  // Moving the marker from one valid sample to another should repaint the
  // old/new narrow strips and their labels, not the entire plot.
  const auto markerColor=lv_color_hex(0xc4f0f5).full;
  lv_area_t oldMarker;lv_obj_get_coords(p4ChartMarker,&oldMarker);
  const auto oldIndex=(plot.y1+10)*1024+oldMarker.x1;
  assert(frame[oldIndex].full==markerColor);
  const auto beforeDrag=fixtureFlushPixels;
  p4ChartSelect(1000);lv_refr_now(nullptr);
  const auto dragPixels=fixtureFlushPixels-beforeDrag;
  fprintf(stderr,"Chart cursor movement flushed %llu pixels\\n",(unsigned long long)dragPixels);
  assert(p4ChartPick==3&&dragPixels>0&&dragPixels<24000);
  lv_area_t newMarker;lv_obj_get_coords(p4ChartMarker,&newMarker);
  const auto newIndex=(plot.y1+10)*1024+newMarker.x1;
  assert(frame[oldIndex].full!=markerColor&&frame[newIndex].full==markerColor);
  assert(newMarker.x2<=plot.x2&&newMarker.x1>oldMarker.x2);
  const auto sameDrag=fixtureFlushPixels;
  p4ChartSelect(1000);lv_refr_now(nullptr);assert(fixtureFlushPixels==sameDrag);
  p4ChartSelect(125);lv_refr_now(nullptr);

  now+=5000;p4Snapshot.metric[0]={94.f,now,true};p4UpdateUi();
  assert(p4ChartPick==1);
  ++p4Snapshot.generation;p4Snapshot.admittedAt=now;p4Snapshot.metric[0].valid=false;p4UpdateUi();
  assert(p4HistoryCount==1&&p4ChartPick==0&&!p4ChartInspecting);
  lv_event_send(p4ChartClose,LV_EVENT_CLICKED,nullptr);
  assert(!p4ChartOverlay&&queued==before&&!lv_obj_has_flag(p4CsvButton,LV_OBJ_FLAG_HIDDEN));
  lv_mem_monitor_t chartMem;lv_mem_monitor(&chartMem);const size_t chartFree=chartMem.free_size;
  for(int i=0;i<30;i++){p4ChartDetailOpen(0);p4ChartDetailClose(nullptr);}
  lv_mem_monitor(&chartMem);assert(chartMem.free_size+1000>=chartFree);
  puts("LVGL XY session chart: real elapsed, gaps, inspect, reconnect, stable repeated opens PASS");

}


assert(p4Page==0&&p4ChartsMode);
assert(!lv_obj_has_flag(p4SavedOpen,LV_OBJ_FLAG_HIDDEN));
lv_event_send(p4SavedOpen,LV_EVENT_CLICKED,nullptr);
assert(p4SavedPage&&!lv_obj_has_flag(p4SavedAlarm,LV_OBJ_FLAG_HIDDEN));p4SavedTick();assert(p4SavedToken&&p4HistoryBridge.selected==p4Choice[0]);
assert(!strcmp(lv_label_get_text(p4SavedMessage),"Reading microSD…"));
p4HistoryBridge.ready=true;p4SavedTick();assert(p4SavedView.count==3);
assert(p4SavedAxes.width==1001&&p4SavedAxes.low>150&&p4SavedAxes.high>190);
assert(lv_chart_get_type(p4SavedChart)==LV_CHART_TYPE_SCATTER);
assert(lv_chart_get_point_count(p4SavedChart)==3);
auto *xs=lv_chart_get_x_array(p4SavedChart,p4SavedAverage);
assert(xs[0]==83&&xs[1]==278&&xs[2]==917);
assert(!lv_obj_has_flag(p4SavedChart,LV_OBJ_FLAG_HIDDEN));
render("/tmp/p4-test-saved-integrated.ppm");
lv_dropdown_set_selected(p4SavedMetric,16);lv_event_send(p4SavedMetric,LV_EVENT_VALUE_CHANGED,nullptr);p4SavedTick();
assert(p4SavedView.count==0&&p4HistoryBridge.selected==16&&lv_obj_has_flag(p4SavedChart,LV_OBJ_FLAG_HIDDEN));
p4HistoryBridge.state=P4SavedTrendJob::State::Unavailable;
p4HistoryBridge.ready=true;p4SavedTick();assert(strstr(lv_label_get_text(p4SavedMessage),"No microSD"));
p4SavedBack(nullptr);p4SavedTick();assert(!p4SavedPage&&p4HistoryBridge.cancels==1&&p4ChartsMode);
assert(!lv_obj_has_flag(p4CsvButton,LV_OBJ_FLAG_HIDDEN));
lv_mem_monitor_t histMem;lv_mem_monitor(&histMem);auto histFree=histMem.free_size;
for(int i=0;i<30;i++){p4MakeSavedPage(nullptr);p4SavedBack(nullptr);p4SavedTick();}
lv_mem_monitor(&histMem);assert(histMem.free_size+1000>=histFree);
puts("LVGL Saved history: timestamp spacing, no SD, navigation and bounded reopen PASS");


{
  lv_event_send(p4Nav[0],LV_EVENT_CLICKED,nullptr);
  assert(p4ChartsMode);
  // Ensure the chart has a stable two-sample shape before measuring dirtied pixels.
  p4HistoryCount=2;
  p4History[0][0]=30.f;p4History[1][0]=40.f;
  p4DrawHistory(0,0);lv_refr_now(nullptr);
  auto stablePixels=fixtureFlushPixels;
  p4DrawHistory(0,0);lv_refr_now(nullptr);
  assert(fixtureFlushPixels==stablePixels);
  p4History[0][0]=35.f;p4History[1][0]=45.f; // Same displayed curve, different units label.
  p4DrawHistory(0,0);lv_refr_now(nullptr);
  assert(fixtureFlushPixels==stablePixels);
  p4HistoryCount=3;p4History[2][0]=NAN;
  p4DrawHistory(0,0);lv_refr_now(nullptr);
  auto *points=lv_chart_get_y_array(p4Charts[0],p4Series[0]);
  assert(lv_chart_get_point_count(p4Charts[0])==3&&points[0]==0&&points[1]==1000&&points[2]==LV_CHART_POINT_NONE);
  assert(fixtureFlushPixels>stablePixels);
  p4History[0][0]=NAN;p4History[1][0]=NAN;
  p4DrawHistory(0,0);lv_refr_now(nullptr);
  assert(lv_chart_get_y_array(p4Charts[0],p4Series[0])[0]==LV_CHART_POINT_NONE);
  stablePixels=fixtureFlushPixels;
  p4HistoryCount=4;p4History[3][0]=NAN;
  p4DrawHistory(0,0);lv_refr_now(nullptr);
  assert(fixtureFlushPixels==stablePixels);
  // A new reading must still appear after skipping any number of empty updates.
  p4History[3][0]=42.f;
  p4DrawHistory(0,0);lv_refr_now(nullptr);
  points=lv_chart_get_y_array(p4Charts[0],p4Series[0]);
  assert(lv_chart_get_point_count(p4Charts[0])==4&&points[0]==LV_CHART_POINT_NONE&&points[3]==500);
  assert(fixtureFlushPixels>stablePixels);
  puts("LVGL chart overview: same shape and empty samples redraw nothing; new points and gaps redraw PASS");
}

lv_mem_monitor_t memory;lv_mem_monitor(&memory);printf("LVGL native: %u runnable Tests options, no browse commands, one-shot and recovery UI PASS; arena %zu / %zu bytes (max %zu)\\n",p4TestCount,memory.total_size-memory.free_size,memory.total_size,memory.max_used);assert(memory.free_size>16000);
size_t before=memory.free_size;for(int round=0;round<50;round++)for(const auto &g:OP_GUIDES){p4TestSelected=g.id;p4TestRevision=UINT32_MAX;p4TestRefresh();}lv_mem_monitor(&memory);assert(memory.free_size+5000>before);return 0;}
'''
output=Path(os.environ.get('P4_NATIVE_WORK_DIR','/tmp')).resolve()
output.mkdir(parents=True,exist_ok=True)
main=main.replace('"/tmp/p4-', '"'+str(output)+'/p4-')
(output/'p4-operator-native.cpp').write_text(pre+head+globals+body+main)
