
// Test body appended after the production dashboard source by prepare.py.
#include "engine_session.h"
static void render(const char *path){now+=100;lv_tick_inc(100);lv_refr_now(nullptr);FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P6\n1024 600\n255\n");for(auto pixel:frame){uint32_t c=lv_color_to32(pixel);unsigned char rgb[]={uint8_t(c>>16),uint8_t(c>>8),uint8_t(c)};fwrite(rgb,1,3,f);}fclose(f);}
static const char *text(lv_obj_t *label){return lv_label_get_text(label);}
// Every label's and span group's text under an object, one per line.
static char treeBuf[65536];static size_t treeLen;
static void treeAdd(const char *t){while(*t&&treeLen+2<sizeof(treeBuf))treeBuf[treeLen++]=*t++;treeBuf[treeLen]=0;}
static void treeCollect(lv_obj_t *o){
  if(lv_obj_check_type(o,&lv_label_class)){treeAdd(lv_label_get_text(o));treeAdd("\n");}
  else if(lv_obj_check_type(o,&lv_spangroup_class)){for(uint32_t i=0;i<lv_spangroup_get_child_cnt(o);i++)treeAdd(lv_spangroup_get_child(o,int32_t(i))->txt);treeAdd("\n");}
  for(uint32_t i=0;i<lv_obj_get_child_cnt(o);i++)treeCollect(lv_obj_get_child(o,i));
}
static const char *treeText(lv_obj_t *o){treeLen=0;treeBuf[0]=0;treeCollect(o);return treeBuf;}
static bool hidden(lv_obj_t *o){return lv_obj_has_flag(o,LV_OBJ_FLAG_HIDDEN);}
static uint32_t textColor(lv_obj_t *o){return lv_obj_get_style_text_color(o,0).full;}
static uint32_t hex(uint32_t c){return lv_color_hex(c).full;}
// Drive the real LVGL input pipeline with a horizontal drag.
static void swipe(int fromX,int toX,int y){
  lv_tick_inc(400);
  nativePoint={lv_coord_t(fromX),lv_coord_t(y)};nativeTouch=true;lv_tick_inc(35);lv_timer_handler();
  for(int i=1;i<=4;i++){nativePoint.x=lv_coord_t(fromX+(toX-fromX)*i/4);lv_tick_inc(35);lv_timer_handler();}
  nativeTouch=false;lv_tick_inc(35);lv_timer_handler();
}
static void hold(int x,int y,uint32_t ms){
  nativePoint={lv_coord_t(x),lv_coord_t(y)};nativeTouch=true;
  for(uint32_t t=0;t<ms;t+=35){lv_tick_inc(35);lv_timer_handler();}
  nativeTouch=false;lv_tick_inc(35);lv_timer_handler();
}
static void live(int i,float v){p4Snapshot.metric[i]={v,now,true};}
int main(){if(getenv("P4_NATIVE_NO_UI_MEMORY")){assert(!p4DashboardBegin());assert(p4UiStage==-2&&!p4UiReady);puts("Dashboard memory exhaustion: no lv_init or crash PASS");return 0;}
assert(p4DashboardBegin());assert(p4UiReady&&p4UiStage==3);
assert(p4Choice[7]==P4_MPG_NOW&&nvs.count("mpgTile"));
now+=30;p4DashboardTick();assert(p4DisplayPerf.handler.count==1&&p4DisplayPerf.refresh.count>0);
assert(p4DisplayPerf.lastRefreshPixels>0);
assert(p4InputDriver.long_press_time==700&&p4Backlight==100&&!p4Night);
assert(p4Page==P4_DRIVE&&!hidden(p4Pages[P4_DRIVE])&&lv_obj_has_state(p4Nav[P4_DRIVE],LV_STATE_CHECKED));
assert(!strcmp(text(p4Status),"NO ECU LINK")&&!strcmp(text(p4Drive[0].value),"--")&&!strcmp(text(p4Drive[0].detail),"No ECU link"));
render("/tmp/p4-test-drive-offline.ppm");
{
  // API snapshots can change generation without a visible disconnected frame.
  p4Snapshot.connected=true;p4Snapshot.generation=31;p4Snapshot.admittedAt=now;
  live(3,320);live(4,1400);live(6,330);live(7,1500);
  p4UpdateUi();
  assert(!strcmp(text(p4Status),"ECU LINK"));
  assert(p4Choice[3]==3&&p4Choice[2]==4);
  assert(strstr(text(p4Drive[3].detail),"TARGET 4786"));
  assert(strstr(text(p4Drive[2].detail),"TARGET 21.8")&&!hidden(p4Drive[2].marker));
  ++p4Snapshot.generation;now+=200;p4Snapshot.admittedAt=now-150;
  p4Snapshot.metric[3].updated=now-100;p4Snapshot.metric[4].updated=now-80;
  p4UpdateUi();
  assert(!strstr(text(p4Drive[3].detail),"TARGET")&&hidden(p4Drive[3].marker));
  // Newly sampled readings arrived between connection admission and the LVGL tick.
  assert(!strcmp(text(p4Drive[3].value),"4641")&&!strcmp(text(p4Drive[3].unit),"psi"));
  assert(isfinite(p4History[0][3])&&isnan(p4History[0][6]));
  p4Snapshot.metric[6].updated=now;p4Snapshot.metric[7].updated=now;
  p4UpdateUi();assert(strstr(text(p4Drive[3].detail),"TARGET"));
  live(0,92);live(1,104);live(2,14.1f);live(16,1850);live(17,88);live(8,35);
  p4UpdateUi();
  assert(p4Running&&!strcmp(text(p4EngineState),"ENGINE ON"));
  assert(!strcmp(text(p4Drive[0].value),"198")&&!strcmp(text(p4Drive[0].unit),"F"));
  assert(!hidden(p4Drive[0].zoneWarn)&&!hidden(p4Drive[0].zoneBad)&&hidden(p4Drive[2].marker)==false);
  assert(lv_arc_get_value(p4Drive[0].arc)==p4ScalePos(0,197.6f));
  assert(p4Level(2,14.1f,true)==health::Level::Ok); // 14.1 V charging with engine running
  assert(!strcmp(text(p4Drive[4].title),"Gear")&&!strcmp(text(p4Drive[4].value),"--")); // default compact slot
  render("/tmp/p4-test-drive.ppm");
  const auto stable=fixtureFlushPixels;
  p4UpdateUi();lv_refr_now(nullptr);
  assert(fixtureFlushPixels==stable);
  // One shared scale: the same limits color the web API and the dash.
  live(0,110);p4UpdateUi();
  assert(textColor(p4Drive[0].value)==hex(P4_DAY.warn)&&!strcmp(text(p4Drive[0].detail),"HIGH"));
  assert(!strcmp(health::name(health::coolant(110)),"warn"));
  live(0,118);p4UpdateUi();
  assert(textColor(p4Drive[0].value)==hex(P4_DAY.bad)&&!strcmp(text(p4Drive[0].detail),"CRITICAL"));
  assert(lv_obj_get_style_border_color(p4Drive[0].card,0).full==hex(P4_DAY.bad));
  assert(p4PeakHigh[0]>244&&p4PeakHigh[0]<245);
  live(0,92);p4UpdateUi();assert(strstr(text(p4Drive[0].detail),"MAX 244"));
  // A dropout keeps the last value, dimmed, with its age.
  const uint32_t measured=now;now+=30000;p4UpdateUi();
  assert(!strcmp(text(p4Drive[0].value),"198")&&!strcmp(text(p4Drive[0].detail),"NO FRESH DATA  30 s"));
  assert(!strcmp(text(p4Drive[2].detail),"STALE  30 s"));
  assert(textColor(p4Drive[0].value)==hex(P4_DAY.dim)&&!p4Running);
  render("/tmp/p4-test-drive-stale.ppm");
  now=measured+600001;p4UpdateUi();assert(!strcmp(text(p4Drive[0].value),"--"));
  assert(!strcmp(text(p4Drive[0].detail),"Not reported by ECU"));
  // A new session never shows the previous session's values.
  live(0,92);p4UpdateUi();now+=1000;
  ++p4Snapshot.generation;p4Snapshot.admittedAt=now;p4UpdateUi();
  assert(!strcmp(text(p4Drive[0].value),"--")&&!strcmp(text(p4Drive[0].detail),"Waiting for data"));
  p4Snapshot={};p4UpdateUi();
  puts("LVGL Drive: gauges, target bars, shared health colors, peaks, stale age, reconnect isolation and zero idle redraw PASS");
}

{
  assert(hidden(p4Pages[P4_SENSORS]));
  lv_event_send(p4Nav[P4_SENSORS],LV_EVENT_CLICKED,nullptr);
  assert(p4Page==P4_SENSORS&&!hidden(p4Pages[P4_SENSORS])&&hidden(p4Pages[P4_DRIVE]));
  p4Snapshot.connected=true;p4Snapshot.generation=50;p4Snapshot.admittedAt=now;
  live(17,100.f);live(16,900.f);
  const auto beforeRequests=queued;
  // Every selectable reading is on a tab; rail, boost and air-mass targets on Targets.
  bool shown[P4_METRICS]={};
  for(unsigned page=0;page<P4_SENSOR_TABS;page++){
    lv_event_send(p4SensorTabs[page],LV_EVENT_CLICKED,nullptr);
    assert(lv_obj_has_state(p4SensorTabs[page],LV_STATE_CHECKED));
    assert(hidden(p4TargetPanel)==(page!=P4_TARGETS_TAB)&&hidden(p4WheelPanel)==(page!=P4_WHEELS_TAB));
    for(int i=0;i<6;i++){
      const uint8_t m=P4_SENSOR_GROUP[page][i];
      assert(hidden(p4Sensor[i].card)==(m==P4_NO_TILE));
      if(m!=P4_NO_TILE){assert(strcmp(text(p4Sensor[i].title),p4Names[m])==0);shown[m]=true;}
    }
  }
  for(const auto &q:P4_TARGET_PAIRS)if(q.target<P4_METRICS)shown[q.target]=true;
  for(int m=0;m<P4_METRICS;m++)assert(shown[m]||m==14);  // boost duty: never reported, Drive picker only
  lv_event_send(p4SensorTabs[5],LV_EVENT_CLICKED,nullptr);
  assert(!strcmp(text(p4Sensor[0].title),"Gear")&&!strcmp(text(p4Sensor[5].title),"Trans limp mode"));
  lv_event_send(p4SensorTabs[3],LV_EVENT_CLICKED,nullptr);
  assert(!strcmp(text(p4Sensor[0].title),"Engine RPM")&&!strcmp(text(p4Sensor[2].title),"Air mass"));
  assert(!strcmp(text(p4Sensor[0].value),"900")&&!strcmp(text(p4Sensor[0].unit),"rpm"));
  live(P4_MAF,212.f);live(P4_MAF_TARGET,240.f);p4UpdateUi();
  assert(!strcmp(text(p4Sensor[2].value),"212")&&!strcmp(text(p4Sensor[2].unit),"kg/h"));
  assert(!strcmp(text(p4Sensor[2].detail),"TARGET 240   -28 kg/h"));
  lv_event_send(p4SensorTabs[4],LV_EVENT_CLICKED,nullptr);
  assert(!strcmp(text(p4Sensor[3].value),"62")&&!strcmp(text(p4Sensor[3].unit),"mph"));
  // Targets: actual beside target, the gap and whether it is inside the band.
  lv_event_send(p4SensorTabs[P4_TARGETS_TAB],LV_EVENT_CLICKED,nullptr);
  live(4,2000.f);live(7,2200.f);live(3,400.f);live(6,450.f);p4UpdateUi();
  assert(!strcmp(text(p4Pairs[0].actual),"29.0")&&!strcmp(text(p4Pairs[0].target),"31.9"));
  assert(!strcmp(text(p4Pairs[0].delta),"-2.9 psi")&&!strcmp(text(p4Pairs[0].status),"2.9 psi below target"));
  assert(!strcmp(text(p4Pairs[1].delta),"-725 psi")&&!strcmp(text(p4Pairs[1].status),"On target (within 1500 psi)"));
  assert(!strcmp(text(p4Pairs[2].delta),"-28 kg/h")&&strstr(text(p4Pairs[2].status),"below target"));
  // The idle target counts only while stopped (speed 62 mph here).
  live(P4_IDLE_TARGET,680.f);p4UpdateUi();
  assert(!strcmp(text(p4Pairs[3].target),"--")&&!strcmp(text(p4Pairs[3].status),"Idle target is shown while stopped"));
  live(17,0.f);live(16,700.f);live(P4_IDLE_TARGET,680.f);p4UpdateUi();
  assert(!strcmp(text(p4Pairs[3].target),"680")&&!strcmp(text(p4Pairs[3].delta),"+20 rpm"));
  render("/tmp/p4-test-sensor-targets.ppm");
  live(17,100.f);
  lv_event_send(p4SensorTabs[3],LV_EVENT_CLICKED,nullptr);
  now+=11000;live(17,100.f);live(16,900.f);p4UpdateUi();
  assert(!strcmp(text(p4Sensor[3].detail),"Not reported by ECU"));
  render("/tmp/p4-test-sensor-groups.ppm");
  p4Snapshot.connected=false;p4UpdateUi();
  assert(!strcmp(text(p4Sensor[0].value),"900")&&strstr(text(p4Sensor[0].detail),"NO FRESH DATA"));
  assert(!strcmp(text(p4Sensor[3].detail),"No ECU link"));
  // Swipes change group, then page; Tests is never reached by a swipe.
  lv_event_send(p4SensorTabs[0],LV_EVENT_CLICKED,nullptr);
  swipe(800,300,300);assert(p4Page==P4_SENSORS&&p4SensorGroup==1);
  swipe(800,300,300);assert(p4SensorGroup==2&&!strcmp(text(p4Sensor[2].title),"Intake air"));
  swipe(300,800,300);assert(p4SensorGroup==1);
  swipe(300,800,300);assert(p4SensorGroup==0);
  swipe(300,800,300);assert(p4Page==P4_DRIVE&&!p4ChartOverlay&&!p4Picker);
  swipe(800,300,300);assert(p4Page==P4_SENSORS);
  swipe(800,300,300);swipe(800,300,300);swipe(800,300,300);assert(p4Page==P4_SENSORS&&p4SensorGroup==3);
  swipe(800,300,300);assert(p4Page==P4_SENSORS&&p4SensorGroup==4);
  swipe(800,300,300);assert(p4Page==P4_SENSORS&&p4SensorGroup==5&&!strcmp(text(p4Sensor[0].title),"Gear"));
  swipe(800,300,300);assert(p4Page==P4_SENSORS&&p4SensorGroup==P4_WHEELS_TAB&&!hidden(p4WheelPanel)&&hidden(p4Sensor[0].card));
  assert(!strcmp(text(p4WheelTitle),"No wheel speeds yet"));
  swipe(800,300,300);assert(p4Page==P4_TRIP);
  swipe(800,300,300);assert(p4Page==P4_FAULTS);
  swipe(800,300,300);assert(p4Page==P4_ALERTS);
  swipe(800,300,300);assert(p4Page==P4_MORE);
  swipe(800,300,300);assert(p4Page==P4_MORE);
  lv_event_send(p4Nav[P4_TESTS],LV_EVENT_CLICKED,nullptr);
  swipe(300,800,300);assert(p4Page==P4_TESTS);
  lv_event_send(p4Nav[P4_DRIVE],LV_EVENT_CLICKED,nullptr);
  assert(queued==beforeRequests&&!p4Picker);
  p4Snapshot={};p4UpdateUi();
  puts("LVGL Sensors: every reading on a tab, Targets actual vs target, unreported labels, stale dimming, swipe groups/pages and no commands PASS");
}

{
  // Tap opens the trend; long press opens the picker; driving blocks the picker.
  now+=11000;p4UpdateUi();assert(!p4Driving()); // The Sensors drive above set the movement lock.
  lv_obj_update_layout(lv_scr_act());
  lv_area_t card;lv_obj_get_coords(p4Drive[5].card,&card);
  hold((card.x1+card.x2)/2,(card.y1+card.y2)/2,100);
  assert(p4ChartOverlay&&p4ChartMetric==p4Choice[5]&&!p4Picker);
  p4ChartDetailClose(nullptr);
  hold((card.x1+card.x2)/2,(card.y1+card.y2)/2,900);
  assert(p4Picker&&!p4ChartOverlay&&p4PickerSlot==5);
  render("/tmp/p4-test-picker.ppm");
  swipe(800,300,300);assert(p4Page==P4_DRIVE&&p4Picker);
  const unsigned writes=nvsWrites;
  lv_obj_t *list=lv_obj_get_child(lv_obj_get_child(p4Picker,0),2);
  lv_obj_t *rail=nullptr;
  for(uint32_t i=0;i<lv_obj_get_child_cnt(list);i++){lv_obj_t *item=lv_obj_get_child(list,i);if(!strcmp(text(lv_obj_get_child(item,0)),"Fuel quantity"))rail=item;}
  assert(rail);lv_event_send(rail,LV_EVENT_CLICKED,nullptr);
  assert(!p4Picker&&p4Choice[5]==15&&nvsWrites==writes+1&&nvs["drive"].size()==P4_DRIVE_SLOTS&&nvs["drive"][5]==15);
  assert(!strcmp(text(p4Drive[5].title),"Fuel quantity"));
  p4Snapshot.connected=true;p4Snapshot.generation=60;p4Snapshot.admittedAt=now;live(17,40);p4UpdateUi();
  assert(p4Driving()&&!hidden(p4DriveLock));
  hold((card.x1+card.x2)/2,(card.y1+card.y2)/2,900);
  assert(!p4Picker&&!hidden(p4Toast)&&strstr(text(lv_obj_get_child(p4Toast,0)),"Stop the vehicle"));
  if(p4ChartOverlay)p4ChartDetailClose(nullptr);
  now+=3000;p4UpdateUi();assert(hidden(p4Toast));
  p4Snapshot={};now+=11000;p4UpdateUi();assert(!p4Driving()&&hidden(p4DriveLock));
  puts("LVGL Drive tiles: tap trend, long-press picker, NVS layout, swipe ignored under picker and driving lock PASS");
}

lv_obj_add_state(p4Nav[P4_TESTS],LV_STATE_PRESSED);
assert(lv_obj_get_style_outline_width(p4Nav[P4_TESTS],LV_PART_MAIN)==3);
assert(lv_obj_get_style_transform_width(p4Nav[P4_TESTS],LV_PART_MAIN)==0);
assert(!queued);
lv_obj_add_state(p4Nav[P4_TESTS],LV_STATE_DISABLED);
assert(lv_obj_get_style_outline_opa(p4Nav[P4_TESTS],LV_PART_MAIN)==LV_OPA_TRANSP);
lv_obj_clear_state(p4Nav[P4_TESTS], LV_STATE_PRESSED|LV_STATE_DISABLED);assert(t1n_lvgl_pool_location()==(getenv("P4_NATIVE_NO_PSRAM")?2:1));
lv_event_send(p4Nav[P4_TESTS],LV_EVENT_CLICKED,nullptr);
// The footer follows the page change immediately, not on the next 1 s tick.
assert(!strcmp(text(p4Footer),"Finish setup, then tap Start Test.")&&!hidden(p4Pages[P4_TESTS]));
render("/tmp/p4-test-catalog.ppm");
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
 assert(strstr(text(p4TestText),g.id==29?"READ SHIFTER VALUES":"WHAT TO EXPECT"));
 assert(!strstr(text(p4TestText),"Stop"));
 if(g.id==8){
  assert(strstr(text(p4TestText),"Blower high"));
  assert(strstr(text(p4TestText),"36.5"));
  assert(lv_obj_get_height(p4TestText)<=lv_obj_get_content_height(p4TestContent));
  render("/tmp/p4-test-tempmatik.ppm");
 }
}
assert(outputs==17&&p4TestCount==option&&option==outputs+1&&lv_dropdown_get_option_cnt(p4TestPicker)==option);
lv_dropdown_set_selected(p4TestPicker,0);lv_event_send(p4TestPicker,LV_EVENT_VALUE_CHANGED,nullptr);
lv_dropdown_open(p4TestPicker);render("/tmp/p4-test-tests-picker.ppm");lv_dropdown_close(p4TestPicker);
p4UpdateUi();render("/tmp/p4-test-blower-ready.ppm");
{
  // Moving locks Tests unless a test is already running (it must stay stoppable).
  p4Snapshot.connected=true;p4Snapshot.generation=70;p4Snapshot.admittedAt=now;live(17,60);p4UpdateUi();
  assert(!hidden(p4TestLock));render("/tmp/p4-test-tests-locked.ppm");
  view.pending=true;view.revision++;p4UpdateUi();assert(hidden(p4TestLock));
  view.pending=false;view.revision++;p4Snapshot={};now+=11000;p4UpdateUi();assert(hidden(p4TestLock));
}
lv_dropdown_set_selected(p4TestPicker,needle);lv_event_send(p4TestPicker,LV_EVENT_VALUE_CHANGED,nullptr);
assert(!lv_obj_has_state(p4TestRun,LV_STATE_DISABLED));
lv_event_send(p4TestRun,LV_EVENT_CLICKED,nullptr);
lv_event_send(p4TestRun,LV_EVENT_CLICKED,nullptr);assert(queued==1&&lastAction==0&&lastId==10);
view.id=10;view.pending=true;view.active=true;view.state=optest::State::Running;view.revision++;
p4TestRefresh();assert(lv_obj_has_state(p4TestRun,LV_STATE_DISABLED));assert(hidden(p4TestRetry));render("/tmp/p4-test-pointer.ppm");
view.state=optest::State::StopUnconfirmed;view.active=false;view.revision++;
p4TestRefresh();assert(hidden(p4TestRun));assert(!hidden(p4TestRecover));
render("/tmp/p4-test-recovery.ppm");
lv_event_send(p4TestRecover,LV_EVENT_CLICKED,nullptr);assert(queued==2&&lastAction==3&&lastId==10);
view.job=63;view.revision++;p4TestRefresh();
lv_event_send(p4TestRetry,LV_EVENT_CLICKED,nullptr);
assert(queued==3&&lastAction==1&&lastId==10&&lastJob==63);
view.pending=false;view.state=optest::State::Recovered;view.revision++;p4TestRefresh();
lv_dropdown_set_selected(p4TestPicker,lcd);lv_event_send(p4TestPicker,LV_EVENT_VALUE_CHANGED,nullptr);
view.id=12;view.pending=true;view.state=optest::State::Ready;view.revision++;p4TestRefresh();
assert(!hidden(p4TestNext));
lv_event_send(p4TestNext,LV_EVENT_CLICKED,nullptr);
assert(queued==4&&lastAction==2&&lastId==12&&lastJob==63);
view.pending=false;view.active=false;view.state=optest::State::Stopped;view.revision++;p4TestRefresh();
lv_dropdown_set_selected(p4TestPicker,shifter);lv_event_send(p4TestPicker,LV_EVENT_VALUE_CHANGED,nullptr);
assert(queued==4&&p4TestSelected==29);
assert(!strcmp(text(lv_obj_get_child(p4TestRun,0)),"Start Read"));
assert(hidden(p4TestEndRead));
lv_event_send(p4TestRun,LV_EVENT_CLICKED,nullptr);
assert(queued==5&&lastAction==0&&lastId==29);
view.id=29;view.job=64;view.pending=true;view.active=true;view.state=optest::State::Running;view.revision++;
p4TestRefresh();
assert(strstr(text(p4TestText),"Waiting for a fresh shifter reply"));
view.fresh=true;view.hasSample=true;view.sample[0]=253;view.sample[1]=200;view.sample[2]=6;view.revision++;
p4TestRefresh();
assert(!hidden(p4TestEndRead));
assert(hidden(p4TestRun));
assert(strstr(text(p4TestText),"13.84 V")&&strstr(text(p4TestText),"253 (raw)"));
assert(strstr(text(p4TestText),"Plus input: set"));
p4UpdateUi();assert(strstr(text(p4Footer),"Read only"));
render("/tmp/p4-test-shifter-read.ppm");
view.fresh=false;p4TestRefresh(); // May expire without a new protocol revision.
assert(strstr(text(p4TestText),"not live"));
lv_event_send(p4TestEndRead,LV_EVENT_CLICKED,nullptr);
lv_event_send(p4TestEndRead,LV_EVENT_CLICKED,nullptr);
assert(queued==6&&lastAction==5&&lastId==29&&lastJob==64);
view.pending=false;view.active=false;view.state=optest::State::Stopped;view.revision++;p4TestRefresh();
assert(hidden(p4TestEndRead));
lv_dropdown_set_selected(p4TestPicker,needle);lv_event_send(p4TestPicker,LV_EVENT_VALUE_CHANGED,nullptr);
assert(!strstr(text(p4TestText),"13.84 V")&&queued==6);
puts("LVGL Shifter Values: browse sends nothing, literal reads, freshness expiry and read-only cancellation PASS");

{
 const auto requests=fixtureRequests;
 fixtureView.settings.customMute=true;fixtureView.hardware=audible::HardwareStatus::Failed;
 fixtureView.custom[0].active=true;
 fixtureView.custom[1].active=true;fixtureView.custom[1].acknowledged=true;
 p4UpdateUi();
 assert(!hidden(p4AlertNavBadge)&&!strcmp(text(p4AlertNavCount),"1"));
 assert(!hidden(p4AlertChip)&&strstr(text(p4AlertChipText),"1 ALERT"));
 assert(lv_obj_get_style_bg_color(p4AlertNavBadge,0).full==hex(P4_DAY.warn));
 assert(!lv_obj_has_flag(p4AlertNavBadge,LV_OBJ_FLAG_CLICKABLE));
 assert(!strcmp(text(p4MuteText),LV_SYMBOL_MUTE));
 lv_event_send(p4Nav[P4_DRIVE],LV_EVENT_CLICKED,nullptr);
 p4UpdateUi();render("/tmp/p4-test-custom-alert-badge.ppm");
 assert(!hidden(p4AlertNavBadge)&&fixtureRequests==requests&&hidden(p4Takeover));
 lv_event_send(p4AlertChip,LV_EVENT_CLICKED,nullptr);assert(p4Page==P4_ALERTS);
 lv_event_send(p4Nav[P4_DRIVE],LV_EVENT_CLICKED,nullptr);
 p4AlertsShared.count=1;p4AlertsShared.rows[0].active=true;
 p4UpdateUi();assert(!strcmp(text(p4AlertNavCount),"2"));
 assert(lv_obj_get_style_bg_color(p4AlertNavBadge,0).full==hex(P4_DAY.bad));
 assert(hidden(p4Takeover)); // No generation: not a confirmed episode.
 fixtureView.custom[0].acknowledged=true;p4UpdateUi();
 assert(!strcmp(text(p4AlertNavCount),"1"));
 p4AlertsShared={};fixtureView=audible::View{};p4UpdateUi();
 assert(hidden(p4AlertNavBadge)&&hidden(p4AlertChip)&&fixtureRequests==requests);
 puts("LVGL alert badge and status chip: muted custom alerts, critical priority, acknowledgement and no audio side effects PASS");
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
{
  // A new unacknowledged critical episode takes over the whole screen.
  p4UpdateUi();
  assert(!hidden(p4Takeover)&&p4TakeoverRow==0&&!strcmp(text(p4TakeoverValue),"244")&&!strcmp(text(p4TakeoverUnit),"F"));
  assert(!strcmp(text(p4TakeoverTitle),"Coolant temperature")&&strstr(text(p4TakeoverLimit),"Alert above 239 F"));
  render("/tmp/p4-test-takeover.ppm");
  swipe(800,300,300);assert(p4Page==P4_DRIVE);
  lv_event_send(p4TakeoverAck,LV_EVENT_CLICKED,nullptr);
  assert(p4AlertAckRequest.id&&!strcmp(p4AlertAckRequest.id,"coolant")&&p4AlertAckRequest.generation==13);
  p4UpdateUi();assert(hidden(p4Takeover)); // Queued: hidden while the scanner applies it.
  p4AlertAckRequest={};
  lv_tick_inc(3100);p4UpdateUi();assert(!hidden(p4Takeover)); // Not applied: it comes back.
  lv_event_send(lv_obj_get_child(p4Takeover,lv_obj_get_child_cnt(p4Takeover)-1),LV_EVENT_CLICKED,nullptr);
  assert(hidden(p4Takeover)&&p4Page==P4_ALERTS&&p4AlertSelected==0);
  alert.generation=14;p4UpdateUi();assert(!hidden(p4Takeover)); // A new episode shows again.
  p4TakeoverView(nullptr);assert(hidden(p4Takeover));
  puts("LVGL critical takeover: episode identity, acknowledge queue, retry after no effect, and view alerts PASS");
}
alert.generation=13;p4TakeoverDismissed[0]=13;
lv_event_send(p4Nav[P4_ALERTS],LV_EVENT_CLICKED,nullptr);
assert(p4Page==P4_ALERTS&&!hidden(p4Pages[P4_ALERTS]));
p4UpdateUi();render("/tmp/p4-test-alerts.ppm");
assert(p4AlertQueueAck(alert.id,13)&&!p4AlertQueueAck(alert.id,14));
assert(p4AlertAckRequest.generation==13&&p4AlertsShared.rows[0].active);
p4AlertAckRequest={};
assert(!hidden(p4SoundButton));
fixtureView=audible::View{};fixtureView.hardware=audible::HardwareStatus::Ready;fixtureView.settings.enabled=true;
fixtureView.settings.volume=40;fixtureView.settings.rules[0].debounceMs=3751;fixtureView.revision=3;
const int operatorCount=queued;
p4AudibleRefresh();
assert(strstr(text(p4SoundButtonText),"0 of 4 custom alerts on")&&strstr(text(p4SoundButtonText),"sound on"));
const auto soundBase=fixtureRequests;
lv_event_send(p4SoundButton,LV_EVENT_CLICKED,nullptr);assert(p4SoundOverlay&&!p4RuleEditor);
lv_obj_update_layout(lv_scr_act());assert(lv_obj_get_width(p4SoundOverlay)==1024&&lv_obj_get_height(p4SoundOverlay)==600);
assert(lv_obj_has_flag(p4SoundOverlay,LV_OBJ_FLAG_CLICKABLE));
assert(!strcmp(text(lv_obj_get_child(p4SoundEnabled,0)),"ON")&&!strcmp(text(lv_obj_get_child(p4SoundCustom,0)),"ON"));
assert(!strcmp(text(p4SoundVolumeValue),"40%")&&lv_obj_has_state(p4SoundTone[0],LV_STATE_CHECKED));
assert(!strcmp(text(p4SoundRowTitle[0]),"Coolant above 225 °F")&&!strcmp(text(p4SoundRowTitle[3]),"Engine RPM above 3800 rpm")&&strstr(text(p4SoundRowState[0]),"Off"));
assert(!strcmp(text(lv_obj_get_child(p4SoundRowOn[0],0)),"OFF")&&fixtureRequests==soundBase);
render("/tmp/p4-test-sound.ppm");
{
  // Volume applies at once; a second tap waits for the first answer, then goes with the new revision.
  lv_obj_t *volumePlus=lv_obj_get_child(lv_obj_get_parent(p4SoundVolumeValue),lv_obj_get_index(p4SoundVolumeValue)-1);
  lv_event_send(volumePlus,LV_EVENT_CLICKED,nullptr);
  assert(fixtureRequests==soundBase+1&&fixtureRequest.command==audible::Command::Save&&fixtureRequest.settings.volume==50&&fixtureRequest.revision==3);
  assert(fixtureRequest.settings.rules[0].debounceMs==3751);
  lv_event_send(volumePlus,LV_EVENT_CLICKED,nullptr);
  assert(fixtureRequests==soundBase+1&&!strcmp(text(p4SoundVolumeValue),"60%")&&!strcmp(text(p4SoundMessage),"Saving..."));
  ++fixtureView.response;fixtureView.revision=4;fixtureView.settings.volume=50;p4AudibleRefresh();
  assert(fixtureRequests==soundBase+2&&fixtureRequest.settings.volume==60&&fixtureRequest.revision==4);
  ++fixtureView.response;fixtureView.revision=5;fixtureView.settings.volume=60;p4AudibleRefresh();
  assert(!strcmp(text(p4SoundMessage),"Saved.")&&!strcmp(text(p4SoundVolumeValue),"60%"));
}
{
  // A custom alert turns on from the list and shows what it watches.
  lv_event_send(p4SoundRowOn[0],LV_EVENT_CLICKED,nullptr);
  assert(fixtureRequests==soundBase+3&&fixtureRequest.settings.rules[0].enabled&&fixtureRequest.settings.volume==60);
  ++fixtureView.response;fixtureView.revision=6;fixtureView.settings=fixtureRequest.settings;
  fixtureView.custom[0].fresh=true;fixtureView.custom[0].sampleMs=1;fixtureView.custom[0].value=201;p4AudibleRefresh();
  assert(strstr(text(p4SoundRowState[0]),"Watching")&&strstr(text(p4SoundRowState[0]),"201 °F"));
  assert(!strcmp(text(lv_obj_get_child(p4SoundRowOn[0],0)),"ON"));
  p4AudibleRefresh();assert(strstr(text(p4SoundButtonText),"1 of 4 custom alerts on"));
}
{
  // A tone tap chooses it, then plays that tone.
  lv_event_send(p4SoundTone[3],LV_EVENT_CLICKED,nullptr);
  assert(fixtureRequests==soundBase+4&&fixtureRequest.command==audible::Command::Save&&fixtureRequest.settings.tone==audible::Tone::Rising);
  ++fixtureView.response;fixtureView.revision=7;fixtureView.settings=fixtureRequest.settings;p4AudibleRefresh();
  assert(fixtureRequests==soundBase+5&&fixtureRequest.command==audible::Command::Preview&&fixtureRequest.tone==audible::Tone::Rising);
  ++fixtureView.response;p4AudibleRefresh();assert(lv_obj_has_state(p4SoundTone[3],LV_STATE_CHECKED));
}
{
  // A refused save says why and shows what the scanner kept.
  lv_event_send(p4SoundCustom,LV_EVENT_CLICKED,nullptr);
  assert(fixtureRequests==soundBase+6&&fixtureRequest.settings.customMute);
  ++fixtureView.response;snprintf(fixtureView.message,sizeof(fixtureView.message),"Settings changed; reopen the controls.");p4AudibleRefresh();
  assert(strstr(text(p4SoundMessage),"Settings changed")&&!strcmp(text(lv_obj_get_child(p4SoundCustom,0)),"ON"));
}
{
  // Rule editor: pick a measurement, steppers, range check, Save sends the rule.
  lv_event_send(p4SoundRowEdit[1],LV_EVENT_CLICKED,nullptr);assert(p4RuleEditor);
  assert(!strcmp(text(lv_obj_get_child(p4RuleOn,0)),"Alert: ON"));
  lv_event_send(p4RuleSensor[(int)audible::Sensor::Battery],LV_EVENT_CLICKED,nullptr);
  assert(!strcmp(text(p4RuleThreshold),"12 V")&&!strcmp(text(p4RuleMargin),"0.3 V")&&lv_obj_has_state(p4RuleDir[1],LV_STATE_CHECKED));
  assert(strstr(text(p4RuleSummary),"Battery goes below 12 V for 10 seconds"));  // the slot's default delay
  lv_event_send(p4RuleDelay[0],LV_EVENT_CLICKED,nullptr);assert(strstr(text(p4RuleSummary),"for 2 seconds"));
  lv_event_send(p4RuleDelay[2],LV_EVENT_CLICKED,nullptr);assert(strstr(text(p4RuleSummary),"for 10 seconds"));
  lv_obj_t *thresholdPlus=lv_obj_get_child(p4RuleEditor,lv_obj_get_index(p4RuleThreshold)-1);
  lv_obj_t *thresholdMinus=lv_obj_get_child(p4RuleEditor,lv_obj_get_index(p4RuleThreshold)-2);
  lv_event_send(thresholdPlus,LV_EVENT_SHORT_CLICKED,nullptr);assert(!strcmp(text(p4RuleThreshold),"12.1 V"));
  lv_event_send(thresholdMinus,LV_EVENT_SHORT_CLICKED,nullptr);assert(p4RuleDraft.threshold==12);
  p4RuleDraft.threshold=31.9;
  for(int i=0;i<5;i++)lv_event_send(thresholdPlus,LV_EVENT_LONG_PRESSED_REPEAT,nullptr);
  assert(p4RuleDraft.threshold==32&&lv_obj_has_state(p4RuleSave,LV_STATE_DISABLED)&&strstr(text(p4RuleRange),"clear point"));
  render("/tmp/p4-test-sound-validation.ppm");
  for(int i=0;i<3;i++)lv_event_send(thresholdMinus,LV_EVENT_SHORT_CLICKED,nullptr);
  assert(!strcmp(text(p4RuleThreshold),"31.7 V")&&!lv_obj_has_state(p4RuleSave,LV_STATE_DISABLED));
  lv_obj_t *marginMinus=lv_obj_get_child(p4RuleEditor,lv_obj_get_index(p4RuleMargin)-2);
  for(int i=0;i<10;i++)lv_event_send(marginMinus,LV_EVENT_SHORT_CLICKED,nullptr);
  assert(p4RuleDraft.hysteresis==0.1);
  render("/tmp/p4-test-sound-rule.ppm");
  lv_event_send(p4RuleSave,LV_EVENT_CLICKED,nullptr);assert(!p4RuleEditor);
  const auto &r=fixtureRequest.settings.rules[1];
  assert(fixtureRequests==soundBase+7&&r.enabled&&r.sensor==audible::Sensor::Battery&&r.direction==audible::Direction::Below);
  assert(r.threshold==31.7&&r.hysteresis==0.1&&r.debounceMs==10000&&fixtureRequest.settings.rules[0].enabled);
  ++fixtureView.response;fixtureView.revision=8;fixtureView.settings=fixtureRequest.settings;p4AudibleRefresh();
  assert(!strcmp(text(p4SoundRowTitle[1]),"Battery below 31.7 V"));
  // Cancel sends nothing.
  lv_event_send(p4SoundRowEdit[2],LV_EVENT_CLICKED,nullptr);assert(p4RuleEditor);
  lv_event_send(p4RuleSensor[(int)audible::Sensor::Oil],LV_EVENT_CLICKED,nullptr);
  p4RuleClose(nullptr);assert(!p4RuleEditor&&fixtureRequests==soundBase+7);
}
{
  // A sounding alert offers Silence for its own episode.
  fixtureView.custom[1].active=true;fixtureView.custom[1].generation=9;p4AudibleRefresh();
  assert(!hidden(p4SoundRowAck[1])&&hidden(p4SoundRowEdit[1])&&strstr(text(p4SoundRowState[1]),"ALERT"));
  render("/tmp/p4-test-sound-active.ppm");
  lv_event_send(p4SoundRowAck[1],LV_EVENT_CLICKED,nullptr);
  assert(fixtureRequests==soundBase+8&&fixtureRequest.command==audible::Command::Acknowledge&&fixtureRequest.rule==1&&fixtureRequest.generation==9);
  fixtureView.custom[1]={};++fixtureView.response;p4AudibleRefresh();
}
{
  // While moving, rule editing says why; sound and on/off still work.
  p4Snapshot.connected=true;p4Snapshot.generation=80;p4Snapshot.admittedAt=now;live(17,60);p4UpdateUi();
  p4AudibleRefresh();assert(!hidden(p4SoundLock));
  lv_event_send(p4SoundRowEdit[0],LV_EVENT_CLICKED,nullptr);
  assert(!p4RuleEditor&&strstr(text(lv_obj_get_child(p4Toast,0)),"Stop the vehicle"));
  const auto before=fixtureRequests;
  lv_event_send(p4SoundRowOn[1],LV_EVENT_CLICKED,nullptr);assert(fixtureRequests==before+1&&!fixtureRequest.settings.rules[1].enabled);
  ++fixtureView.response;fixtureView.revision=9;fixtureView.settings=fixtureRequest.settings;
  p4Snapshot={};now+=11000;p4UpdateUi();p4AudibleRefresh();assert(hidden(p4SoundLock));
}
{
  // Speaker failure: says so; rules can still change, sounds cannot be turned on.
  fixtureView.hardware=audible::HardwareStatus::Failed;fixtureView.settings.enabled=false;now+=10000;p4AudibleRefresh();
  assert(strstr(text(p4SoundMessage),"Speaker unavailable"));
  const auto before=fixtureRequests;
  lv_event_send(p4SoundEnabled,LV_EVENT_CLICKED,nullptr);
  assert(fixtureRequests==before&&strstr(text(p4SoundMessage),"speaker is not ready"));
  fixtureView.hardware=audible::HardwareStatus::Ready;fixtureView.settings.enabled=true;now+=10000;p4AudibleRefresh();
}
assert(p4AlertsShared.rows[0].active&&queued==operatorCount);
p4SoundClose(nullptr);assert(!p4SoundOverlay&&!p4RuleEditor);
lv_mem_monitor_t sm;lv_mem_monitor(&sm);const size_t soundFree=sm.free_size;
for(int i=0;i<30;++i){p4SoundOpen(nullptr);lv_event_send(p4SoundRowEdit[0],LV_EVENT_CLICKED,nullptr);p4SoundClose(nullptr);}
lv_mem_monitor(&sm);assert(sm.free_size+1000>=soundFree);
fixtureView=audible::View{};
puts("LVGL native: alerts and sound screen, immediate apply, rule on/off, tone preview, rule editor, Silence, driving lock and speaker failure PASS");
p4AlertsShared={};p4UpdateUi();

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
  char url[160];
  assert(p4CsvQrUrl("http://192.0.2.23/session","0123456789abcdef0123456789abcdef",url,sizeof(url)));
  assert(!strcmp(url,"http://192.0.2.23/api/session.csv?code=0123456789abcdef0123456789abcdef"));
  assert(!p4CsvQrUrl("http://192.0.2.23/","0123",url,sizeof(url))&&!p4CsvQrUrl("/session","0123",url,sizeof(url)));
  p4Snapshot={};p4Snapshot.connected=true;p4Snapshot.generation=4;p4Snapshot.admittedAt=now;
  live(2,12.9f);
  p4UpdateUi();
  const int before=queued;
  lv_event_send(p4Nav[P4_MORE],LV_EVENT_CLICKED,nullptr);
  assert(p4Page==P4_MORE&&!hidden(p4CsvButton)&&!lv_obj_has_state(p4CsvButton,LV_STATE_DISABLED));
  render("/tmp/p4-test-more.ppm");
  assert(p4SessionCsvMailbox.setAddress("Wi-Fi address unavailable"));
  lv_event_send(p4DriveLogsButton,LV_EVENT_CLICKED,nullptr);
  assert(p4DriveLogsPage&&p4ModalOpen()&&hidden(p4DriveLogsQr));
  assert(!strcmp(text(p4DriveLogsUrl),"Wi-Fi address unavailable"));
  assert(p4SessionCsvMailbox.setAddress("http://192.0.2.23/session"));
  p4DriveLogsRefresh();
  assert(!hidden(p4DriveLogsQr)&&!strcmp(text(p4DriveLogsUrl),"http://192.0.2.23/drives"));
  render("/tmp/p4-test-drive-logs.ppm");
  assert(p4SessionCsvMailbox.setAddress("http://192.168.4.1/session"));
  p4DriveLogsRefresh();assert(!strcmp(text(p4DriveLogsUrl),"http://192.168.4.1/drives"));
  assert(p4SessionCsvMailbox.setAddress("http://test.invalid/session"));
  p4DriveLogsRefresh();assert(hidden(p4DriveLogsQr)&&!strcmp(text(p4DriveLogsUrl),"Wi-Fi address unavailable"));
  lv_event_send(p4DriveLogsBack,LV_EVENT_CLICKED,nullptr);
  assert(!p4DriveLogsPage&&!p4ModalOpen()&&queued==before);
  assert(p4SessionCsvMailbox.setAddress("http://192.0.2.23/session"));
  lv_event_send(p4CsvButton,LV_EVENT_CLICKED,nullptr);
  assert(!hidden(p4CsvPage)&&lv_obj_has_flag(p4CsvPage,LV_OBJ_FLAG_CLICKABLE));
  assert(lv_dropdown_get_option_cnt(p4CsvMetric)==P4_METRICS&&lv_dropdown_get_selected(p4CsvMetric)==2);
  assert(csvKeys==0&&!p4CsvKey[0]&&hidden(p4CsvAlarm)&&hidden(p4CsvQr));
  assert(!strcmp(text(p4CsvSummary),"Battery (V): 1 reading, 0 blank"));
  lv_dropdown_set_selected(p4CsvMetric,0);lv_event_send(p4CsvMetric,LV_EVENT_VALUE_CHANGED,nullptr);
  assert(lv_obj_has_state(p4CsvMake,LV_STATE_DISABLED));lv_event_send(p4CsvMake,LV_EVENT_CLICKED,nullptr);assert(csvKeys==0);
  lv_dropdown_set_selected(p4CsvMetric,2);lv_event_send(p4CsvMetric,LV_EVENT_VALUE_CHANGED,nullptr);
  assert(!lv_obj_has_state(p4CsvMake,LV_STATE_DISABLED));
  lv_event_send(p4CsvMake,LV_EVENT_CLICKED,nullptr);
  assert(csvKeys==1&&strlen(p4CsvKey)==32&&!strcmp(text(p4CsvAddress),"http://192.0.2.23/session"));
  assert(!hidden(p4CsvQr)&&!hidden(p4CsvQrLabel));
  session_csv::Snapshot exported;
  assert(p4SessionCsvMailbox.read(p4CsvKey,4,now,&exported)==session_csv::Access::Ready);
  assert(exported.count==1&&exported.value[0]==12.9f&&!strcmp(exported.name,"Battery")&&!strcmp(exported.unit,"V"));
  char csvLine[session_csv::lineCapacity];assert(session_csv::line(exported,1,csvLine,sizeof(csvLine)));
  assert(strstr(csvLine,"Battery"));
  p4HistoryCount=2;p4HistoryElapsed[1]=5000;p4History[1][2]=NAN;
  p4CsvRefresh();assert(!strcmp(text(p4CsvSummary),"Battery (V): 1 reading, 0 blank"));
  lv_event_send(p4CsvMake,LV_EVENT_CLICKED,nullptr);
  assert(!strcmp(text(p4CsvSummary),"Battery (V): 1 reading, 1 blank"));
  assert(p4SessionCsvMailbox.read(p4CsvKey,4,now,&exported)==session_csv::Access::Ready);
  assert(exported.count==2&&isnan(exported.value[1]));
  p4HistoryCount=1;
  render("/tmp/p4-test-session-csv.ppm");
  now+=session_csv::lifetimeMs;p4CsvRefresh();assert(!p4CsvKey[0]&&!strlen(text(p4CsvCode))&&hidden(p4CsvQr));
  lv_event_send(p4CsvMake,LV_EVENT_CLICKED,nullptr);assert(p4CsvKey[0]);
  p4Snapshot.generation=5;p4CsvRefresh();
  assert(!p4CsvKey[0]&&lv_obj_has_state(p4CsvMake,LV_STATE_DISABLED));
  lv_event_send(p4CsvClose,LV_EVENT_CLICKED,nullptr);assert(hidden(p4CsvPage)&&queued==before);
  p4Snapshot.generation=4;
  // Export and saved history are parked tasks.
  live(17,50);p4UpdateUi();
  assert(lv_obj_has_state(p4CsvButton,LV_STATE_DISABLED)&&lv_obj_has_state(p4SavedOpen,LV_STATE_DISABLED)&&!hidden(p4ToolLock));
  p4CsvOpen(nullptr);p4MakeSavedPage(nullptr);assert(hidden(p4CsvPage)&&!p4SavedPage);
  assert(lv_obj_has_state(p4DriveLogsButton,LV_STATE_DISABLED));
  p4DriveLogsOpen(nullptr);assert(!p4DriveLogsPage);
  puts("LVGL drive archive: station/AP QR, missing/rejected address, return and moving lock PASS");
  render("/tmp/p4-test-more-locked.ppm");
  p4Snapshot.metric[17].valid=false;now+=11000;p4UpdateUi();
  assert(!lv_obj_has_state(p4SavedOpen,LV_STATE_DISABLED));
  puts("LVGL session CSV: More entry, QR link, metric selection, no-data buttons, genuine snapshot serialization, expiry, reconnect and driving lock PASS");
  lv_event_send(p4Nav[P4_DRIVE],LV_EVENT_CLICKED,nullptr);
  assert(p4Choice[0]==0);
  now+=15000;live(0,82.f);p4UpdateUi();p4TraceTick(now);
  now+=5000;live(0,88.f);p4UpdateUi();p4TraceTick(now);
  now+=30000;p4Snapshot.metric[0].valid=false;p4UpdateUi();p4TraceTick(now);
  now+=5000;live(0,93.f);p4UpdateUi();p4TraceTick(now);
  lv_event_send(p4Drive[0].card,LV_EVENT_SHORT_CLICKED,nullptr);
  assert(p4ChartOverlay&&p4ChartMetric==0&&p4ChartTarget<0);
  {const LiveFocus f=liveFocusRead();assert(f.actual==0x10&&!f.target&&int32_t(f.until-now)>0);}
  if(p4TraceReady())assert(!strcmp(text(p4ChartReading),"199 F")&&strstr(text(p4ChartTime),"Latest"));
  render("/tmp/p4-test-chart-detail.ppm");
  lv_event_send(p4ChartClose,LV_EVENT_CLICKED,nullptr);
  assert(!p4ChartOverlay&&queued==before&&!liveFocusPick(liveFocusRead(),now,0));
  // One warm-up: LVGL keeps scratch buffers after first use; repeats must stay flat.
  p4ChartDetailOpen(0);p4ChartDetailClose(nullptr);
  lv_mem_monitor_t chartMem;lv_mem_monitor(&chartMem);const size_t chartFree=chartMem.free_size;
  for(int i=0;i<30;i++){p4ChartDetailOpen(0);p4ChartDetailClose(nullptr);}
  lv_mem_monitor(&chartMem);assert(chartMem.free_size+1000>=chartFree);
  puts("LVGL trend chart: opened from a Drive tile tap, focus request, stable repeated opens PASS");
}

lv_event_send(p4Nav[P4_MORE],LV_EVENT_CLICKED,nullptr);
assert(!lv_obj_has_state(p4SavedOpen,LV_STATE_DISABLED));
lv_event_send(p4SavedOpen,LV_EVENT_CLICKED,nullptr);
assert(p4SavedPage&&hidden(p4SavedAlarm));p4SavedTick();assert(p4SavedToken&&p4HistoryBridge.selected==p4Choice[0]);
assert(!strcmp(text(p4SavedMessage),"Reading saved history…"));
p4HistoryBridge.ready=true;p4SavedTick();assert(p4SavedView.count==3);
assert(p4SavedAxes.width==1001&&p4SavedAxes.low>150&&p4SavedAxes.high>190);
assert(lv_chart_get_type(p4SavedChart)==LV_CHART_TYPE_SCATTER);
assert(lv_chart_get_point_count(p4SavedChart)==3);
auto *xs=lv_chart_get_x_array(p4SavedChart,p4SavedAverage);
assert(xs[0]==83&&xs[1]==278&&xs[2]==917);
assert(!hidden(p4SavedChart));
render("/tmp/p4-test-saved-integrated.ppm");
lv_dropdown_set_selected(p4SavedMetric,16);lv_event_send(p4SavedMetric,LV_EVENT_VALUE_CHANGED,nullptr);p4SavedTick();
assert(p4SavedView.count==0&&p4HistoryBridge.selected==16&&hidden(p4SavedChart));
p4HistoryBridge.state=P4SavedTrendJob::State::Unavailable;
p4HistoryBridge.ready=true;p4SavedTick();assert(strstr(text(p4SavedMessage),"No saved history"));
assert(!hidden(p4SavedSession)&&hidden(p4SavedLegend));
render("/tmp/p4-test-saved-no-card.ppm");
lv_event_send(p4SavedSession,LV_EVENT_CLICKED,nullptr);p4SavedTick();
assert(!p4SavedPage&&p4HistoryBridge.cancels==1&&p4ChartOverlay&&p4ChartMetric==16);
p4ChartDetailClose(nullptr);assert(!p4ChartOverlay&&p4Page==P4_MORE);
lv_mem_monitor_t histMem;lv_mem_monitor(&histMem);auto histFree=histMem.free_size;
for(int i=0;i<30;i++){p4MakeSavedPage(nullptr);p4SavedBack(nullptr);p4SavedTick();}
lv_mem_monitor(&histMem);assert(histMem.free_size+1000>=histFree);
puts("LVGL Saved history: More entry, timestamp spacing, no SD, navigation and bounded reopen PASS");

{
  // More: brightness per mode, night palette, quick mute and volume.
  const unsigned writes=nvsWrites;
  lv_obj_t *left=lv_obj_get_child(p4Pages[P4_MORE],0);
  lv_obj_t *brightMinus=lv_obj_get_child(left,lv_obj_get_index(p4BrightValue)-1);
  lv_obj_t *brightPlus=lv_obj_get_child(left,lv_obj_get_index(p4BrightValue)+1);
  for(int i=0;i<10;i++)lv_event_send(brightMinus,LV_EVENT_CLICKED,nullptr);
  assert(p4DayBright==30&&p4Backlight==30&&!strcmp(text(p4BrightValue),"30%")&&nvs["bright"][0]==30);
  lv_event_send(brightPlus,LV_EVENT_CLICKED,nullptr);assert(p4Backlight==40);
  lv_event_send(p4NightButton,LV_EVENT_CLICKED,nullptr);
  assert(p4Night&&p4Backlight==40&&nvs["night"][0]==1&&!strcmp(text(p4BrightLabel),"Brightness (night)"));
  assert(!strcmp(text(p4NightText),"DAY"));
  assert(lv_obj_get_style_bg_color(lv_scr_act(),0).full==hex(P4_NIGHT.screen));
  assert(lv_obj_get_style_bg_color(p4Drive[0].card,0).full==hex(P4_NIGHT.card));
  lv_event_send(brightPlus,LV_EVENT_CLICKED,nullptr);assert(p4NightBright==50&&p4Backlight==50&&p4DayBright==40);
  assert(nvsWrites>writes);
  render("/tmp/p4-test-more-night.ppm");
  lv_event_send(p4Nav[P4_DRIVE],LV_EVENT_CLICKED,nullptr);
  p4Snapshot={};p4Snapshot.connected=true;p4Snapshot.generation=90;p4Snapshot.admittedAt=now;
  live(0,92);live(1,104);live(2,14.1f);live(3,320);live(4,1400);live(6,330);live(7,1500);live(16,1850);live(17,0);live(8,35);
  p4UpdateUi();assert(textColor(p4Drive[0].value)==hex(P4_NIGHT.text));
  render("/tmp/p4-test-drive-night.ppm");
  lv_event_send(p4NightButton,LV_EVENT_CLICKED,nullptr);assert(!p4Night&&p4Backlight==40);
  assert(lv_obj_get_style_bg_color(lv_scr_act(),0).full==hex(P4_DAY.screen));
  const auto requests=fixtureRequests;
  fixtureView=audible::View{};fixtureView.settings.volume=40;fixtureView.revision=7;
  lv_event_send(p4MuteButton,LV_EVENT_CLICKED,nullptr);
  assert(fixtureRequests==requests+1&&fixtureRequest.command==audible::Command::Save&&fixtureRequest.settings.customMute&&fixtureRequest.revision==7);
  assert(strstr(text(lv_obj_get_child(p4Toast,0)),"Critical siren stays on"));
  lv_event_send(p4Nav[P4_MORE],LV_EVENT_CLICKED,nullptr);
  lv_obj_t *volumePlus=lv_obj_get_child(left,lv_obj_get_index(p4VolumeValue)+1);
  lv_event_send(volumePlus,LV_EVENT_CLICKED,nullptr);
  assert(fixtureRequests==requests+2&&fixtureRequest.settings.volume==50&&!fixtureRequest.settings.customMute);
  // Layout reset needs a second tap.
  p4Choice[0]=9;lv_event_send(p4LayoutReset,LV_EVENT_CLICKED,nullptr);assert(p4Choice[0]==9);
  assert(!strcmp(text(lv_obj_get_child(p4LayoutReset,0)),"Tap again to reset layout"));
  lv_event_send(p4LayoutReset,LV_EVENT_CLICKED,nullptr);assert(p4Choice[0]==0&&nvs["drive"][0]==0);
  p4Snapshot={};now+=3000;p4UpdateUi();
  puts("LVGL More: day/night brightness, night palette, NVS, quick mute, volume and two-tap layout reset PASS");
}

{
  // Trip: integrates consecutive fresh speed samples; gaps are never bridged.
  P4Trip trip;trip.reset(0);
  for(uint32_t t=1000;t<=61000;t+=1000)trip.speed(100,t);
  assert(fabs(trip.meters-100/3.6*60)<0.01&&trip.movingMs==60000);
  trip.speed(100,70000);assert(fabs(trip.meters-100/3.6*60)<0.01);
  trip.gap();trip.speed(100,71000);trip.speed(100,71000);assert(fabs(trip.meters-100/3.6*60)<0.01);
  trip.speed(2,72000);assert(trip.movingMs==61000);
  trip.sample(0,190);trip.sample(0,230);trip.sample(0,200);assert(trip.high[0]==230&&trip.low[0]==190);
  lv_event_send(p4Nav[P4_TRIP],LV_EVENT_CLICKED,nullptr);assert(p4Page==P4_TRIP);
  p4Trip.reset(now);
  p4Snapshot={};p4Snapshot.connected=true;p4Snapshot.generation=95;p4Snapshot.admittedAt=now;
  for(int i=0;i<120;i++){now+=1000;live(17,96.56f);live(0,88+i/20.f);live(16,2100);live(P4_FUEL_RATE,10);p4UpdateUi();}
  assert(!strcmp(text(p4TripValue[0]),"2.0")&&!strcmp(text(p4TripValue[1]),"0:01:59"));
  // 60 mph on 10 L/h (2.64 gal/h) is 22.7 mpg, instant and as a trip ratio.
  assert(!strcmp(text(p4TripValue[4]),"22.7")&&!strcmp(text(p4TripValue[5]),"22.7"));
  assert(strstr(text(p4TripFuelNote[0]),"2.64 gal/h")&&strstr(text(p4TripFuelNote[1]),"0.09 gal used"));
  assert(!strcmp(text(p4TripValue[2]),"60")&&strstr(text(p4TripPeak[8]),"60 mph")&&strstr(text(p4TripPeak[7]),"2100 rpm"));
  render("/tmp/p4-test-trip.ppm");
  // Stopped at idle: fuel per hour instead of MPG; the average does not move.
  for(int i=0;i<5;i++){now+=1000;live(17,0);live(16,680);live(P4_FUEL_RATE,0.6f);p4UpdateUi();}
  assert(!strcmp(text(p4TripValue[4]),"IDLE")&&strstr(text(p4TripFuelNote[0]),"0.16 gal/h")&&!strcmp(text(p4TripValue[5]),"22.7"));
  // Stale fuel flow pauses economy and shows it is waiting, without a guess.
  for(int i=0;i<20;i++){now+=1000;live(17,96.56f);live(16,2100);p4UpdateUi();}
  assert(!strcmp(text(p4TripValue[4]),"--")&&strstr(text(p4TripFuelNote[0]),"Waiting"));
  // Reconnect keeps the trip; reset takes two taps.
  ++p4Snapshot.generation;p4Snapshot.admittedAt=now;p4UpdateUi();
  assert(!strcmp(text(p4TripValue[0]),"2.3"));
  lv_event_send(p4TripReset,LV_EVENT_CLICKED,nullptr);assert(p4Trip.meters>0&&strstr(text(lv_obj_get_child(p4TripReset,0)),"Tap again"));
  lv_event_send(p4TripReset,LV_EVENT_CLICKED,nullptr);assert(p4Trip.meters==0&&!strcmp(text(p4TripValue[0]),"0.0")&&!strcmp(text(p4TripValue[5]),"--"));
  // Fill-up: first entry marks a full tank, the next one calibrates MPG.
  for(int i=0;i<12;i++){now+=1000;live(17,0);live(16,680);p4UpdateUi();}
  assert(!p4Driving());
  p4Tank.clear();p4FuelCal=1;
  lv_event_send(p4TripFill,LV_EVENT_CLICKED,nullptr);assert(p4FillOverlay&&!strcmp(lv_textarea_get_text(p4FillField),""));
  lv_textarea_set_text(p4FillField,"12");lv_event_send(p4FillSave,LV_EVENT_CLICKED,nullptr);
  assert(p4Tank.baseline&&!p4Tank.fills&&strstr(text(p4FillMessage),"Full tank marked"));
  p4Tank.tank.restore(500,60,3600000);
  lv_textarea_set_text(p4FillField,"1.");lv_event_send(p4FillSave,LV_EVENT_CLICKED,nullptr);
  assert(strstr(text(p4FillMessage),"not used")&&!p4Tank.fills);
  p4Tank.tank.restore(50,5,600000);
  lv_textarea_set_text(p4FillField,"1.5");lv_event_send(p4FillSave,LV_EVENT_CLICKED,nullptr);
  assert(strstr(text(p4FillMessage),"Too little fuel")&&!p4Tank.fills);
  p4Tank.tank.restore(500,60,3600000);
  lv_textarea_set_text(p4FillField,"17.2");lv_event_send(p4FillSave,LV_EVENT_CLICKED,nullptr);
  assert(p4Tank.fills==1&&fabs(p4FuelCal-17.2*3.785411784/60)<0.001&&strstr(text(p4FillMessage),"Calibration updated"));
  assert(strstr(text(p4FillInfo),"from 1 fill-up"));
  render("/tmp/p4-test-fillup.ppm");
  lv_event_send(p4FillClear,LV_EVENT_CLICKED,nullptr);assert(p4Tank.fills==1&&strstr(text(lv_obj_get_child(p4FillClear,0)),"Tap again"));
  lv_event_send(p4FillClear,LV_EVENT_CLICKED,nullptr);assert(!p4Tank.fills&&!p4Tank.baseline&&p4FuelCal==1);
  p4Tank.tank.restore(500,60,3600000);p4Tank.baseline=true;p4Tank.fillUp(17.2);p4FuelCal=p4Tank.factor;
  p4FillClose(nullptr);lv_timer_handler();assert(!p4FillOverlay);
  p4UpdateUi();assert(strstr(text(p4TripCalNote),"calibrated")&&strstr(text(p4TripCalNote),"1 fill-up"));
  // Moving locks the fill-up entry.
  now+=1000;live(17,50);p4UpdateUi();lv_event_send(p4TripFill,LV_EVENT_CLICKED,nullptr);assert(!p4FillOverlay);
  p4Tank.clear();p4FuelCal=1;
  p4Snapshot={};now+=11000;p4UpdateUi();
  puts("LVGL Fill-up: full tank, too-soon, calibration, two-tap clear and moving lock PASS");
  {
    // The trip is saved when the van stops and when the link drops, not only at engine stop.
    p4Snapshot={};p4Snapshot.connected=true;p4Snapshot.generation=96;p4Snapshot.admittedAt=now;live(17,50);p4UpdateUi();
    now+=20000;live(17,50);p4UpdateUi();assert(p4TripDirty);
    const uint32_t before=p4TripSavedAt;
    now+=2000;live(17,0);p4UpdateUi();assert(p4TripSavedAt!=before&&!p4TripDirty);
    now+=2000;live(17,30);p4UpdateUi();assert(p4TripDirty);
    p4Snapshot.connected=false;now+=1000;p4UpdateUi();assert(!p4TripDirty);
    p4Snapshot={};now+=11000;p4UpdateUi();
  }
  puts("LVGL Trip: distance from fresh speed only, moving time, instant/average MPG, idle fuel flow, peaks, reconnect survival and two-tap reset PASS");
}

{
  // A scheduled transmission visit or a short link loss pauses engine data
  // but keeps the session: readings dim with their age instead of vanishing.
  lv_event_send(p4Nav[P4_DRIVE],LV_EVENT_CLICKED,nullptr);
  p4Snapshot={};p4Snapshot.connected=true;p4Snapshot.generation=96;p4Snapshot.admittedAt=now;
  now+=1000;live(0,90);live(16,700);p4UpdateUi();
  const uint32_t started=p4SessionStarted;
  assert(!strcmp(text(p4Status),"ECU LINK")&&started);
  p4Snapshot.module=2;now+=30000;p4UpdateUi();
  assert(!strcmp(text(p4Status),"CHECKING TCM")&&!strcmp(text(p4EngineState),"DATA PAUSED"));
  assert(strcmp(text(p4Drive[0].value),"--")&&strstr(text(p4Drive[0].detail),"NO FRESH DATA")&&strstr(text(p4Drive[0].detail),"30 s"));
  render("/tmp/p4-test-visit.ppm");
  p4Snapshot.module=0;p4Snapshot.connected=false;now+=3000;p4UpdateUi();
  assert(strcmp(text(p4Drive[0].value),"--"));
  p4Snapshot.connected=true;now+=2000;live(0,91);p4UpdateUi();
  assert(p4SessionStarted==started&&!strcmp(text(p4Status),"ECU LINK")&&!strstr(text(p4Drive[0].detail),"NO FRESH"));
  p4Snapshot={};now+=11000;p4UpdateUi();
  puts("LVGL link pauses: transmission visit and short loss keep the session and last readings PASS");
}

{
  // Wi-Fi list: strongest entry per name, strongest first, hidden names dropped, capped.
  p4wifi::Network list[p4wifi::MaxNetworks]{};uint8_t n=0;
  n=p4wifi::merge(list,n,"Shop",-70,true);n=p4wifi::merge(list,n,"AntNet",-80,false);
  n=p4wifi::merge(list,n,"",-30,false);n=p4wifi::merge(list,n,"AntNet",-48,false);n=p4wifi::merge(list,n,"AntNet",-90,false);
  assert(n==2&&!strcmp(list[0].ssid,"AntNet")&&list[0].rssi==-48&&!strcmp(list[1].ssid,"Shop")&&list[1].open);
  for(int i=0;i<20;i++){char name[8];snprintf(name,sizeof(name),"N%d",i);n=p4wifi::merge(list,n,name,-60-i,false);}
  assert(n==p4wifi::MaxNetworks&&!strcmp(list[0].ssid,"AntNet")&&list[n-1].rssi>=-73);
  assert(p4wifi::valid("AntNet","12345678")&&p4wifi::valid("Open","")&&!p4wifi::valid("AntNet","short")&&!p4wifi::valid("","12345678"));

  // Touchscreen Wi-Fi setup: More -> Wi-Fi network scans, lists, takes a password.
  p4Snapshot={};now+=11000;p4UpdateUi();
  lv_event_send(p4Nav[P4_MORE],LV_EVENT_CLICKED,nullptr);
  assert(!hidden(p4WifiButton)&&!lv_obj_has_state(p4WifiButton,LV_STATE_DISABLED));
  lv_event_send(p4WifiButton,LV_EVENT_CLICKED,nullptr);
  assert(p4WifiOverlay&&p4ModalOpen());
  p4wifi::Request r{};assert(p4WifiTake(r)&&r.ask==p4wifi::Ask::Scan&&!p4WifiTake(r));
  p4UpdateUi();
  assert(!strcmp(text(lv_obj_get_child(p4WifiScan,0)),"Scanning...")&&lv_obj_has_state(p4WifiScan,LV_STATE_DISABLED));
  p4wifi::View v{};v.revision=1;v.scan=p4wifi::Scan::Done;v.connected=true;
  strcpy(v.ssid,"AntNet");strcpy(v.ip,"192.168.8.233");
  v.count=p4wifi::merge(v.networks,v.count,"AntNet",-48,false);
  v.count=p4wifi::merge(v.networks,v.count,"Shop Guest",-70,true);
  v.count=p4wifi::merge(v.networks,v.count,"Neighbor 5G",-85,false);
  p4WifiPublish(v);p4UpdateUi();
  assert(lv_obj_get_child_cnt(p4WifiList)==3&&strstr(text(p4WifiStatus),"Connected to AntNet")&&strstr(text(p4WifiStatus),"192.168.8.233"));
  assert(!strcmp(text(p4WifiMessage),"Tap a network to join it. Saved ones can be forgotten.")&&!lv_obj_has_state(p4WifiScan,LV_STATE_DISABLED));
  render("/tmp/p4-test-wifi-list.ppm");
  lv_obj_t *firstRow=lv_obj_get_child(p4WifiList,0);
  p4UpdateUi();assert(lv_obj_get_child(p4WifiList,0)==firstRow);  // no rebuild without a change
  swipe(800,300,300);assert(p4Page==P4_MORE&&p4WifiOverlay);

  // Short password refused locally; a valid one is queued once and the field cleared.
  lv_event_send(lv_obj_get_child(p4WifiList,0),LV_EVENT_CLICKED,nullptr);
  assert(p4WifiEntry&&hidden(p4WifiList)&&hidden(p4WifiMessage)&&!strcmp(text(p4WifiTitle),"Password for AntNet"));
  lv_obj_t *keyboard=lv_obj_get_child(p4WifiEntry,3);assert(lv_obj_check_type(keyboard,&lv_keyboard_class));
  lv_textarea_set_text(p4WifiField,"short");lv_event_send(p4WifiConnect,LV_EVENT_CLICKED,nullptr);
  assert(!p4WifiTake(r)&&strstr(text(p4WifiHint),"8 to 63"));
  lv_textarea_set_text(p4WifiField,"correct horse");
  assert(lv_textarea_get_password_mode(p4WifiField));
  render("/tmp/p4-test-wifi-password.ppm");
  lv_event_send(p4WifiReveal,LV_EVENT_CLICKED,nullptr);assert(!lv_textarea_get_password_mode(p4WifiField));
  lv_event_send(p4WifiReveal,LV_EVENT_CLICKED,nullptr);assert(lv_textarea_get_password_mode(p4WifiField));
  lv_event_send(p4WifiConnect,LV_EVENT_CLICKED,nullptr);
  assert(!p4WifiEntry&&!hidden(p4WifiList)&&!hidden(p4WifiMessage)&&!strcmp(text(p4WifiMessage),"Saving AntNet..."));
  lv_tick_inc(35);lv_timer_handler();  // async delete of the password view
  assert(p4WifiTake(r)&&r.ask==p4wifi::Ask::Connect&&!strcmp(r.ssid,"AntNet")&&!strcmp(r.password,"correct horse"));
  assert(!p4WifiPending.password[0]&&!p4WifiTake(r));
  p4UpdateUi();assert(!strcmp(text(p4WifiMessage),"Saving AntNet..."));  // loop has not answered yet
  v.revision=2;v.connected=false;v.ip[0]=0;snprintf(v.message,sizeof(v.message),"Saved. Connecting to AntNet...");
  p4WifiPublish(v);p4UpdateUi();
  assert(!strcmp(text(p4WifiMessage),"Saved. Connecting to AntNet...")&&strstr(text(p4WifiStatus),"Trying AntNet"));

  // Open network via the keyboard's OK key; Cancel returns to the list.
  lv_event_send(lv_obj_get_child(p4WifiList,1),LV_EVENT_CLICKED,nullptr);
  assert(p4WifiEntry&&!strcmp(lv_textarea_get_placeholder_text(p4WifiField),"Open network: leave blank"));
  lv_event_send(lv_obj_get_child(p4WifiEntry,3),LV_EVENT_READY,nullptr);
  lv_tick_inc(35);lv_timer_handler();
  assert(!p4WifiEntry&&p4WifiTake(r)&&!strcmp(r.ssid,"Shop Guest")&&!r.password[0]);
  lv_event_send(lv_obj_get_child(p4WifiList,2),LV_EVENT_CLICKED,nullptr);
  lv_event_send(lv_obj_get_child(p4WifiEntry,3),LV_EVENT_CANCEL,nullptr);
  lv_tick_inc(35);lv_timer_handler();
  assert(!p4WifiEntry&&!hidden(p4WifiList)&&!p4WifiTake(r));

  // Moving: scan and network choice locked, and Wi-Fi cannot be opened.
  p4Snapshot.connected=true;p4Snapshot.generation=97;p4Snapshot.admittedAt=now;live(17,50);p4UpdateUi();
  assert(p4Driving()&&!hidden(p4WifiLock)&&lv_obj_has_state(p4WifiScan,LV_STATE_DISABLED));
  lv_event_send(lv_obj_get_child(p4WifiList,0),LV_EVENT_CLICKED,nullptr);
  assert(!p4WifiEntry&&strstr(text(lv_obj_get_child(p4Toast,0)),"Stop the vehicle"));
  lv_obj_t *close=lv_obj_get_child(p4WifiOverlay,1);lv_event_send(close,LV_EVENT_CLICKED,nullptr);
  assert(!p4WifiOverlay&&!p4ModalOpen());
  p4UpdateUi();assert(lv_obj_has_state(p4WifiButton,LV_STATE_DISABLED));
  lv_event_send(p4WifiButton,LV_EVENT_CLICKED,nullptr);assert(!p4WifiOverlay);
  p4Snapshot={};now+=11000;p4UpdateUi();assert(!p4Driving());
  lv_event_send(p4WifiButton,LV_EVENT_CLICKED,nullptr);assert(p4WifiOverlay&&p4WifiTake(r));
  lv_event_send(lv_obj_get_child(p4WifiOverlay,1),LV_EVENT_CLICKED,nullptr);assert(!p4WifiOverlay);
  // Saved networks: tagged in the list, a blank password reuses the saved one, Forget is queued.
  lv_event_send(p4WifiButton,LV_EVENT_CLICKED,nullptr);assert(p4WifiOverlay&&p4WifiTake(r)&&r.ask==p4wifi::Ask::Scan);
  v.revision=3;v.message[0]=0;v.networks[0].saved=true;
  p4wifi::Network away{};strcpy(away.ssid,"Phone");away.rssi=p4wifi::OutOfRange;away.saved=true;v.networks[v.count++]=away;
  p4WifiPublish(v);p4UpdateUi();
  assert(lv_obj_get_child_cnt(p4WifiList)==4&&strstr(treeText(lv_obj_get_child(p4WifiList,0)),"Saved")&&strstr(treeText(lv_obj_get_child(p4WifiList,3)),"not in range"));
  render("/tmp/p4-test-wifi-saved.ppm");
  lv_event_send(lv_obj_get_child(p4WifiList,0),LV_EVENT_CLICKED,nullptr);
  assert(p4WifiEntry&&strstr(lv_textarea_get_placeholder_text(p4WifiField),"leave blank to use the saved password"));
  render("/tmp/p4-test-wifi-saved-entry.ppm");
  lv_event_send(p4WifiConnect,LV_EVENT_CLICKED,nullptr);lv_tick_inc(35);lv_timer_handler();
  assert(!p4WifiEntry&&p4WifiTake(r)&&r.ask==p4wifi::Ask::Connect&&!strcmp(r.ssid,"AntNet")&&!r.password[0]);
  lv_event_send(lv_obj_get_child(p4WifiList,3),LV_EVENT_CLICKED,nullptr);
  lv_obj_t *forget=nullptr;
  for(uint32_t i=0;i<lv_obj_get_child_cnt(p4WifiEntry);i++){lv_obj_t *c=lv_obj_get_child(p4WifiEntry,i);if(lv_obj_get_child_cnt(c)&&strstr(treeText(c),"Forget"))forget=c;}
  assert(forget);lv_event_send(forget,LV_EVENT_CLICKED,nullptr);lv_tick_inc(35);lv_timer_handler();
  assert(!p4WifiEntry&&p4WifiTake(r)&&r.ask==p4wifi::Ask::Forget&&!strcmp(r.ssid,"Phone")&&!strcmp(text(p4WifiMessage),"Forgetting Phone..."));
  lv_event_send(lv_obj_get_child(p4WifiOverlay,1),LV_EVENT_CLICKED,nullptr);assert(!p4WifiOverlay);
  puts("LVGL Wi-Fi: scan list, dedupe/sort, password entry and validation, open network, queued save, status, swipe, driving lock, saved networks and forget PASS");

  // Software update: the offer opens by itself when stopped, Later dismisses it,
  // Update now is queued only while stopped, and progress shows while downloading.
  {
    using S=selfupdate::State;
    assert(!hidden(p4UpdateButton)&&!strstr(treeText(p4UpdateButton),"new version"));
    selfUpdateEdit([](selfupdate::View &u){u.state=S::Available;strcpy(u.latest,"1.10.84-p4");u.notes=2;
      strcpy(u.note[0],"Updates itself over any Wi-Fi with internet");strcpy(u.note[1],"Remembers up to 8 Wi-Fi networks");
      strcpy(u.message,"A new version is ready to install.");});
    p4UpdateUi();
    assert(p4UpdOverlay&&p4ModalOpen()&&strstr(text(p4UpdStatus),"1.10.84-p4 is ready")&&strstr(text(p4UpdNotes),"What's new in 1.10.84-p4")&&strstr(text(p4UpdNotes),"Remembers up to 8"));
    assert(!hidden(p4UpdNow)&&!hidden(p4UpdLater)&&hidden(p4UpdCheck)&&hidden(p4UpdBar)&&hidden(p4UpdLock));
    render("/tmp/p4-test-update-offer.ppm");
    lv_event_send(p4UpdLater,LV_EVENT_CLICKED,nullptr);
    assert(!p4UpdOverlay&&selfUpdateTake()==selfupdate::Ask::Later);
    selfUpdateEdit([](selfupdate::View &u){u.dismissed=true;});
    p4UpdateUi();assert(!p4UpdOverlay&&strstr(treeText(p4UpdateButton),"new version"));
    lv_event_send(p4UpdateButton,LV_EVENT_CLICKED,nullptr);assert(p4UpdOverlay);
    p4Snapshot.connected=true;p4Snapshot.generation=98;p4Snapshot.admittedAt=now;live(17,50);p4UpdateUi();
    assert(p4Driving()&&!hidden(p4UpdLock)&&lv_obj_has_state(p4UpdNow,LV_STATE_DISABLED));
    lv_event_send(p4UpdNow,LV_EVENT_CLICKED,nullptr);assert(selfUpdateTake()==selfupdate::Ask::None);
    p4Snapshot={};now+=11000;p4UpdateUi();assert(!p4Driving()&&hidden(p4UpdLock));
    lv_event_send(p4UpdNow,LV_EVENT_CLICKED,nullptr);assert(selfUpdateTake()==selfupdate::Ask::Install);
    selfUpdateEdit([](selfupdate::View &u){u.state=S::Downloading;u.percent=42;strcpy(u.message,"Downloading the update...");});
    p4UpdateUi();
    assert(strstr(text(p4UpdStatus),"42%")&&!hidden(p4UpdBar)&&lv_bar_get_value(p4UpdBar)==42&&hidden(p4UpdNow)&&hidden(p4UpdCheck));
    render("/tmp/p4-test-update-download.ppm");
    selfUpdateEdit([](selfupdate::View &u){u.state=S::UpToDate;u.percent=0;strcpy(u.message,"Up to date.");});
    p4UpdateUi();
    assert(!strcmp(text(p4UpdStatus),"Up to date.")&&!hidden(p4UpdCheck)&&hidden(p4UpdNow)&&!strcmp(text(p4UpdNotes),""));
    lv_event_send(p4UpdCheck,LV_EVENT_CLICKED,nullptr);assert(selfUpdateTake()==selfupdate::Ask::Check);
    lv_event_send(lv_obj_get_child(p4UpdOverlay,1),LV_EVENT_CLICKED,nullptr);assert(!p4UpdOverlay&&!p4ModalOpen());
    selfUpdateEdit([](selfupdate::View &u){u.pendingVerify=true;});p4UpdateUi();
    selfUpdateEdit([](selfupdate::View &u){u.pendingVerify=false;});p4UpdateUi();
    assert(strstr(text(lv_obj_get_child(p4Toast,0)),"Updated to 1.10.83-native"));
    puts("LVGL software update: automatic offer, notes, Later, driving lock, queued install and check, progress, confirmation toast PASS");
  }
}

{
  // Trace ring: genuine updates only, oldest dropped when full.
  static P4TracePoint small[8];P4TraceRing r;r.bind(small,8);
  for(uint32_t t=0;t<10;t++)assert(r.add(t*100,float(t)));
  assert(r.count==8&&r.get(0).at==200&&r.newest().at==900&&!r.add(900,1)&&!r.add(800,1)&&!r.add(1000,NAN));
  assert(r.lowerBound(250)==1&&r.lowerBound(0)==0&&r.lowerBound(5000)==8);
  P4PlotPoint out[64];P4TraceStats st;
  int n=p4TracePlot(r,0,2000,1000,out,64,&st);
  assert(n==8&&st.count==8&&st.low==2&&st.high==9&&fabsf(st.mean-5.5f)<1e-4f&&st.interval==100);
  // Thinning keeps every bin's extremes: a 700 +/- 40 hunt survives 2000 -> 60 points.
  static P4TracePoint bigMemory[4096];P4TraceRing osc;osc.bind(bigMemory,4096);
  for(uint32_t i=0;i<2000;i++)osc.add(i*250,700+40*sinf(i*0.9f));
  n=p4TracePlot(osc,0,2000*250,5000,out,60,&st);
  float lo=1e9,hi=-1e9;for(int i=0;i<n;i++){lo=fminf(lo,out[i].value);hi=fmaxf(hi,out[i].value);}
  assert(n<=60&&n>=40&&lo==st.low&&hi==st.high&&st.high-st.low>79&&st.interval==250);
  for(int i=1;i<n;i++)assert(out[i].at>=out[i-1].at);
  // A silence longer than the gap limit breaks the line instead of bridging it.
  static P4TracePoint gapMemory[16];P4TraceRing g;g.bind(gapMemory,16);
  g.add(0,1);g.add(1000,2);g.add(20000,3);g.add(21000,4);
  n=p4TracePlot(g,0,30000,12000,out,64);assert(n==5&&isnan(out[2].value)&&out[3].value==3);
  P4TracePoint at;assert(p4TraceAtOrBefore(g,19999,at)&&at.value==2&&p4TraceAtOrBefore(g,0,at)&&at.value==1);
  // A stored break (target no longer applies) splits the line, collapses
  // repeats, never leads, and is left out of the stats.
  static P4TracePoint breakMemory[16];P4TraceRing b;b.bind(breakMemory,16);
  assert(!b.addBreak(5));b.add(0,680);b.add(1000,680);
  assert(b.addBreak(1000)&&b.newest().at==1001&&!b.addBreak(1500)&&b.count==3);
  b.add(2000,690);b.add(3000,690);
  n=p4TracePlot(b,0,4000,12000,out,64,&st);
  assert(n==5&&isnan(out[2].value)&&out[3].value==690&&st.count==4&&st.low==680&&st.high==690);
  assert(p4TraceAtOrBefore(b,1500,at)&&isnan(at.value));
  n=p4TracePlot(b,0,4000,12000,out,9,&st);assert(n>=3&&!isnan(out[0].value));  // thinned path keeps the break
  {bool br=false;for(int i=0;i<n;i++)br|=isnan(out[i].value);assert(br);}
  // Engine session identity: visits and short losses continue it; only ten
  // minutes without any engine reply (parked) starts a fresh one.
  assert(!engineSessionContinues(1000,0,false)&&engineSessionContinues(20000,5000,true));
  assert(engineSessionContinues(ENGINE_SESSION_CONTINUE_MS-1,0,true)&&!engineSessionContinues(ENGINE_SESSION_CONTINUE_MS,0,true));
  assert(engineSessionContinues(5000,0xFFFFF000u,true));  // millis rollover
  float mn,mx,step;int iv;
  p4NiceAxis(655,748,mn,mx,step,iv);assert(mn==650&&mx==750&&step==25&&iv==4);
  p4NiceAxis(14.1f,14.1f,mn,mx,step,iv);assert(iv>=1&&iv<=6&&mn<=13.96f&&mx>=14.24f);
  p4NiceAxis(NAN,NAN,mn,mx,step,iv);assert(mx>mn&&iv>=1);
  // Poller focus: actual, target, actual, normal rotation; expiry ends it.
  const LiveFocus f{0x10,0x30,1000};
  assert(liveFocusPick(f,500,0)==0x10&&liveFocusPick(f,500,1)==0x30&&liveFocusPick(f,500,2)==0x10&&!liveFocusPick(f,500,3));
  assert(!liveFocusPick(f,1000,0)&&liveFocusPick(LiveFocus{0x12,0,1000},0,1)==0x12);
  assert(liveFocusCycle(100,8)==4&&liveFocusCycle(300,8)==3&&liveFocusCycle(800,8)==1);
  assert(liveFocusCycle(700,8)==2&&liveFocusCycle(UINT32_MAX,8)==1&&liveFocusCycle(300,0)==1);
  for(uint32_t gap:{100u,300u,700u,800u,1500u}){
    const auto cycle=liveFocusCycle(gap,8);
    uint32_t normal=0,actual=0,target=0;
    for(uint32_t i=0;i<cycle*8*2;i++){
      const auto g=liveFocusPick(f,500,i,cycle);
      if(!g)normal++;else if(g==0x10)actual++;else if(g==0x30)target++;
    }
    assert(normal==16&&8*cycle*(gap+500)<=20000);
    assert(cycle==1?(!actual&&!target):(actual&&target));
  }
  puts("Trend trace: ring, min/max thinning, gap breaks, nice axis and poller focus pattern PASS");

  // RPM hunting at idle, updated every 0.5 s, with the ECU idle target.
  lv_event_send(p4Nav[P4_DRIVE],LV_EVENT_CLICKED,nullptr);
  p4Snapshot={};p4Snapshot.connected=true;p4Snapshot.generation=300;p4Snapshot.admittedAt=now;
  p4UpdateUi();p4TraceTick(now);
  for(int i=0;i<120;i++){
    now+=500;live(16,700+45*sinf(i*1.3f));live(17,0);
    if(i%4==0)live(P4_IDLE_TARGET,680);
    p4TraceTick(now);
  }
  p4UpdateUi();
  p4ChartDetailOpen(16);
  assert(p4ChartOverlay&&p4ChartMetric==16&&p4ChartTarget==P4_IDLE_TARGET);
  {const LiveFocus focus=liveFocusRead();assert(focus.actual==0x10&&focus.target==0x30);}
  if(p4TraceReady()){
    assert(p4Trace[16].count==120&&p4Trace[P4_IDLE_TARGET].count==30);
    int points=0,targets=0;lv_coord_t ylo=1000,yhi=0;
    for(int i=0;i<P4_PLOT;i++){
      if(p4ChartAY[i]!=LV_CHART_POINT_NONE){points++;if(p4ChartAY[i]<ylo)ylo=p4ChartAY[i];if(p4ChartAY[i]>yhi)yhi=p4ChartAY[i];}
      if(p4ChartTY[i]!=LV_CHART_POINT_NONE)targets++;
    }
    assert(points==120&&targets==30&&yhi-ylo>500);  // the hunt fills the plot height
    assert(strstr(text(p4ChartTargetText),"Idle target 680 rpm")&&strstr(text(p4ChartStats),"every 0.5 s")&&strstr(text(p4ChartStats),"Swing"));
    assert(lv_obj_get_style_width(p4ChartDetail,LV_PART_INDICATOR)==6);  // sparse: sample dots shown
    assert(lv_obj_has_state(p4ChartWindowButton[0],LV_STATE_CHECKED)&&hidden(p4ChartLive)&&!strcmp(text(p4ChartXLabel[4]),"now"));
    render("/tmp/p4-test-chart-rpm.ppm");
    // Drag to inspect pauses the view at that sample; Live resumes.
    lv_obj_update_layout(lv_scr_act());
    lv_area_t plot;lv_obj_get_coords(p4ChartDetail,&plot);
    hold(plot.x1+(plot.x2-plot.x1)/4,(plot.y1+plot.y2)/2,100);
    assert(p4ChartPaused&&p4ChartInspecting&&!hidden(p4ChartLive)&&!hidden(p4ChartMarker)&&strstr(text(p4ChartTime),"At 00:1"));
    render("/tmp/p4-test-chart-inspect.ppm");
    const uint32_t paused=p4ChartT1;
    now+=2000;live(16,705);p4TraceTick(now);assert(p4ChartT1==paused);  // frozen while inspecting
    lv_event_send(p4ChartLive,LV_EVENT_CLICKED,nullptr);
    assert(!p4ChartPaused&&!p4ChartInspecting&&hidden(p4ChartLive)&&strstr(text(p4ChartTime),"Latest"));
    // Driving: the ECU keeps reporting the warm-idle target, but it is not a
    // goal for RPM while moving, so its line stops and the readout says why.
    const uint32_t idleTargets=p4Trace[P4_IDLE_TARGET].count;
    for(int i=0;i<40;i++){now+=500;live(17,60);live(16,1800);if(i%4==0)live(P4_IDLE_TARGET,680);p4TraceTick(now);}
    assert(p4Trace[P4_IDLE_TARGET].count==idleTargets+1&&isnan(p4Trace[P4_IDLE_TARGET].newest().value));
    p4ChartForce=true;p4ChartDetailRefresh();
    assert(strstr(text(p4ChartTargetText),"only applies when stopped")&&strstr(text(p4ChartLegend),"while stopped"));
    for(int i=0;i<8;i++){now+=500;live(17,0);live(16,690);if(i%4==0)live(P4_IDLE_TARGET,680);p4TraceTick(now);}
    assert(isfinite(p4Trace[P4_IDLE_TARGET].newest().value));
    p4ChartForce=true;p4ChartDetailRefresh();assert(strstr(text(p4ChartTargetText),"Idle target 680 rpm"));
    // Twelve more minutes: the 15 min window thins but keeps the swing; no dots.
    for(int i=0;i<2880;i++){now+=250;live(16,700+45*sinf(i*1.3f));p4TraceTick(now);}
    lv_event_send(p4ChartWindowButton[2],LV_EVENT_CLICKED,nullptr);
    points=0;for(int i=0;i<P4_PLOT;i++)if(p4ChartAY[i]!=LV_CHART_POINT_NONE)points++;
    assert(points>200&&points<=P4_PLOT&&lv_obj_get_style_width(p4ChartDetail,LV_PART_INDICATOR)==0);
    assert(lv_obj_has_state(p4ChartWindowButton[2],LV_STATE_CHECKED)&&!lv_obj_has_state(p4ChartWindowButton[0],LV_STATE_CHECKED));
    render("/tmp/p4-test-chart-15min.ppm");
    lv_event_send(p4ChartWindowButton[3],LV_EVENT_CLICKED,nullptr);
    assert(p4ChartT0==0&&lv_obj_has_state(p4ChartWindowButton[3],LV_STATE_CHECKED));
    // A target channel opened directly shows its actual with the target line.
    p4ChartDetailClose(nullptr);p4ChartDetailOpen(6);assert(p4ChartMetric==3&&p4ChartTarget==6);
  } else {
    assert(!hidden(p4ChartEmpty)&&strstr(text(p4ChartEmpty),"PSRAM"));
  }
  p4ChartDetailClose(nullptr);
  assert(!p4ChartOverlay&&!liveFocusPick(liveFocusRead(),now,0));
  lv_mem_monitor_t chartMem;lv_mem_monitor(&chartMem);const size_t chartFree=chartMem.free_size;
  for(int i=0;i<20;i++){p4ChartDetailOpen(16);p4ChartDetailClose(nullptr);}
  lv_mem_monitor(&chartMem);assert(chartMem.free_size+1000>=chartFree);
  p4Snapshot={};now+=11000;p4UpdateUi();
  puts("LVGL trend chart: idle RPM hunt with idle target (stopped only), inspect/pause/live, windows, thinning, sample dots and focus PASS");
}
lv_event_send(p4Nav[P4_DRIVE],LV_EVENT_CLICKED,nullptr);
{
  // Transmission on the Drive page: gear letters, ATF temperature, limp flag.
  p4Snapshot.connected=true;p4Snapshot.generation=90;p4Snapshot.admittedAt=now;
  live(P4_GEAR,3);live(P4_TRANS_TEMP,82);p4UpdateUi();
  assert(!strcmp(text(p4Drive[4].value),"3")&&!strcmp(text(p4Drive[4].unit),"")&&!strcmp(text(p4Drive[4].detail),"TRANS 180 F"));
  live(P4_GEAR,-1);p4UpdateUi();assert(!strcmp(text(p4Drive[4].value),"R"));
  live(P4_GEAR,-2);p4UpdateUi();assert(!strcmp(text(p4Drive[4].value),"P"));
  live(P4_GEAR,0);p4UpdateUi();assert(!strcmp(text(p4Drive[4].value),"N"));
  render("/tmp/p4-test-drive-gear.ppm");
  assert(p4Level(P4_TRANS_TEMP,120,true)==health::Level::Warn&&p4Level(P4_TRANS_TEMP,131,true)==health::Level::Bad);
  char v[24];p4Number(P4_TRANS_LIMP,1,v,sizeof v);assert(!strcmp(v,"YES"));
  p4Format(P4_SHIFT_PRESSURE,p4American(P4_SHIFT_PRESSURE,10000),v,sizeof v);assert(!strcmp(v,"145.0 psi"));
  p4Snapshot={};now+=30000;p4UpdateUi();
  puts("LVGL transmission: gear letters, ATF detail, limp and pressure units PASS");
}
{
  // Faults page: codes with descriptions, sub-fault meaning and the walkthrough.
  P4FaultsSnapshot f{};
  f.module[0].baseline=true;f.module[0].count=2;f.module[0].scannedAgoMs=180000;
  f.module[0].codes[0]={0x1330,0x60,true,{DTC_CR2_MASK,8,DTC_DETAIL_OK,0}};
  f.module[0].codes[1]={0x2200,0x20,false,{0,0,DTC_DETAIL_FAILED,0x12}};
  f.module[1].baseline=true;f.module[1].count=1;
  f.module[1].codes[0]={0x2315,0x00,false,{DTC_EGS_SYMPTOM,35,DTC_DETAIL_OK,0}};
  auto &freeze=f.transmissionFrames[0];freeze.state=egs_snapshot::State::Available;
  freeze.history=egs_snapshot::History::FirstAndLast;
  freeze.first={400000,134,0,600,40,13,13,8,uint8_t(egs_snapshot::Distance|egs_snapshot::Voltage|
    egs_snapshot::Temperature|egs_snapshot::OutputSpeed|egs_snapshot::TurbineSpeed)};
  freeze.last=freeze.first;freeze.last.defined=egs_snapshot::OutputSpeed;
  f.revision=1;p4FaultsShared=f;
  lv_event_send(p4Nav[P4_FAULTS],LV_EVENT_CLICKED,nullptr);
  assert(p4Page==P4_FAULTS&&!hidden(p4Pages[P4_FAULTS]));
  assert(!strcmp(text(lv_obj_get_child(p4FaultTabs[0],0)),"Engine (2)")&&strstr(text(p4FaultSummary),"2 codes")&&strstr(text(p4FaultSummary),"3 min ago"));
  assert(lv_obj_get_child_cnt(p4FaultList)==2);
  assert(strstr(text(p4FaultTitle),"P1330")&&strstr(text(p4FaultStatus),"Failure mask 8")&&strstr(text(p4FaultStatus),"Active")&&strstr(text(p4FaultStatus),"NEW"));
  assert(strstr(treeText(p4FaultBody),"Starter relay")&&strstr(treeText(p4FaultBody),"Open circuit")&&!strstr(treeText(p4FaultBody),"Short circuit")&&strstr(treeText(p4FaultBody),"This failure"));
  assert(!lv_obj_has_state(p4FaultGuide,LV_STATE_DISABLED)&&strstr(text(p4FaultGuideNote),"1 procedure match"));
  render("/tmp/p4-test-faults.ppm");
  // The NEW code shown first is queued as seen, once; codes already read are not.
  assert(p4FaultSeenShared.count==1&&p4FaultSeenShared.item[0].module==0&&p4FaultSeenShared.item[0].raw==0x1330);
  p4FaultsRefresh(true);assert(p4FaultSeenShared.count==1);
  // A code the reference does not have, with a failed sub-fault read.
  lv_event_send(lv_obj_get_child(p4FaultList,1),LV_EVENT_CLICKED,nullptr);
  assert(strstr(text(p4FaultTitle),"P2200")&&strstr(treeText(p4FaultBody),"not in this module")&&strstr(text(p4FaultStatus),"read failed (NRC 0x12)"));
  assert(lv_obj_has_state(p4FaultGuide,LV_STATE_DISABLED));
  {const P4FaultSeen seen=p4FaultTakeSeen();assert(seen.count==1&&p4FaultSeenShared.count==0);}
  // Transmission tab: EGS symptom by value.
  lv_event_send(p4FaultTabs[1],LV_EVENT_CLICKED,nullptr);
  assert(strstr(text(p4FaultTitle),"P2315")&&strstr(treeText(p4FaultBody),"Signal offline")&&strstr(text(p4FaultStatus),"Symptom 35"));
  assert(strstr(treeText(p4FaultBody),"Freeze frame")&&strstr(treeText(p4FaultBody),"104 °F"));
  assert(strstr(treeText(p4FaultBody),"13.4 V")&&strstr(treeText(p4FaultBody),"0 rpm"));
  assert(strstr(treeText(p4FaultBody),"P actual / P target"));
  assert(strstr(treeText(p4FaultBody),"Last occurrence")&&strstr(treeText(p4FaultBody),"Not available"));
  render("/tmp/p4-test-faults-trans.ppm");
  lv_obj_scroll_to_y(p4FaultBody,lv_obj_get_scroll_bottom(p4FaultBody),LV_ANIM_OFF);
  render("/tmp/p4-test-faults-trans-freeze.ppm");
  freeze.history=egs_snapshot::History::FirstOnly;freeze.first.temperatureC=45;f.revision++;p4FaultsShared=f;
  p4FaultsRefresh();assert(!strstr(treeText(p4FaultBody),"Last occurrence")&&strstr(treeText(p4FaultBody),"113 °F"));
  freeze.state=egs_snapshot::State::ReadFailed;f.revision++;p4FaultsShared=f;
  p4FaultsRefresh();assert(!strstr(treeText(p4FaultBody),"113 °F")&&strstr(treeText(p4FaultBody),"could not be read"));

  // Clear codes: the first tap arms, the second queues the shown module, the result is toasted.
  {
    lv_obj_t *label=lv_obj_get_child(p4FaultClearButton,0);
    assert(strstr(text(label),"Clear codes")&&!lv_obj_has_state(p4FaultClearButton,LV_STATE_DISABLED));
    lv_event_send(p4FaultClearButton,LV_EVENT_CLICKED,nullptr);
    assert(!strcmp(text(label),"Tap to confirm")&&!p4FaultClearShared.asked);
    render("/tmp/p4-test-faults-clear-armed.ppm");
    lv_event_send(p4FaultClearButton,LV_EVENT_CLICKED,nullptr);
    assert(p4FaultClearShared.asked&&p4FaultClearShared.module==2&&!strcmp(text(label),"Clearing..."));
    lv_event_send(p4FaultClearButton,LV_EVENT_CLICKED,nullptr);assert(p4FaultClearShared.module==2);
    p4FaultClearShared.asked=false;p4FaultClearShared.status=200;p4FaultClearShared.done++;
    snprintf(p4FaultClearShared.message,sizeof(p4FaultClearShared.message),"The new transmission scan reports no codes.");
    p4FaultsRefresh();
    assert(strstr(text(label),"Clear codes")&&!hidden(p4Toast)&&strstr(text(lv_obj_get_child(p4Toast,0)),"reports no codes"));
    // An armed tap expires after four seconds.
    lv_event_send(p4FaultClearButton,LV_EVENT_CLICKED,nullptr);assert(!strcmp(text(label),"Tap to confirm"));
    now+=4100;p4FaultsRefresh();assert(strstr(text(label),"Clear codes"));
  }
  // Walkthrough: review, a step, an answer with a target, back, a result, full text, close.
  lv_event_send(p4FaultTabs[0],LV_EVENT_CLICKED,nullptr);
  lv_mem_monitor_t guideMem;lv_mem_monitor(&guideMem);const size_t guideFree=guideMem.free_size;
  lv_event_send(p4FaultGuide,LV_EVENT_CLICKED,nullptr);
  assert(p4GuidePage&&p4ModalOpen()&&!strcmp(text(p4GuideTitle),"Procedure overview")&&strstr(text(p4GuideEyebrow),"CR2")&&strstr(text(p4GuideEyebrow),"P1330"));
  render("/tmp/p4-test-guide-review.ppm");
  p4GuideStart(nullptr);
  assert(p4GuideDepth==1&&!strcmp(text(p4GuideTitle),"Step 1 of 2"));
  {
    // The step is laid out: numbered actions, a re-cased warning, the note, the question last.
    const char *t=treeText(lv_obj_get_child(p4GuideArea,0));
    assert(strstr(t,"1\nTurn the ignition off.")&&strstr(t,"NOTE\nCheck connectors - Clean/repair as necessary."));
    assert(strstr(t,"WARNING\nDo not stand in a direct line with the fan. Do not put your hands near the pulleys."));
    assert(strstr(t,"2\nMeasure the resistance of the Starter Relay circuit between the ECM harness connector and the relay."));
    assert(!strstr(t,"Is the resistance below")&&!strchr(t,'\x02')&&!strchr(t,'\x03'));
    // The question heads the answer column.
    assert(strstr(treeText(lv_obj_get_child(p4GuideArea,1)),"QUESTION\nIs the resistance below 5.0 ohms?\n"));
  }
  render("/tmp/p4-test-guide-step.ppm");
  lv_obj_t *answers=lv_obj_get_child(p4GuideArea,1);
  assert(lv_obj_get_child_cnt(answers)==4&&strstr(text(lv_obj_get_child(lv_obj_get_child(answers,2),0)),"Step 2"));
  lv_event_send(lv_obj_get_child(answers,2),LV_EVENT_CLICKED,nullptr);
  assert(p4GuideDepth==2&&!strcmp(text(p4GuideTitle),"Step 2 of 2"));
  answers=lv_obj_get_child(p4GuideArea,1);
  assert(lv_obj_has_state(lv_obj_get_child(answers,0),LV_STATE_DISABLED));  // unresolved branch
  p4GuideBack(nullptr);assert(p4GuideDepth==1);
  answers=lv_obj_get_child(p4GuideArea,1);
  lv_event_send(lv_obj_get_child(answers,3),LV_EVENT_CLICKED,nullptr);
  assert(p4GuideDepth==2&&!strcmp(text(p4GuideTitle),"Step 1 result"));
  assert(strstr(treeText(p4GuideArea),"Replace the Starter Relay in accordance with the Service Information.")&&strstr(treeText(p4GuideArea),"AFTER THE REPAIR\nPerform ROAD TEST VERIFICATION - VER-2."));
  render("/tmp/p4-test-guide-result.ppm");
  p4GuideShowFull(nullptr);assert(!strcmp(text(p4GuideTitle),"Full procedure"));
  {
    const char *t=treeText(p4GuideArea);
    assert(strstr(t,"Possible causes")&&strstr(t,"Step 1\n")&&strstr(t,"Step 2\n")&&strstr(t,"1.  Turn the ignition off."));
    assert(strstr(t,"Yes   " LV_SYMBOL_RIGHT "  Step 2")&&strstr(t,"\n      AFTER THE REPAIR  Perform ROAD TEST VERIFICATION - VER-2.")&&strstr(t,"\n2.  Measure the resistance"));
  }
  render("/tmp/p4-test-guide-full.ppm");
  p4GuideReturn(nullptr);assert(!strcmp(text(p4GuideTitle),"Step 1 result"));
  p4GuideClose(nullptr);assert(!p4GuidePage);
  // Reopening offers to continue where it was left.
  lv_event_send(p4FaultGuide,LV_EVENT_CLICKED,nullptr);
  assert(p4GuidePage&&p4GuideSavedFor(p4GuideProc));p4GuideResume(nullptr);assert(p4GuideDepth==2);
  p4GuideClose(nullptr);
  // Procedure library for the module, then all modules.
  lv_event_send(p4FaultTabs[1],LV_EVENT_CLICKED,nullptr);
  p4FaultLibraryClicked(nullptr);
  assert(p4GuidePage&&p4GuideLibrary&&p4GuideEntryCount==1&&!strcmp(text(p4GuideTitle),"Procedure library"));
  render("/tmp/p4-test-guide-library.ppm");
  p4GuideLibraryClicked(nullptr);assert(p4GuideFamily<0);
  p4GuideClose(nullptr);
  for(int i=0;i<10;i++){lv_event_send(p4FaultTabs[0],LV_EVENT_CLICKED,nullptr);lv_event_send(p4FaultGuide,LV_EVENT_CLICKED,nullptr);p4GuideStart(nullptr);p4GuideShowFull(nullptr);p4GuideClose(nullptr);}
  lv_mem_monitor(&guideMem);assert(guideMem.free_size+2000>=guideFree);
  // Moving: troubleshooting will not open, and an open one closes.
  p4MovingUntil=now+10000;
  lv_event_send(p4FaultGuide,LV_EVENT_CLICKED,nullptr);assert(!p4GuidePage);
  p4MovingUntil=0;lv_event_send(p4FaultGuide,LV_EVENT_CLICKED,nullptr);assert(p4GuidePage);
  p4MovingUntil=now+10000;p4UpdateUi();assert(!p4GuidePage);p4MovingUntil=0;
  // An empty transmission scan and a module not scanned yet.
  f.module[1].count=0;f.module[0].baseline=false;f.module[0].count=0;f.revision=2;p4FaultsShared=f;
  p4FaultsRefresh();assert(!strcmp(text(p4FaultTitle),"Not scanned yet")&&hidden(p4FaultGuide));
  lv_event_send(p4FaultTabs[1],LV_EVENT_CLICKED,nullptr);assert(!strcmp(text(p4FaultTitle),"No fault codes"));
  p4FaultsShared={};lv_event_send(p4Nav[P4_DRIVE],LV_EVENT_CLICKED,nullptr);
  puts("LVGL Faults: NEW codes marked seen when shown, descriptions, sub-fault matching, walkthrough routes/back/result/full/resume, library, moving lock PASS");
}
{
  // Start-up check: opens on a new start, ticks rows as results arrive, a
  // clean result counts down and closes, a failure stays, driving closes it.
  using namespace startup;
  lv_event_send(p4Nav[P4_DRIVE],LV_EVENT_CLICKED,nullptr);
  P4StartupView &s=p4VehicleShared.startup;
  s={};s.generation=7;s.active=true;s.elapsedMs=6000;s.overall=State::Waiting;
  for(auto &i:s.item)i={State::Waiting,NAN,NAN,None};
  s.item[Idle]={State::Pass,681,680,None};s.item[Rail]={State::Pass,305,300,None};s.item[Faults]={State::Pass,2,NAN,StoredCodes};
  s.item[Transmission]={State::Pass,0,NAN,None};
  p4UpdateUi();
  assert(!hidden(p4Startup)&&p4ModalOpen()&&!strcmp(text(p4StartupTitle),"Checking the van...")&&!strcmp(text(p4StartupRowText[Charging]),"Checking..."));
  assert(!strcmp(text(p4StartupRowIcon[Idle]),LV_SYMBOL_OK)&&!strcmp(text(p4StartupRowText[Idle]),"OK"));
  swipe(800,300,300);assert(p4Page==P4_DRIVE);  // no swiping underneath
  render("/tmp/p4-test-startup-running.ppm");
  for(auto &i:s.item)if(i.state==State::Waiting)i={State::Pass,NAN,NAN,None};
  s.item[BoostSensor]={State::Pass,960,947,None};s.item[Air]={State::Pass,48,43,None};s.item[FuelSupply]={State::Pass,3.45f,2.2f,None};
  s.item[Charging]={State::Pass,14.1f,NAN,None};s.item[SensorSupply]={State::Pass,5.0f,5,None};
  s.finished=true;s.overall=State::Pass;s.elapsedMs=22000;
  p4UpdateUi();
  assert(!strcmp(text(p4StartupTitle),"All clear")&&strstr(text(p4StartupClock),"Continuing in"));
  render("/tmp/p4-test-startup-pass.ppm");
  lv_event_send(p4StartupDetails,LV_EVENT_CLICKED,nullptr);
  now+=20000;p4UpdateUi();
  assert(!hidden(p4Startup)&&!strcmp(text(p4StartupClock),"")&&strstr(text(p4StartupRowText[Rail]),"psi  /  target"));
  render("/tmp/p4-test-startup-details.ppm");
  lv_event_send(p4StartupClose,LV_EVENT_CLICKED,nullptr);assert(hidden(p4Startup)&&!p4ModalOpen());
  p4UpdateUi();assert(hidden(p4Startup));  // the same start does not reopen
  // Without Details the clean result closes on its own.
  s.generation=8;s.elapsedMs=20000;p4UpdateUi();assert(!hidden(p4Startup));
  now+=P4_STARTUP_COUNTDOWN+1000;p4UpdateUi();assert(hidden(p4Startup));
  // A failure stays on screen.
  s.generation=9;s.item[Rail]={State::Fail,210,300,None};s.item[Air]={State::Skipped,NAN,NAN,Moved};s.overall=State::Fail;
  p4UpdateUi();now+=30000;p4UpdateUi();
  assert(!hidden(p4Startup)&&!strcmp(text(p4StartupTitle),"Problem found")&&strstr(text(p4StartupRowText[Rail]),"3046 psi")&&strstr(text(p4StartupRowText[Air]),"moved"));
  render("/tmp/p4-test-startup-fail.ppm");
  p4MovingUntil=now+10000;p4UpdateUi();assert(hidden(p4Startup)&&!hidden(p4Toast));p4MovingUntil=0;
  // More > Last start-up check reopens the result with values.
  lv_event_send(p4Nav[P4_MORE],LV_EVENT_CLICKED,nullptr);
  p4StartupOpenLatest(nullptr);assert(!hidden(p4Startup)&&p4StartupExpanded);
  lv_event_send(p4StartupClose,LV_EVENT_CLICKED,nullptr);
  render("/tmp/p4-test-more-startup.ppm");
  // Wheels: an overhead view, the odd wheel out coloured.
  P4WheelView &w=p4VehicleShared.wheels;
  w={};w.source=1;w.fresh=true;w.moving=true;w.hasKmh=true;w.ageMs=800;w.samples=140;w.averageReady=true;
  const float kmh[4]={56.2f,56.3f,56.1f,59.6f},share[4]={0.001f,0.002f,0,0.062f},avg[4]={0.0f,0.001f,-0.001f,0.058f};
  for(int i=0;i<4;i++){w.kmh[i]=kmh[i];w.value[i]=kmh[i]*7.5f;w.share[i]=share[i];w.average[i]=avg[i];w.level[i]=wheels::levelOf(share[i]);}
  // Tire sensors: three assigned and heard, the rear left assigned but quiet.
  P4TpmsView &tp=p4VehicleShared.tpms;
  tp={};tp.started=true;
  static const char *const sensor[4]={"96:79:00","FB:7B:00","F0:79:00","AA:75:00"};
  const float psi[4]={43.8f,36.0f,NAN,42.9f};
  float adj[4];bool flat[4]={};
  for(int i=0;i<4;i++){
    P4TpmsWheel &x=tp.wheel[i];snprintf(x.sensor,sizeof(x.sensor),"%s",sensor[i]);
    x.heard=isfinite(psi[i]);x.pressure=x.heard;x.psi=psi[i];x.tempC=18;x.volts=2.9f;x.ageMs=40000u*i;
    adj[i]=x.heard?tpms::adjusted(x.psi,x.tempC):NAN;x.adjusted=adj[i];
  }
  tpms::Level lv[4];tpms::levels(adj,flat,tp.alert,nullptr,lv);for(int i=0;i<4;i++)tp.wheel[i].level=lv[i];
  static const char *const near[5]={"AA:75:00","96:79:00","C1:22:00","FB:7B:00","F0:79:00"};
  const int8_t nearWheel[5]={3,0,-1,1,2};
  for(int i=0;i<5;i++){P4TpmsNearby &n=tp.nearby[i];snprintf(n.id,sizeof(n.id),"%s",near[i]);n.pressure=true;n.psi=40;n.ageMs=5000u*i;n.wheel=nearWheel[i];}
  tp.nearbyCount=5;
  lv_event_send(p4Nav[P4_SENSORS],LV_EVENT_CLICKED,nullptr);
  lv_event_send(p4SensorTabs[P4_WHEELS_TAB],LV_EVENT_CLICKED,nullptr);
  assert(!strcmp(text(p4WheelTitle),"Rear right is 6% fast")&&!strcmp(text(p4WheelSpeed[3]),"37 mph")&&!strcmp(text(p4WheelShare[3]),"+6.2%"));
  assert(lv_obj_get_style_bg_color(p4WheelTyre[3],0).full==hex(p4Pal().bad)&&lv_obj_get_style_bg_color(p4WheelTyre[0],0).full==hex(p4Pal().ok));
  assert(!strcmp(text(p4WheelPress[0]),"43.8 psi")&&!strcmp(text(p4WheelPress[2]),"-- psi")&&lv[1]==tpms::Low);
  assert(lv_obj_get_style_text_color(p4WheelPress[1],0).full==hex(p4Pal().bad));
  // The colour's reason: the 68 F gap to the tire across the axle.
  assert(!strcmp(text(p4WheelWhy[1]),"7.9 psi below FL\nat 68 \xC2\xB0""F")&&!strcmp(text(p4WheelWhy[0]),""));
  render("/tmp/p4-test-wheels.ppm");
  {
    // Overview: the four tires; tapping one opens its own sensor screen.
    char got[24];tpms::AlertSettings asked;
    p4TpmsOpen(nullptr);assert(p4TpmsOverlay&&p4ModalOpen()&&!p4TpmsPick);
    assert(!strcmp(text(p4TpmsCardId[2]),"Sensor F0:79:00   " LV_SYMBOL_RIGHT)&&!strcmp(text(p4TpmsCardInfo[2]),"Not heard yet"));
    assert(!strcmp(text(p4TpmsCardPsi[1]),"36.0")&&!strcmp(text(p4TpmsCardLevel[1]),"LOW")&&!strcmp(text(p4TpmsAlertValue[0]),"Off")&&!strcmp(text(p4TpmsAlertValue[2]),"6 psi"));
    render("/tmp/p4-test-tpms.ppm");
    // Alert settings: + from Off jumps to 20 psi; each change is queued.
    lv_event_send(p4TpmsAlertPlus[0],LV_EVENT_CLICKED,nullptr);
    assert(p4TpmsTakeAlert(asked)&&asked.frontMin==20&&asked.enabled&&!strcmp(text(p4TpmsAlertValue[0]),"20 psi"));
    lv_event_send(p4TpmsAlertMinus[2],LV_EVENT_CLICKED,nullptr);assert(p4TpmsTakeAlert(asked)&&asked.diff==5&&asked.frontMin==20);
    lv_event_send(p4TpmsAlertMinus[0],LV_EVENT_CLICKED,nullptr);assert(p4TpmsTakeAlert(asked)&&asked.frontMin==0);
    lv_event_send(p4TpmsAlertSound,LV_EVENT_CLICKED,nullptr);assert(p4TpmsTakeAlert(asked)&&!asked.sound);
    // Sensor screen for the rear left: choosing a row saves nothing.
    lv_event_send(p4TpmsCard[2],LV_EVENT_CLICKED,nullptr);assert(p4TpmsPick&&p4TpmsWheel==2);
    assert(!hidden(p4TpmsRow[4])&&hidden(p4TpmsRow[5])&&hidden(p4TpmsPickEmpty)&&lv_obj_has_state(p4TpmsPickSave,LV_STATE_DISABLED));
    assert(!strcmp(text(p4TpmsRowTag[0]),"On rear right")&&!strcmp(text(p4TpmsRowTag[4]),LV_SYMBOL_OK " This tire"));
    lv_event_send(p4TpmsRow[2],LV_EVENT_CLICKED,nullptr);
    assert(!p4TpmsTake(2,got,sizeof(got))&&!strcmp(p4TpmsChosen,"C1:22:00")&&lv_obj_has_state(p4TpmsRow[2],LV_STATE_CHECKED));
    assert(!strcmp(text(lv_obj_get_child(p4TpmsPickSave,0)),LV_SYMBOL_OK "  Save to rear left")&&!lv_obj_has_state(p4TpmsPickSave,LV_STATE_DISABLED));
    // A sensor on another wheel: Save says it moves.
    lv_event_send(p4TpmsRow[0],LV_EVENT_CLICKED,nullptr);
    assert(!strcmp(text(lv_obj_get_child(p4TpmsPickSave,0)),LV_SYMBOL_OK "  Move to rear left")&&strstr(text(p4TpmsPickSummary),"on the rear right tire now"));
    // The list keeps its order when a sensor reports again; a falling one is flagged.
    tp.nearby[2].trend=tpms::Falling;
    {P4TpmsNearby first=tp.nearby[2];for(int i=2;i>0;i--)tp.nearby[i]=tp.nearby[i-1];tp.nearby[0]=first;}
    p4UpdateUi();
    assert(!strcmp(text(p4TpmsRowId[2]),"C1:22:00")&&!strcmp(text(p4TpmsRowTag[2]),LV_SYMBOL_DOWN " Falling")&&!strcmp(text(p4TpmsRowId[0]),"AA:75:00"));
    lv_event_send(p4TpmsRow[2],LV_EVENT_CLICKED,nullptr);
    render("/tmp/p4-test-tpms-pick.ppm");
    lv_event_send(p4TpmsPickSave,LV_EVENT_CLICKED,nullptr);lv_timer_handler();
    assert(!p4TpmsPick&&p4TpmsTake(2,got,sizeof(got))&&!strcmp(got,"C1:22:00")&&!p4TpmsTake(2,got,sizeof(got)));
    assert(strstr(text(p4TpmsHint),"Rear left: sensor C1:22:00 saved"));
    // Cancel keeps everything.
    lv_event_send(p4TpmsCard[0],LV_EVENT_CLICKED,nullptr);lv_event_send(p4TpmsRow[3],LV_EVENT_CLICKED,nullptr);
    lv_event_send(lv_obj_get_child(p4TpmsPick,1),LV_EVENT_CLICKED,nullptr);lv_timer_handler();
    assert(!p4TpmsPick&&!p4TpmsTake(0,got,sizeof(got)));
    // Typed: too short is refused on screen, a valid ID is queued as typed.
    lv_event_send(p4TpmsCard[2],LV_EVENT_CLICKED,nullptr);
    lv_event_send(p4TpmsPickType,LV_EVENT_CLICKED,nullptr);assert(p4TpmsEntry&&p4TpmsField);
    lv_textarea_set_text(p4TpmsField,"F0:7");p4TpmsSubmit();
    assert(p4TpmsEntry&&strstr(text(p4TpmsEntryHint),"three pairs")&&!p4TpmsTake(2,got,sizeof(got)));
    lv_textarea_set_text(p4TpmsField,"f0 79 00");
    render("/tmp/p4-test-tpms-type.ppm");
    p4TpmsSubmit();lv_timer_handler();
    assert(!p4TpmsEntry&&!p4TpmsPick&&p4TpmsTake(2,got,sizeof(got))&&!strcmp(got,"f0 79 00")&&strstr(text(p4TpmsHint),"F0:79:00 saved"));
    // Remove takes two taps.
    lv_event_send(p4TpmsCard[2],LV_EVENT_CLICKED,nullptr);
    lv_event_send(p4TpmsPickClear,LV_EVENT_CLICKED,nullptr);assert(!p4TpmsTake(2,got,sizeof(got))&&!strcmp(text(lv_obj_get_child(p4TpmsPickClear,0)),"Tap again to remove"));
    lv_event_send(p4TpmsPickClear,LV_EVENT_CLICKED,nullptr);lv_timer_handler();assert(!p4TpmsPick&&p4TpmsTake(2,got,sizeof(got))&&!got[0]);
    // Moving: viewing stays, changes are locked.
    p4MovingUntil=now+10000;p4UpdateUi();
    assert(p4TpmsOverlay&&!hidden(p4TpmsLock)&&lv_obj_has_state(p4TpmsCard[0],LV_STATE_DISABLED));
    lv_event_send(p4TpmsCard[0],LV_EVENT_CLICKED,nullptr);assert(!p4TpmsPick);
    p4MovingUntil=0;
    // Nothing heard yet.
    tp.nearbyCount=0;tp.started=false;p4UpdateUi();
    lv_event_send(p4TpmsCard[1],LV_EVENT_CLICKED,nullptr);
    assert(!hidden(p4TpmsPickEmpty)&&hidden(p4TpmsRow[0])&&!strcmp(text(p4TpmsStatus),"Bluetooth starting..."));
    render("/tmp/p4-test-tpms-empty.ppm");
    p4TpmsClose(nullptr);assert(!p4TpmsOverlay&&!p4ModalOpen());
    // A low tire puts a chip in the header that opens Tire sensors.
    tp.lowMask=2;tp.lowGeneration=1;snprintf(tp.lowText,sizeof(tp.lowText),"Front right tire 33.0 psi, 7.0 below front left");
    p4UpdateUi();assert(!hidden(p4AlertChip)&&!strcmp(text(p4AlertChipText),LV_SYMBOL_WARNING " LOW TIRE")&&hidden(p4AlertNavBadge));
    lv_event_send(p4AlertChip,LV_EVENT_CLICKED,nullptr);assert(p4TpmsOverlay&&strstr(text(p4TpmsHint),"7.0 below"));
    p4TpmsClose(nullptr);tp.lowMask=0;p4UpdateUi();assert(hidden(p4AlertChip));
  }
  w.moving=false;for(auto &k:w.kmh)k=0;p4UpdateUi();
  assert(!strcmp(text(p4WheelTitle),"Drive to compare wheels"));
  lv_event_send(p4SensorTabs[0],LV_EVENT_CLICKED,nullptr);assert(hidden(p4WheelPanel)&&!hidden(p4Sensor[0].card));
  p4VehicleShared={};lv_event_send(p4Nav[P4_DRIVE],LV_EVENT_CLICKED,nullptr);
  puts("LVGL start-up check (progressive, countdown, failure holds, driving closes, More reopens) and Wheels tab with tire sensors PASS");
}

lv_mem_monitor_t memory;lv_mem_monitor(&memory);printf("LVGL native: %u runnable Tests options, no browse commands, one-shot and recovery UI PASS; arena %zu / %zu bytes (max %zu)\n",p4TestCount,memory.total_size-memory.free_size,memory.total_size,memory.max_used);assert(memory.free_size>16000);
size_t before=memory.free_size;for(int round=0;round<50;round++)for(const auto &g:OP_GUIDES){p4TestSelected=g.id;p4TestRevision=UINT32_MAX;p4TestRefresh();}lv_mem_monitor(&memory);assert(memory.free_size+5000>before);return 0;}
