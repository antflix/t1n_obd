#pragma once
#include <lvgl.h>
#include <stdio.h>
#include <esp_lcd_io_i80.h>
#include <esp_lcd_panel_io.h>
#include <esp_heap_caps.h>
#include <freertos/semphr.h>
#include "p4_lvgl_memory.h"
#include "p4_press_feedback.h"
#include "p4_display_perf.h"
#include "session_csv.h"

// The diagnostic loop publishes plain numeric values; LVGL owns all its objects
// on the display task and never opens ECU sessions or accesses browser history.
struct P4Metric { float value; uint32_t updated; bool valid; };
static constexpr int P4_METRICS=18, P4_POINTS=96;
struct P4Snapshot { P4Metric metric[P4_METRICS]; bool connected; uint32_t generation,admittedAt; };
static const char *const p4Names[P4_METRICS]={"Coolant", "Engine oil", "Battery", "Fuel rail", "Boost / MAP", "Low-side fuel", "Rail target", "Boost target", "Intake air", "Fuel temperature", "EGT before cat", "EGT after cat", "Engine load", "EGR duty", "Boost duty", "Fuel quantity", "Engine RPM", "Vehicle speed"};
static const char *const p4Units[P4_METRICS]={"F","F","V","psi","psi","psi","psi","psi","F","F","F","F","%","%","%","mm3","rpm","mph"};
static portMUX_TYPE p4SnapshotLock=portMUX_INITIALIZER_UNLOCKED;
static P4Snapshot p4Snapshot{};
static P4Metric p4Metric(const ValueState &v) { return {(float)v.value,v.updatedMs,v.valid}; }
static lv_disp_draw_buf_t p4DrawBuffer;
static lv_color_t *p4Pixels;
static esp_lcd_i80_bus_handle_t p4Bus;
static esp_lcd_panel_io_handle_t p4Io;
static SemaphoreHandle_t p4TransferDone;
static lv_disp_drv_t p4DisplayDriver;
static lv_indev_drv_t p4InputDriver;
static lv_obj_t *p4Status,*p4StatusDot,*p4PageTitle,*p4Subtitle,*p4Footer,*p4Pages[4],*p4Nav[4],*p4ModeButton,*p4ModeLabel,*p4Picker;
static lv_obj_t *p4AlertNavBadge,*p4AlertNavCount;
// Reuse the six existing tiles; group navigation doesn't create sensor jobs.
static constexpr unsigned P4_SENSOR_GROUPS=P4_METRICS/6;
static_assert(P4_METRICS%6==0,"Sensor groups must cover every metric");
static lv_obj_t *p4SensorTabs[P4_SENSOR_GROUPS];
static unsigned p4SensorGroup=0;
static lv_obj_t *p4Values[2][6],*p4Details[2][6],*p4Titles[2][6],*p4Charts[6];
static lv_chart_series_t *p4Series[6];
static lv_coord_t p4OverviewY[6][P4_POINTS];
static bool p4OverviewHasData[6];
static uint8_t p4Choice[6]={0,1,2,3,4,5};
static float p4History[P4_POINTS][P4_METRICS];
static uint16_t p4HistoryCount=0;
static uint32_t p4HistoryElapsed[P4_POINTS],p4HistoryGeneration=0,p4SessionAdmittedAt=0;
static uint32_t p4SamplePeriod=5000,p4LastSample=0,p4SessionStarted=0,p4HistoryRevision=0,p4DrawnRevision=UINT32_MAX;
static bool p4WasConnected=false,p4ChartsMode=false;
static int p4Page=0,p4PickerSlot=-1;
static uint32_t p4LastTick=0,p4LastUi=0;
static volatile int p4UiStage=0;
static bool p4UiReady=false;
// Display-task owned; do not read from web or diagnostic tasks.
static P4DisplayPerf p4DisplayPerf;
// Initialize the LT7381 with the existing register sequence first, then give
// its 8080 bus to the P4 peripheral for DMA-backed pixel transfers.
static bool IRAM_ATTR p4TransferComplete(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *) {
  BaseType_t wake=pdFALSE;
  xSemaphoreGiveFromISR(p4TransferDone,&wake);
  return wake==pdTRUE;
}
static bool p4BeginBus() {
  p4TransferDone=xSemaphoreCreateBinary();
  if(!p4TransferDone) return false;
  esp_lcd_i80_bus_config_t bus{};
  bus.dc_gpio_num=LCD_RS; bus.wr_gpio_num=LCD_WR; bus.clk_src=LCD_CLK_SRC_DEFAULT;
  for(int i=0;i<8;i++) bus.data_gpio_nums[i]=LCD_DATA[i];
  bus.bus_width=8; bus.max_transfer_bytes=1024*8*sizeof(lv_color_t);
  if(esp_lcd_new_i80_bus(&bus,&p4Bus)!=ESP_OK) return false;
  esp_lcd_panel_io_i80_config_t io{};
  io.cs_gpio_num=LCD_CS; io.pclk_hz=5000000; io.trans_queue_depth=1;
  io.lcd_cmd_bits=8; io.lcd_param_bits=8;
  io.dc_levels.dc_idle_level=0; io.dc_levels.dc_cmd_level=0;
  io.dc_levels.dc_dummy_level=1; io.dc_levels.dc_data_level=1;
  io.on_color_trans_done=p4TransferComplete;
  if(esp_lcd_new_panel_io_i80(p4Bus,&io,&p4Io)!=ESP_OK) return false;
  p4Pixels=(lv_color_t *)esp_lcd_i80_alloc_draw_buffer(p4Io,1024*8*sizeof(lv_color_t),MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
  return p4Pixels!=nullptr;
}
static bool p4WriteReg(uint8_t reg,uint8_t value) {
  return esp_lcd_panel_io_tx_param(p4Io,reg,&value,1)==ESP_OK;
}
static bool p4Write16(uint8_t reg,uint16_t value) {
  return p4WriteReg(reg,(uint8_t)value) && p4WriteReg(reg+1,(uint8_t)(value>>8));
}
static void p4Flush(lv_disp_drv_t *driver,const lv_area_t *area,lv_color_t *pixels) {
  const uint32_t start=micros();
  p4DisplayPerf.flushBegin(start);
  const int w=area->x2-area->x1+1, h=area->y2-area->y1+1;
  bool ok=p4Write16(0x56,area->x1) && p4Write16(0x58,area->y1) &&
    p4Write16(0x5a,w) && p4Write16(0x5c,h) &&
    p4Write16(0x5f,area->x1) && p4Write16(0x61,area->y1);
  const uint32_t transfer=micros();
  if(ok) {
    ok=esp_lcd_panel_io_tx_color(p4Io,0x04,pixels,w*h*sizeof(lv_color_t))==ESP_OK;
    if(ok)xSemaphoreTake(p4TransferDone,portMAX_DELAY);
  }
  const uint32_t completed=micros();
  p4DisplayPerf.flushEnd(completed-start,transfer-start,completed-transfer,uint32_t(w*h),ok);
  if(!ok && p4DisplayPerf.flushErrors==1)Serial.println("LT7381 display transfer failed");
  // LVGL can reuse this buffer only after its one pending DMA completes.
  lv_disp_flush_ready(driver);
}
static void p4TouchRead(lv_indev_drv_t *,lv_indev_data_t *data) {
  const uint32_t start=micros();
  P4DisplayPerf::begin(p4DisplayPerf.input,start,1000u*LV_INDEV_DEF_READ_PERIOD);
  GslTouch points[5]; uint8_t count=0;
  if(touchReady && touch.readTouch(points,5,count) && count && points[0].x<1024 && points[0].y<600) {
    data->point.x=points[0].x; data->point.y=points[0].y; data->state=LV_INDEV_STATE_PRESSED;
  } else data->state=LV_INDEV_STATE_RELEASED;
  P4DisplayPerf::end(p4DisplayPerf.input,micros()-start);
}
static void p4RefreshMonitor(lv_disp_drv_t *,uint32_t,uint32_t pixels){
  p4DisplayPerf.refreshed(micros(),pixels);
}
static lv_obj_t *p4Label(lv_obj_t *parent,const char *text,int x,int y,const lv_font_t *font,uint32_t color) {
  lv_obj_t *label=lv_label_create(parent); lv_label_set_text(label,text); lv_obj_set_pos(label,x,y);
  lv_obj_set_style_text_color(label,lv_color_hex(color),0); lv_obj_set_style_text_font(label,font,0); return label;
}
static void p4SetText(lv_obj_t *label,const char *text) { if(strcmp(lv_label_get_text(label),text)) lv_label_set_text(label,text); }
static bool p4Fresh(const P4Metric &m,uint32_t now) { return m.valid && (uint32_t)(now-m.updated)<24000; }
static bool p4Current(const P4Metric &m,uint32_t now) {
  // Admission precedes the first display tick. Accept measurements that already
  // arrived for this generation, but never copy a prior session's reading.
  return p4Fresh(m,now) && uint32_t(now-m.updated)<=uint32_t(now-p4SessionAdmittedAt);
}
static float p4American(int i,float v) {
  if(i==0||i==1||(i>=8&&i<=11)) return v*1.8f+32.0f;
  if(i==3||i==5||i==6) return v*14.5038f;
  if(i==4||i==7) return v*0.0145038f;
  if(i==17) return v*0.621371f;
  return v;
}
static void p4Format(int i,float v,char *out,size_t n) {
  int decimals=(i==2||i==4||i==5||i==7||i==15)?1:0;
  snprintf(out,n,decimals?"%.1f %s":"%.0f %s",(double)v,p4Units[i]);
}
static lv_obj_t *p4Panel(lv_obj_t *parent,int x,int y,int w,int h,uint32_t color) {
  lv_obj_t *o=lv_obj_create(parent); lv_obj_set_pos(o,x,y); lv_obj_set_size(o,w,h);
  lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_style_pad_all(o,0,0);
  lv_obj_set_style_bg_color(o,lv_color_hex(color),0); lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
  lv_obj_set_style_border_color(o,lv_color_hex(0x293e55),0); lv_obj_set_style_border_width(o,1,0);
  lv_obj_set_style_radius(o,16,0); return o;
}
#include "p4_operator_tests.h"
#include "p4_alerts_page.h"
#include "p4_audible_controls.h"
static P4AlertsSnapshot p4AlertsShared{};
struct P4AlertAckRequest { const char *id; uint32_t generation; };
static P4AlertAckRequest p4AlertAckRequest{};
static bool p4AlertQueueAck(const char *id,uint32_t generation) {
  if(!id || !generation)return false;
  portENTER_CRITICAL(&p4SnapshotLock);
  const bool accepted=p4AlertAckRequest.id==nullptr;
  if(accepted)p4AlertAckRequest={id,generation};
  portEXIT_CRITICAL(&p4SnapshotLock);
  return accepted;
}
static P4AlertsSnapshot p4ReadAlerts() {
  portENTER_CRITICAL(&p4SnapshotLock);
  const P4AlertsSnapshot alerts=p4AlertsShared;
  portEXIT_CRITICAL(&p4SnapshotLock);
  return alerts;
}
#ifndef P4_NATIVE_UI_TEST
// Main diagnostic task only: shares the web rule engine and checks episode identity.
static void p4ApplyAlertAck() {
  portENTER_CRITICAL(&p4SnapshotLock);
  const P4AlertAckRequest request=p4AlertAckRequest;
  p4AlertAckRequest={};
  portEXIT_CRITICAL(&p4SnapshotLock);
  if(!request.id)return;
  for(uint8_t i=0;i<3;i++)
    if(strcmp(request.id,criticalRules[i].id)==0) {
      criticalStates[i].acknowledge(request.generation);
      break;
    }
}
static void p4PublishReadings() {
  const ValueState *v[P4_METRICS]={&engCoolant,&engOilTemp,&engBattery,&engRail,&engBoost,&engLowFuel,&engRailTarget,&engBoostTarget,&engIntake,&engFuelTemp,&engEgtPre,&engEgtPost,&engLoad,&engEgr,&engBoostDuty,&engFuelQty,&engRpm,&engSpeed};
  P4Snapshot s{}; for(int i=0;i<P4_METRICS;i++) s.metric[i]=p4Metric(*v[i]);
  s.connected=cr2Connected&&diagnosticSession;
  s.generation=p4SessionCsvConnection;s.admittedAt=p4SessionCsvAdmittedAt;
  const uint32_t now=millis();
  P4AlertsSnapshot alerts{};
  alerts.count=3;
  for(uint8_t i=0;i<alerts.count;i++) {
    const CriticalRule &rule=criticalRules[i];
    const CriticalState &state=criticalStates[i];
    const uint32_t age=state.sampleMs ? now-state.sampleMs : 0;
    P4AlertRow &row=alerts.rows[i];
    row.id=rule.id; row.label=rule.label; row.unit=rule.unit; row.action=rule.action;
    row.low=rule.low; row.high=rule.high; row.value=state.value;
    row.generation=state.generation; row.ageMs=age; row.active=state.active;
    row.acknowledged=state.acknowledged; row.fresh=state.fresh&&age<=24000;
    row.hasSample=state.sampleMs!=0;
  }
  portENTER_CRITICAL(&p4SnapshotLock);
  p4Snapshot=s; p4AlertsShared=alerts;
  portEXIT_CRITICAL(&p4SnapshotLock);
}
#endif
static void p4ClosePicker(lv_event_t *) { if(p4Picker) { lv_obj_del(p4Picker); p4Picker=nullptr; } }
static void p4ChooseMetric(lv_event_t *event) {
  int metric=(int)(intptr_t)lv_event_get_user_data(event);
  if(p4PickerSlot>=0 && p4PickerSlot<6 && metric>=0 && metric<P4_METRICS) {
    p4Choice[p4PickerSlot]=metric;
    Preferences pref; if(pref.begin("p4dashboard",false)) { pref.putBytes("tiles",p4Choice,sizeof(p4Choice)); pref.end(); }
    p4DrawnRevision=UINT32_MAX; p4LastUi=0;
  }
  p4ClosePicker(nullptr);
}
static void p4ChartDetailOpen(int metric);
static void p4CardTapped(lv_event_t *event) {
  if(p4Page!=0 || p4Picker) return;
  p4PickerSlot=(int)(intptr_t)lv_event_get_user_data(event);
  if(p4ChartsMode){p4ChartDetailOpen(p4Choice[p4PickerSlot]);return;}
  p4Picker=p4Panel(lv_scr_act(),190,55,644,490,0x101f2d);
  lv_obj_set_style_border_color(p4Picker,lv_color_hex(0x4389a0),0);
  p4Label(p4Picker,"Choose a measurement",24,19,&lv_font_montserrat_24,0xeaf3f8);
  lv_obj_t *close=p4Panel(p4Picker,550,12,70,48,0x263c4c);
  lv_obj_add_flag(close,LV_OBJ_FLAG_CLICKABLE); p4PressFeedback(close); lv_obj_add_event_cb(close,p4ClosePicker,LV_EVENT_CLICKED,nullptr);
  lv_obj_t *x=p4Label(close,"X",0,0,&lv_font_montserrat_20,0xeaf3f8); lv_obj_center(x);
  lv_obj_t *list=lv_obj_create(p4Picker); lv_obj_set_pos(list,18,77); lv_obj_set_size(list,608,392);
  lv_obj_set_style_bg_opa(list,LV_OPA_TRANSP,0); lv_obj_set_style_border_width(list,0,0); lv_obj_set_style_pad_all(list,0,0);
  lv_obj_set_scroll_dir(list,LV_DIR_VER);
  P4Snapshot available; portENTER_CRITICAL(&p4SnapshotLock); available=p4Snapshot; portEXIT_CRITICAL(&p4SnapshotLock);
  int row=0;
  for(int i=0;i<P4_METRICS;i++) {
    if((i==10||i==11||i==13||i==14)&&!available.metric[i].valid)continue;
    lv_obj_t *item=p4Panel(list,0,row++*57,590,51,0x192e3d); lv_obj_set_style_radius(item,8,0);
    lv_obj_add_flag(item,LV_OBJ_FLAG_CLICKABLE); p4PressFeedback(item); lv_obj_add_event_cb(item,p4ChooseMetric,LV_EVENT_CLICKED,(void *)(intptr_t)i);
    p4Label(item,p4Names[i],16,15,&lv_font_montserrat_20,0xe2f0f6);
    p4Label(item,p4Units[i],520,17,&lv_font_montserrat_14,0x8faabd);
  }
}
static void p4MakeTile(lv_obj_t *parent,int page,int slot,int x,int y) {
  lv_obj_t *card=p4Panel(parent,x,y,314,162,0x111f2d);
  if(page==0) { lv_obj_add_flag(card,LV_OBJ_FLAG_CLICKABLE); p4PressFeedback(card); lv_obj_add_event_cb(card,p4CardTapped,LV_EVENT_CLICKED,(void *)(intptr_t)slot); }
  p4Titles[page][slot]=p4Label(card,"",16,13,&lv_font_montserrat_14,0xa4bacb);
  p4Values[page][slot]=p4Label(card,"--",16,40,&lv_font_montserrat_28,0xf0f6fb);
  p4Details[page][slot]=p4Label(card,"Waiting for data",16,122,&lv_font_montserrat_14,0x8da7b9);
  if(page==0) {
    lv_obj_t *chart=lv_chart_create(card); p4Charts[slot]=chart; lv_obj_set_pos(chart,16,80); lv_obj_set_size(chart,280,40);
    lv_chart_set_type(chart,LV_CHART_TYPE_LINE); lv_chart_set_point_count(chart,2); lv_chart_set_range(chart,LV_CHART_AXIS_PRIMARY_Y,0,1000);
    lv_chart_set_div_line_count(chart,0,0); lv_obj_set_style_bg_opa(chart,LV_OPA_TRANSP,0); lv_obj_set_style_border_width(chart,0,0);
    lv_obj_set_style_line_width(chart,2,LV_PART_ITEMS); lv_obj_set_style_size(chart,0,LV_PART_INDICATOR); lv_obj_set_style_pad_all(chart,0,0);
    lv_obj_clear_flag(chart,LV_OBJ_FLAG_CLICKABLE); p4Series[slot]=lv_chart_add_series(chart,lv_color_hex(0x42c3df),LV_CHART_AXIS_PRIMARY_Y);
    p4OverviewY[slot][0]=p4OverviewY[slot][1]=LV_CHART_POINT_NONE;
    if(p4Series[slot])lv_chart_set_ext_y_array(chart,p4Series[slot],p4OverviewY[slot]);
    lv_obj_add_flag(chart,LV_OBJ_FLAG_HIDDEN);
  }
}
static void p4CsvRefresh();
static void p4SavedAvailability();
static void p4AlertNavRefresh(const P4AlertsSnapshot &alerts,const audible::View &sound) {
  unsigned critical=0,custom=0;
  for(uint8_t i=0;i<alerts.count&&i<3;i++)critical+=alerts.rows[i].active&&!alerts.rows[i].acknowledged;
  for(const auto &state:sound.custom)custom+=state.active&&!state.acknowledged;
  const unsigned count=critical+custom;
  const bool visible=count!=0;
  if(visible==lv_obj_has_flag(p4AlertNavBadge,LV_OBJ_FLAG_HIDDEN))
    p4AlertShow(p4AlertNavBadge,visible);
  if(visible){
    char label[4];snprintf(label,sizeof(label),"%u",count);
    p4SetText(p4AlertNavCount,label);
    const lv_color_t fill=lv_color_hex(critical?0xff856f:0xffc15a);
    if(lv_obj_get_style_bg_color(p4AlertNavBadge,0).full!=fill.full)
      lv_obj_set_style_bg_color(p4AlertNavBadge,fill,0);
  }
  const lv_color_t border=lv_color_hex(critical?0xff856f:custom?0xffc15a:p4Page==3?0x3eafc9:0x263b4b);
  if(lv_obj_get_style_border_color(p4Nav[3],0).full!=border.full)
    lv_obj_set_style_border_color(p4Nav[3],border,0);
}
static void p4UpdateUi();
static void p4SensorTabStyle(){
  for(unsigned i=0;i<P4_SENSOR_GROUPS;i++){
    lv_obj_set_style_bg_color(p4SensorTabs[i],lv_color_hex(i==p4SensorGroup?0x185269:0x101f2c),0);
    lv_obj_set_style_border_color(p4SensorTabs[i],lv_color_hex(i==p4SensorGroup?0x3eafc9:0x293e55),0);
  }
}
static void p4SensorTabClicked(lv_event_t *event){
  const auto next=(uintptr_t)lv_event_get_user_data(event);
  if(p4Page!=1||next>=P4_SENSOR_GROUPS||next==p4SensorGroup)return;
  p4SensorGroup=next;p4SensorTabStyle();p4UpdateUi();
}
static void p4ChangePage(lv_event_t *event) {
  int nextPage=(int)(intptr_t)lv_event_get_user_data(event);
  if(p4Page==2&&nextPage!=2)p4TestLeave();
  p4Page=nextPage;
  for(int i=0;i<4;i++) { if(i==p4Page) lv_obj_clear_flag(p4Pages[i],LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(p4Pages[i],LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(p4Nav[i],lv_color_hex(i==p4Page?0x185269:0x101f2c),0);
    if(i!=3)lv_obj_set_style_border_color(p4Nav[i],lv_color_hex(i==p4Page?0x3eafc9:0x263b4b),0); }
  p4AlertNavRefresh(p4ReadAlerts(),audibleRead());
  lv_label_set_text(p4PageTitle,p4Page==0?"Engine health":p4Page==1?"Sensor readings":p4Page==2?"Diagnostic tests":"Critical alerts");
  if(p4Page==0) lv_obj_clear_flag(p4ModeButton,LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(p4ModeButton,LV_OBJ_FLAG_HIDDEN);
  p4SetText(p4Subtitle,p4Page==2?"GUIDED DIAGNOSTICS":p4Page==3?"VEHICLE MONITOR":"LIVE VEHICLE DATA");
  if(p4Page==2)p4TestRefresh();
  p4AlertShow(p4SoundButton,p4Page==3);
  for(auto *tab:p4SensorTabs)p4AlertShow(tab,p4Page==1);
  if(p4Page==3){p4AlertsRefresh(p4ReadAlerts());p4AudibleRefresh();}
  p4LastUi=0;p4CsvRefresh();p4SavedAvailability();
}
static void p4ChangeMode(lv_event_t *) {
  p4ChartsMode=!p4ChartsMode;
  p4SetText(p4ModeLabel,p4ChartsMode?"VALUES":"CHARTS");
  for(int i=0;i<6;i++) { if(p4ChartsMode) lv_obj_clear_flag(p4Charts[i],LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(p4Charts[i],LV_OBJ_FLAG_HIDDEN); }
  p4DrawnRevision=UINT32_MAX; p4LastUi=0;p4CsvRefresh();p4SavedAvailability();
}
// Fixed-size cache covers the whole connected session; successive compression
// halves older points and doubles the interval instead of dropping trip start.
static void p4Capture(const P4Snapshot &s,uint32_t now) {
  if(s.connected&&(!p4WasConnected||s.generation!=p4HistoryGeneration||s.admittedAt!=p4SessionAdmittedAt)) { p4HistoryGeneration=s.generation; p4SessionAdmittedAt=s.admittedAt; p4HistoryCount=0; p4SamplePeriod=5000; p4LastSample=now-5000; p4SessionStarted=now; p4HistoryRevision++; }
  p4WasConnected=s.connected;
  if(!s.connected || (uint32_t)(now-p4LastSample)<p4SamplePeriod) return;
  if(p4HistoryCount==P4_POINTS) {
    for(int i=0;i<P4_POINTS/2;i++){
      memcpy(p4History[i],p4History[i*2],sizeof(p4History[i]));
      p4HistoryElapsed[i]=p4HistoryElapsed[i*2];
    }
    p4HistoryCount=P4_POINTS/2; if(p4SamplePeriod<86400000UL) p4SamplePeriod*=2;
  }
  for(int i=0;i<P4_METRICS;i++) {
    const P4Metric &m=s.metric[i];
    p4History[p4HistoryCount][i]=p4Current(m,now)?p4American(i,m.value):NAN;
  }
  p4HistoryElapsed[p4HistoryCount]=now-p4SessionStarted;
  p4HistoryCount++; p4LastSample=now; p4HistoryRevision++;
}
// Display-task copy of the same retained points the user sees in Health.
static bool p4SessionCsvBuildSnapshot(int metric,uint32_t owner,uint32_t now,const char *key,session_csv::Snapshot &out){
  static_assert(P4_POINTS==session_csv::capacity,"session CSV must hold all retained samples");
  if(metric<0||metric>=P4_METRICS||!owner||owner!=p4HistoryGeneration||!p4HistoryCount||!session_csv::validKey(key))return false;
  out=session_csv::Snapshot{};out.owner=owner;out.created=now;out.count=p4HistoryCount;
  memcpy(out.key,key,sizeof(out.key));
  snprintf(out.name,sizeof(out.name),"%s",p4Names[metric]);
  snprintf(out.unit,sizeof(out.unit),"%s",p4Units[metric]);
  for(unsigned i=0;i<out.count;i++){
    out.elapsed[i]=p4HistoryElapsed[i];out.value[i]=p4History[i][metric];
  }
  return session_csv::hasData(out);
}
#include "p4_session_csv_page.h"
#include "p4_session_chart_detail.h"
#include "p4_saved_trend_page.h"
static void p4DrawHistory(int slot,int metric) {
  if(!p4Series[slot])return;
  float lo=INFINITY,hi=-INFINITY;
  for(int n=0;n<p4HistoryCount;n++) {
    const float v=p4History[n][metric];
    if(isfinite(v)) { if(v<lo)lo=v; if(v>hi)hi=v; }
  }
  const bool hasData=isfinite(lo);
  if(!hasData&&!p4OverviewHasData[slot])return;
  p4OverviewHasData[slot]=hasData;
  const double span=double(hi)-double(lo);
  const uint16_t count=hasData&&p4HistoryCount>2?p4HistoryCount:2;
  lv_obj_t *chart=p4Charts[slot];
  const bool resized=lv_chart_get_point_count(chart)!=count;
  bool changed=false;
  // LVGL still draws the chart; use its external-array API so sample-count
  // changes do not allocate, and invalidate once only if pixels may differ.
  for(uint16_t n=0;n<count;n++) {
    const float v=hasData&&n<p4HistoryCount?p4History[n][metric]:NAN;
    const lv_coord_t y=!isfinite(v)?LV_CHART_POINT_NONE:
      span<0.01?500:lv_coord_t((double(v)-lo)*1000.0/span);
    if(p4OverviewY[slot][n]!=y) {p4OverviewY[slot][n]=y;changed=true;}
  }
  if(resized)lv_chart_set_point_count(chart,count);
  else if(changed)lv_chart_refresh(chart);
}
static void p4UpdateUi() {
  if(p4Page==2)p4TestRefresh();
  const P4AlertsSnapshot alerts=p4ReadAlerts();
  p4SavedAlerts(alerts);
  if(p4Page==3){p4AlertsRefresh(alerts);p4AudibleRefresh();}
  P4Snapshot s; portENTER_CRITICAL(&p4SnapshotLock); s=p4Snapshot; portEXIT_CRITICAL(&p4SnapshotLock);
  uint32_t now=millis(); char value[48],detail[80]; p4Capture(s,now);p4CsvRefresh();p4ChartDetailRefresh();
  const P4Metric &coolant=s.metric[0];
  bool hot=s.connected&&p4Current(coolant,now)&&coolant.value>105;
  bool critical=hot&&coolant.value>115;
  int status=critical?3:hot?2:s.connected?1:0;
  p4SetText(p4Status,critical?"ENGINE HOT":hot?"COOLANT HIGH":s.connected?"ENGINE ONLINE":"ENGINE OFFLINE");
  static int previousStatus=-1;
  if(previousStatus!=status) { previousStatus=status; uint32_t color=status==1?0x81d4bc:status==2?0xffc15a:0xff9b94; lv_obj_set_style_text_color(p4Status,lv_color_hex(color),0); lv_obj_set_style_bg_color(p4StatusDot,lv_color_hex(color),0); }
  for(int page=0;page<2;page++) for(int slot=0;slot<6;slot++) {
    int i=page==0?p4Choice[slot]:int(p4SensorGroup*6+slot); const P4Metric &m=s.metric[i]; bool fresh=s.connected&&p4Current(m,now);
    p4SetText(p4Titles[page][slot],p4Names[i]);
    if(fresh) p4Format(i,p4American(i,m.value),value,sizeof(value)); else snprintf(value,sizeof(value),"--");
    p4SetText(p4Values[page][slot],value);
    if(!fresh) snprintf(detail,sizeof(detail),m.valid?"Reading unavailable":"Waiting for data");
    else if(i==0&&m.value>115) snprintf(detail,sizeof(detail),"CRITICAL - ENGINE HOT");
    else if(i==0&&m.value>105) snprintf(detail,sizeof(detail),"HIGH TEMPERATURE");
    else if(page==0&&p4ChartsMode) {
      float lo=INFINITY,hi=-INFINITY;
      for(int n=0;n<p4HistoryCount;n++) { float v=p4History[n][i]; if(isfinite(v)) { if(v<lo)lo=v; if(v>hi)hi=v; } }
      if(isfinite(lo)) { char low[24],high[24]; p4Format(i,lo,low,sizeof(low)); p4Format(i,hi,high,sizeof(high)); snprintf(detail,sizeof(detail),"%s - %s",low,high); }
      else snprintf(detail,sizeof(detail),"Collecting history...");
    }
    else if(i==3&&p4Current(s.metric[6],now)) snprintf(detail,sizeof(detail),"Target %.0f psi",p4American(6,s.metric[6].value));
    else if(i==4&&p4Current(s.metric[7],now)) snprintf(detail,sizeof(detail),"Target %.1f psi",p4American(7,s.metric[7].value));
    else snprintf(detail,sizeof(detail),"LIVE READING");
    p4SetText(p4Details[page][slot],detail);
    uint32_t color=fresh&&i==0&&m.value>115?0xff6868:fresh&&i==0&&m.value>105?0xffc15a:0xe2efff;
    lv_color_t desired=lv_color_hex(color);
    if(lv_obj_get_style_text_color(p4Values[page][slot],0).full!=desired.full) lv_obj_set_style_text_color(p4Values[page][slot],desired,0);
  }
  if(p4ChartsMode&&p4DrawnRevision!=p4HistoryRevision) { for(int slot=0;slot<6;slot++) p4DrawHistory(slot,p4Choice[slot]); p4DrawnRevision=p4HistoryRevision; }
  if(p4Page==0)p4SetText(p4Footer,p4ChartsMode?"Session charts  |  Tap a tile to inspect":"Tap a tile to change its measurement");
  else if(p4Page==1)p4SetText(p4Footer,"Current engine measurements");
  else if(p4Page==2)p4SetText(p4Footer,p4TestReadGuide(operatorGuide(p4TestSelected))?"Read only. No outputs are activated.":"Finish setup, then tap Start Test");
  else p4SetText(p4Footer,"Acknowledged alerts stay visible until readings recover");
  p4AlertNavRefresh(alerts,audibleRead());
}
static bool p4DashboardBegin() {
  p4UiReady=false;p4UiStage=1;
  if(!p4BeginBus()) { p4UiStage=-1;Serial.println("LT7381 8080 bus initialization failed"); return false; }
  if(!t1n_lvgl_pool_alloc(LV_MEM_SIZE)) { p4UiStage=-2;Serial.println("Dashboard memory unavailable; scanner remains online"); return false; }
  p4UiStage=2;
  lv_init(); lv_disp_draw_buf_init(&p4DrawBuffer,p4Pixels,nullptr,1024*8);
  lv_disp_drv_init(&p4DisplayDriver); p4DisplayDriver.hor_res=1024; p4DisplayDriver.ver_res=600;
  p4DisplayDriver.flush_cb=p4Flush; p4DisplayDriver.monitor_cb=p4RefreshMonitor; p4DisplayDriver.draw_buf=&p4DrawBuffer; lv_disp_drv_register(&p4DisplayDriver);
  lv_indev_drv_init(&p4InputDriver); p4InputDriver.type=LV_INDEV_TYPE_POINTER; p4InputDriver.read_cb=p4TouchRead; lv_indev_drv_register(&p4InputDriver);
  lv_obj_t *screen=lv_scr_act(); lv_obj_set_style_bg_color(screen,lv_color_hex(0x08131e),0); lv_obj_clear_flag(screen,LV_OBJ_FLAG_SCROLLABLE);
  p4Label(screen,"T1N",25,19,&lv_font_montserrat_28,0xf1f7fb);
  p4Label(screen,"SPRINTER  /  VEHICLE MONITOR",98,29,&lv_font_montserrat_14,0x839eaf);
  lv_obj_t *status=p4Panel(screen,780,16,218,44,0x132632); lv_obj_set_style_radius(status,22,0);
  p4StatusDot=p4Panel(status,15,17,9,9,0x728795); lv_obj_set_style_radius(p4StatusDot,LV_RADIUS_CIRCLE,0); lv_obj_set_style_border_width(p4StatusDot,0,0);
  p4Status=p4Label(status,"CONNECTING",34,14,&lv_font_montserrat_14,0x9db4c1);
  p4PageTitle=p4Label(screen,"Engine health",25,77,&lv_font_montserrat_24,0xeaf3f8);
  p4Subtitle=p4Label(screen,"LIVE VEHICLE DATA",26,109,&lv_font_montserrat_14,0x6e8b9c);
  Preferences pref; if(pref.begin("p4dashboard",true)) { if(pref.getBytesLength("tiles")==sizeof(p4Choice)) pref.getBytes("tiles",p4Choice,sizeof(p4Choice)); pref.end(); }
  for(int i=0;i<6;i++) if(p4Choice[i]>=P4_METRICS) p4Choice[i]=i;
  for(int page=0;page<2;page++) {
    p4Pages[page]=p4Panel(screen,24,138,976,342,0x08131e); lv_obj_set_style_border_width(p4Pages[page],0,0);
    for(int i=0;i<6;i++) p4MakeTile(p4Pages[page],page,i,(i%3)*330,(i/3)*178);
  }
  p4Pages[2]=p4Panel(screen,24,138,976,342,0x08131e);lv_obj_set_style_pad_all(p4Pages[2],0,0);p4TestBuild(p4Pages[2]);lv_obj_add_flag(p4Pages[2],LV_OBJ_FLAG_HIDDEN);
  p4Pages[3]=p4Panel(screen,24,138,976,342,0x08131e);
  lv_obj_set_style_pad_all(p4Pages[3],0,0);
  p4AlertsBuild(p4Pages[3],p4AlertQueueAck);
  lv_obj_add_flag(p4Pages[3],LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(p4Pages[1],LV_OBJ_FLAG_HIDDEN);
  p4ModeButton=p4Panel(screen,807,79,190,45,0x185269);
  lv_obj_add_flag(p4ModeButton,LV_OBJ_FLAG_CLICKABLE); p4PressFeedback(p4ModeButton); lv_obj_add_event_cb(p4ModeButton,p4ChangeMode,LV_EVENT_CLICKED,nullptr);
  p4SavedOpen=p4CsvAction(screen,"Saved",444,79,148,45,p4MakeSavedPage);
  p4SavedAvailability();
  p4CsvButton=p4CsvAction(screen,"Export CSV",606,79,186,45,p4CsvOpen);
  lv_obj_add_flag(p4CsvButton,LV_OBJ_FLAG_HIDDEN);
  const char *const groups[]={"Basics","Targets & temps","Engine & speed"};
  static_assert(sizeof(groups)/sizeof(*groups)==P4_SENSOR_GROUPS,"Label every sensor group");
  for(unsigned i=0;i<P4_SENSOR_GROUPS;i++){
    auto *tab=p4Panel(screen,458+182*i,79,176,45,0x101f2c);p4SensorTabs[i]=tab;
    lv_obj_add_flag(tab,LV_OBJ_FLAG_CLICKABLE);p4PressFeedback(tab);
    lv_obj_add_event_cb(tab,p4SensorTabClicked,LV_EVENT_CLICKED,(void*)(uintptr_t)i);
    lv_obj_center(p4Label(tab,groups[i],0,0,&lv_font_montserrat_14,0xe2f0f6));
    p4AlertShow(tab,false);
  }
  p4SensorTabStyle();
  p4ModeLabel=p4Label(p4ModeButton,"CHARTS",0,0,&lv_font_montserrat_20,0xe2f0f6); lv_obj_center(p4ModeLabel);
  p4Footer=p4Label(screen,"Tap a tile to change its measurement",27,494,&lv_font_montserrat_14,0x809bad);
  const char *nav[]={LV_SYMBOL_HOME "   HEALTH",LV_SYMBOL_LIST "   SENSORS",LV_SYMBOL_SETTINGS "   TESTS",LV_SYMBOL_WARNING "   ALERTS"};
  for(int i=0;i<4;i++) { p4Nav[i]=p4Panel(screen,24+i*246,526,232,59,i==0?0x185269:0x101f2c);
    lv_obj_set_style_border_color(p4Nav[i],lv_color_hex(i==0?0x3eafc9:0x263b4b),0);
    lv_obj_add_flag(p4Nav[i],LV_OBJ_FLAG_CLICKABLE); p4PressFeedback(p4Nav[i]); lv_obj_add_event_cb(p4Nav[i],p4ChangePage,LV_EVENT_CLICKED,(void *)(intptr_t)i);
    lv_obj_t *label=p4Label(p4Nav[i],nav[i],0,0,&lv_font_montserrat_20,0xe2f0f6); lv_obj_center(label); }
  p4AlertNavBadge=p4Panel(p4Nav[3],195,14,28,28,0xffc15a);
  lv_obj_set_style_radius(p4AlertNavBadge,LV_RADIUS_CIRCLE,0);
  lv_obj_set_style_border_width(p4AlertNavBadge,0,0);
  lv_obj_clear_flag(p4AlertNavBadge,LV_OBJ_FLAG_CLICKABLE);
  p4AlertNavCount=p4Label(p4AlertNavBadge,"",0,0,&lv_font_montserrat_14,0x08131e);
  lv_obj_center(p4AlertNavCount);
  p4AlertShow(p4AlertNavBadge,false);
  p4AudibleBuild();
  p4LastTick=millis(); p4UpdateUi();p4UiStage=3;p4UiReady=true;return true;
}
static void p4DashboardTick() {
  uint32_t now=millis(); lv_tick_inc(now-p4LastTick); p4LastTick=now;
  if(now-p4LastUi>=1000) {
    p4LastUi=now;const uint32_t start=micros();
    P4DisplayPerf::begin(p4DisplayPerf.ui,start);p4UpdateUi();
    P4DisplayPerf::end(p4DisplayPerf.ui,micros()-start);
  }
  p4SavedTick();
  const uint32_t start=micros();
  const uint64_t previousFlush=p4DisplayPerf.flush.totalUs;
  P4DisplayPerf::begin(p4DisplayPerf.handler,start);
  lv_timer_handler();
  p4DisplayPerf.handled(micros()-start,p4DisplayPerf.flush.totalUs-previousFlush,1000u*LV_DISP_DEF_REFR_PERIOD);
}
