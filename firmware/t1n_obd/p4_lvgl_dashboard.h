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
#include "health_limits.h"
#include "p4_trip.h"
#include "p4_boot_logo.h"
#include "p4_fuel_cal.h"

// The diagnostic loop publishes plain numeric values; LVGL owns all its objects
// on the display task and never opens ECU sessions or accesses browser history.
struct P4Metric { float value; uint32_t updated; bool valid; };
static constexpr int P4_METRICS=32, P4_POINTS=96;
// Metrics 18 and 19 are worked out on the display task from the trip's fuel
// economy (p4Derive); the diagnostic loop leaves them empty. Channels past the
// selectable metrics feed charts only (target lines).
static constexpr int P4_MPG_NOW=18, P4_MPG_TRIP=19, P4_FUEL_RATE=20;
// Metrics 24-29 come from the transmission (kept on the second K-line).
static constexpr int P4_GEAR=24, P4_TRANS_TEMP=25, P4_SHIFT_PRESSURE=28, P4_TRANS_LIMP=29;
// Metrics 30-31: measured air mass and the ECU's air-mass target (kg/h).
static constexpr int P4_MAF=30, P4_MAF_TARGET=31;
static constexpr int P4_IDLE_TARGET=32, P4_CHANNELS=33;
// Fill-up calibration of the fuel estimate (actual / estimated), display task.
static float p4FuelCal=1.0f;
// module: the ECU the scanner is talking to (0 = engine). While it briefly
// visits another module, engine readings pause but the session continues.
struct P4Snapshot { P4Metric metric[P4_CHANNELS]; bool connected; uint8_t module; uint32_t generation,admittedAt; };
static const char *const p4Names[P4_METRICS]={"Coolant", "Engine oil", "Battery", "Fuel rail", "Boost / MAP", "Low-side fuel", "Rail target", "Boost target", "Intake air", "Fuel temperature", "EGT before cat", "EGT after cat", "Engine load", "EGR duty", "Boost duty", "Fuel quantity", "Engine RPM", "Vehicle speed", "Instant MPG", "Trip MPG", "Fuel flow", "Accelerator", "Rail valve current", "Barometer", "Gear", "Trans temp", "Converter slip", "Turbine RPM", "Shift pressure", "Trans limp mode", "Air mass", "Air-mass target"};
static const char *const p4Units[P4_METRICS]={"F","F","V","psi","psi","psi","psi","psi","F","F","F","F","%","%","%","mm3","rpm","mph","mpg","mpg","gal/h","%","mA","inHg","","F","rpm","rpm","psi","","kg/h","kg/h"};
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
static lv_obj_t *p4Status,*p4StatusDot,*p4EngineState,*p4SessionClock,*p4AlertChip,*p4AlertChipText,*p4DriveLock,*p4Logo;
static lv_obj_t *p4MuteButton,*p4MuteText,*p4NightButton,*p4NightText,*p4Footer,*p4Picker,*p4Toast,*p4TestLock;
static constexpr int P4_PAGES=7;
enum : int { P4_DRIVE=0,P4_SENSORS=1,P4_TESTS=2,P4_ALERTS=3,P4_TRIP=4,P4_MORE=5,P4_FAULTS=6 };
// Left-to-right nav order. Swipes skip Tests so a brush never opens output tests.
static constexpr int p4NavOrder[P4_PAGES]={P4_DRIVE,P4_SENSORS,P4_TRIP,P4_FAULTS,P4_ALERTS,P4_TESTS,P4_MORE};
static constexpr int p4SwipeOrder[]={P4_DRIVE,P4_SENSORS,P4_TRIP,P4_FAULTS,P4_ALERTS,P4_MORE};
static lv_obj_t *p4Pages[P4_PAGES],*p4Nav[P4_PAGES];
static lv_obj_t *p4AlertNavBadge,*p4AlertNavCount;
// Group navigation only changes which readings are shown; it starts no sensor jobs.
// Tabs: six reading tiles each, except Targets (actual beside target) and
// Wheels (overhead view). Rail, boost and air-mass targets live on Targets.
static constexpr unsigned P4_SENSOR_TABS=7,P4_TARGETS_TAB=1,P4_WHEELS_TAB=6;
static constexpr uint8_t P4_NO_TILE=0xff;
static constexpr uint8_t P4_SENSOR_GROUP[P4_SENSOR_TABS][6]={
  {0,1,2,3,4,5},                  // Basics
  {P4_NO_TILE,P4_NO_TILE,P4_NO_TILE,P4_NO_TILE,P4_NO_TILE,P4_NO_TILE},  // Targets
  {0,1,8,9,10,11},                // Temps
  {16,12,30,21,22,13},            // Engine: RPM, load, air mass, pedal, rail valve, EGR duty
  {18,19,20,17,15,23},            // Economy
  {24,25,26,27,28,29},            // Transmission
  {P4_NO_TILE,P4_NO_TILE,P4_NO_TILE,P4_NO_TILE,P4_NO_TILE,P4_NO_TILE},  // Wheels
};
static lv_obj_t *p4SensorTabs[P4_SENSOR_TABS];
static unsigned p4SensorGroup=0;
enum class P4Kind : uint8_t { Gauge,Bar,Compact,Sensor };
struct P4Tile { lv_obj_t *card,*title,*value,*unit,*detail,*arc,*zoneWarn,*zoneBad,*bar,*marker,*delta; P4Kind kind; };
static constexpr int P4_DRIVE_SLOTS=8;
static P4Tile p4Drive[P4_DRIVE_SLOTS],p4Sensor[6];
// Drive slots: two arc gauges, two target bars, four compact readings.
static constexpr uint8_t P4_DEFAULT_DRIVE[P4_DRIVE_SLOTS]={0,1,4,3,P4_GEAR,16,17,18};
static uint8_t p4Choice[P4_DRIVE_SLOTS]={0,1,4,3,P4_GEAR,16,17,18};
static float p4History[P4_POINTS][P4_METRICS];
static uint16_t p4HistoryCount=0;
static uint32_t p4HistoryElapsed[P4_POINTS],p4HistoryGeneration=0,p4SessionAdmittedAt=0;
static uint32_t p4SamplePeriod=5000,p4LastSample=0,p4SessionStarted=0,p4HistoryRevision=0;
static bool p4WasConnected=false,p4Running=false;
// Last fresh value of each metric in this session, kept so a dropout dims the
// reading with its age instead of blanking it. Cleared on every new session.
struct P4Last { float value; uint32_t at; bool has; };
static P4Last p4Last[P4_METRICS];
static float p4PeakHigh[P4_METRICS],p4PeakLow[P4_METRICS];
static P4Trip p4Trip;
static P4FuelCal p4Tank;  // fuel since the last fill-up and the calibration factor
static int p4Page=P4_DRIVE,p4PickerSlot=-1;
static uint32_t p4LastTick=0,p4LastUi=0,p4MovingUntil=0,p4ToastUntil=0,p4TripArmedUntil=0,p4LayoutArmedUntil=0;
static bool p4Night=false;
static uint8_t p4DayBright=100,p4NightBright=40;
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
// Backlight duty through the LT7381 PWM0/PWM1 compare registers, against the
// period of 100 counts the init sequence programs. Not yet verified on the
// panel; the floor keeps a wrong polarity or wiring from blacking out the dash.
static bool p4SetBacklight(uint8_t percent) {
  if(percent<30)percent=30;
  if(percent>100)percent=100;
  return p4WriteReg(0x88,percent)&&p4WriteReg(0x8c,percent);
}
// Before deep sleep (93_ignition_sleep.ino): backlight PWM to zero, below the
// normal 30% floor, and the panel output off, so the screen goes dark even if
// the backlight does not follow PWM. The display task calls it between frames.
static volatile bool p4SleepRequested=false,p4SleepDone=false;
static void p4DashboardSleep() {
  p4WriteReg(0x88,0); p4WriteReg(0x8c,0);
  p4WriteReg(0x12,0x80);  // DPCR: display off (init sets 0xc0)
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
// Touch evidence for /api/display/status: what the panel reported, not what
// LVGL did with it. Written only by the display task.
struct P4TouchStats { uint32_t reads,failures,contacts,presses,offPanel,lastAt; uint16_t lastX,lastY; uint8_t lastCount; };
static volatile P4TouchStats p4TouchStats{};
static void p4TouchRead(lv_indev_drv_t *,lv_indev_data_t *data) {
  const uint32_t start=micros();
  P4DisplayPerf::begin(p4DisplayPerf.input,start,1000u*LV_INDEV_DEF_READ_PERIOD);
  GslTouch points[5]; uint8_t count=0;
  const bool read=touchReady && touch.readTouch(points,5,count);
  p4TouchStats.reads++; if(touchReady&&!read)p4TouchStats.failures++;
  static bool was=false;  // LVGL zeroes data before each read
  if(read && count) {
    p4TouchStats.contacts++; p4TouchStats.lastX=points[0].x; p4TouchStats.lastY=points[0].y;
    p4TouchStats.lastCount=count; p4TouchStats.lastAt=millis();
  }
  if(read && count && points[0].x<1024 && points[0].y<600) {
    data->point.x=points[0].x; data->point.y=points[0].y; data->state=LV_INDEV_STATE_PRESSED;
    if(!was){p4TouchStats.presses++;Serial.printf("Touch press %u,%u\n",points[0].x,points[0].y);}
    was=true;
  } else {
    if(read&&count&&!was){p4TouchStats.offPanel++;Serial.printf("Touch outside panel %u,%u\n",points[0].x,points[0].y);}
    data->state=LV_INDEV_STATE_RELEASED; was=read&&count;
  }
  P4DisplayPerf::end(p4DisplayPerf.input,micros()-start);
}
static void p4RefreshMonitor(lv_disp_drv_t *,uint32_t,uint32_t pixels){
  p4DisplayPerf.refreshed(micros(),pixels);
}
// Sub-pages (tests, CSV, saved history, sound) keep their fixed dark colors.
static lv_obj_t *p4Label(lv_obj_t *parent,const char *text,int x,int y,const lv_font_t *font,uint32_t color) {
  lv_obj_t *label=lv_label_create(parent); lv_label_set_text(label,text); lv_obj_set_pos(label,x,y);
  lv_obj_set_style_text_color(label,lv_color_hex(color),0); lv_obj_set_style_text_font(label,font,0); return label;
}
// ---------------------------------------------------------------------------
// Palette and shared styles. Dashboard objects use these shared styles, so a
// night/day switch is one style update instead of touching every widget.
struct P4Palette { uint32_t screen,card,raised,border,text,muted,dim,accent,select,ok,warn,bad,alarm; };
static constexpr P4Palette P4_DAY={0x08131e,0x111f2d,0x1a2e3e,0x293e55,0xf0f6fb,0x9db4c5,0x566b7c,0x42c3df,0x185269,0x5fd39a,0xffc15a,0xff6b63,0x3a0d10};
static constexpr P4Palette P4_NIGHT={0x000000,0x0a0e12,0x121a21,0x1c262f,0xb3bec6,0x6f7d88,0x3a444d,0x2a8597,0x0d2f3d,0x3c9467,0xc28b2e,0xc9483f,0x240608};
static const P4Palette &p4Pal(){ return p4Night?P4_NIGHT:P4_DAY; }
// ECU targets everywhere (bar markers, "TARGET" text, chart target lines):
// violet, so a target is never mistaken for an amber warning.
static constexpr uint32_t P4_TARGET_COLOR=0xc58bff;
static uint32_t p4TargetColor(){ return p4Night?0x8f6bbd:P4_TARGET_COLOR; }
static lv_style_t p4StyleScreen,p4StyleCard,p4StyleRaised,p4StyleText,p4StyleMuted,p4StyleSelected,p4StyleDisabled;
static void p4ApplyPalette(){
  static bool ready=false;
  const P4Palette &p=p4Pal();
  if(!ready){
    for(lv_style_t *s:{&p4StyleScreen,&p4StyleCard,&p4StyleRaised,&p4StyleText,&p4StyleMuted,&p4StyleSelected,&p4StyleDisabled})lv_style_init(s);
    for(lv_style_t *s:{&p4StyleScreen,&p4StyleCard,&p4StyleRaised}){
      lv_style_set_bg_opa(s,LV_OPA_COVER);lv_style_set_pad_all(s,0);lv_style_set_shadow_width(s,0);
    }
    lv_style_set_border_width(&p4StyleScreen,0);lv_style_set_radius(&p4StyleScreen,0);
    lv_style_set_border_width(&p4StyleCard,1);lv_style_set_radius(&p4StyleCard,14);
    lv_style_set_border_width(&p4StyleRaised,1);lv_style_set_radius(&p4StyleRaised,12);
    lv_style_set_border_width(&p4StyleSelected,2);
    lv_style_set_opa(&p4StyleDisabled,LV_OPA_40);
  }
  lv_style_set_bg_color(&p4StyleScreen,lv_color_hex(p.screen));
  lv_style_set_bg_color(&p4StyleCard,lv_color_hex(p.card));lv_style_set_border_color(&p4StyleCard,lv_color_hex(p.border));
  lv_style_set_bg_color(&p4StyleRaised,lv_color_hex(p.raised));lv_style_set_border_color(&p4StyleRaised,lv_color_hex(p.border));
  lv_style_set_text_color(&p4StyleText,lv_color_hex(p.text));
  lv_style_set_text_color(&p4StyleMuted,lv_color_hex(p.muted));
  lv_style_set_bg_color(&p4StyleSelected,lv_color_hex(p.select));lv_style_set_border_color(&p4StyleSelected,lv_color_hex(p.accent));
  if(ready)lv_obj_report_style_change(nullptr);
  ready=true;
}
static void p4SetText(lv_obj_t *label,const char *text) { if(strcmp(lv_label_get_text(label),text)) lv_label_set_text(label,text); }
// Hidden-flag changes invalidate even when unchanged, so only touch real changes.
static void p4Show(lv_obj_t *o,bool show) {
  if(!o||show!=lv_obj_has_flag(o,LV_OBJ_FLAG_HIDDEN))return;
  if(show)lv_obj_clear_flag(o,LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(o,LV_OBJ_FLAG_HIDDEN);
}
static void p4Tint(lv_obj_t *o,uint32_t color) {
  const lv_color_t c=lv_color_hex(color);
  if(lv_obj_get_style_text_color(o,0).full!=c.full)lv_obj_set_style_text_color(o,c,0);
}
static void p4Fill(lv_obj_t *o,uint32_t color) {
  const lv_color_t c=lv_color_hex(color);
  if(lv_obj_get_style_bg_color(o,0).full!=c.full)lv_obj_set_style_bg_color(o,c,0);
}
static void p4Outline(lv_obj_t *o,uint32_t color) {
  const lv_color_t c=lv_color_hex(color);
  if(lv_obj_get_style_border_color(o,0).full!=c.full)lv_obj_set_style_border_color(o,c,0);
}
static void p4ArcTint(lv_obj_t *o,uint32_t color,lv_part_t part) {
  const lv_color_t c=lv_color_hex(color);
  if(lv_obj_get_style_arc_color(o,part).full!=c.full)lv_obj_set_style_arc_color(o,c,part);
}
// lv_arc_set_bg_angles invalidates even when unchanged.
static void p4ArcAngles(lv_obj_t *o,uint16_t start,uint16_t end) {
  if(lv_arc_get_bg_angle_start(o)!=start||lv_arc_get_bg_angle_end(o)!=end)lv_arc_set_bg_angles(o,start,end);
}
static void p4Enable(lv_obj_t *o,bool enabled) {
  if(enabled)lv_obj_clear_state(o,LV_STATE_DISABLED); else lv_obj_add_state(o,LV_STATE_DISABLED);
}
static void p4Check(lv_obj_t *o,bool checked) {
  if(checked)lv_obj_add_state(o,LV_STATE_CHECKED); else lv_obj_clear_state(o,LV_STATE_CHECKED);
}
static bool p4Fresh(const P4Metric &m,uint32_t now) { return m.valid && (uint32_t)(now-m.updated)<24000; }
static bool p4Current(const P4Metric &m,uint32_t now) {
  // Admission precedes the first display tick. Accept measurements that already
  // arrived for this generation, but never copy a prior session's reading.
  return p4Fresh(m,now) && uint32_t(now-m.updated)<=uint32_t(now-p4SessionAdmittedAt);
}
static float p4American(int i,float v) {
  if(i==0||i==1||(i>=8&&i<=11)||i==P4_TRANS_TEMP) return v*1.8f+32.0f;
  if(i==3||i==5||i==6) return v*14.5038f;
  if(i==4||i==7||i==P4_SHIFT_PRESSURE) return v*0.0145038f;  // hPa or mbar -> psi
  if(i==17) return v*0.621371f;
  if(i==P4_FUEL_RATE) return v*p4FuelCal/3.785411784f;  // calibrated L/h -> US gal/h
  if(i==23) return v*0.0295300f;                         // hPa -> inHg
  return v;
}
static int p4Decimals(int i) { return (i==20||i==23)?2:(i==2||i==4||i==5||i==7||i==15||i==18||i==19||i==P4_SHIFT_PRESSURE)?1:0; }
// The large dashboard fonts contain only 0-9 . - + : % space and N O P R S E Y.
static void p4Number(int i,float v,char *out,size_t n) {
  // Gear: 1-5, 0 neutral, -1 reverse, -2 park (30_modules.ino).
  if(i==P4_GEAR){const int g=int(lroundf(v));if(g>=1&&g<=5)snprintf(out,n,"%d",g);else snprintf(out,n,"%s",g==0?"N":g==-1?"R":g==-2?"P":"--");return;}
  if(i==P4_TRANS_LIMP){snprintf(out,n,"%s",v>=0.5f?"YES":"NO");return;}
  snprintf(out,n,"%.*f",p4Decimals(i),(double)v);
}
static void p4Format(int i,float v,char *out,size_t n) {
  char number[24];p4Number(i,v,number,sizeof(number));
  if(*p4Units[i])snprintf(out,n,"%s %s",number,p4Units[i]);else snprintf(out,n,"%s",number);
}
// Display scale for gauges and bars, in displayed (US) units.
static constexpr float p4ScaleLow[P4_METRICS]={100,100,10,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,25,-2,100,0,0,0,0,0,0};
static constexpr float p4ScaleHigh[P4_METRICS]={260,300,16,23000,45,100,23000,45,200,200,1600,1600,100,100,100,80,5000,100,40,40,5,100,2000,31,5,300,500,5000,250,1,600,600};
static int16_t p4ScalePos(int i,float shown) {
  if(!isfinite(shown))return 0;
  float f=(shown-p4ScaleLow[i])/(p4ScaleHigh[i]-p4ScaleLow[i]);
  if(f<0)f=0; if(f>1)f=1;
  return int16_t(f*1000.0f+0.5f);
}
// The single source of reading colors, shared with the web API's engineHealth.
static health::Level p4Level(int i,float raw,bool running) {
  if(i==0)return health::coolant(raw);
  if(i==1)return health::oilTemp(raw);
  if(i==2)return health::battery(raw,running);
  // Transmission fluid: 722.6 runs about 80-100 C; hot above 115 C, critical above 130 C.
  if(i==P4_TRANS_TEMP)return raw>130?health::Level::Bad:raw>115?health::Level::Warn:health::Level::Ok;
  if(i==P4_TRANS_LIMP)return raw>=0.5f?health::Level::Bad:health::Level::Ok;
  return health::Level::Neutral;
}
static uint32_t p4LevelColor(health::Level level,uint32_t neutral) {
  const P4Palette &p=p4Pal();
  return level==health::Level::Bad?p.bad:level==health::Level::Warn?p.warn:level==health::Level::Ok?p.ok:neutral;
}
// High-side warning bands in displayed units; only where a limit is defined.
static bool p4Zone(int i,float &warn,float &bad) {
  if(i==0){warn=p4American(0,health::CoolantWarnC);bad=p4American(0,health::CoolantBadC);return true;}
  if(i==1){warn=p4American(1,health::OilWarnC);bad=p4American(1,health::OilBadC);return true;}
  return false;
}
static int p4TargetOf(int i) { return i==3?6:i==4?7:i==P4_MAF?P4_MAF_TARGET:-1; }
// How far a reading may sit from its ECU target before the gap is highlighted
// (displayed units). Transients pass through this band; a steady gap is the signal.
static float p4TargetTolerance(int i) { return i==4?2.5f:i==3?1500.0f:i==P4_MAF?15.0f:i==16?50.0f:0.0f; }
// "+2.8 psi" for actual minus target, in the actual reading's units.
static void p4Delta(int i,float d,char *out,size_t n) {
  if(fabsf(d)<0.5f*powf(10.0f,-float(p4Decimals(i))))d=0;
  char number[24];snprintf(number,sizeof(number),"%+.*f",p4Decimals(i),(double)d);
  if(d==0)snprintf(number,sizeof(number),"%.*f",p4Decimals(i),0.0);
  if(*p4Units[i])snprintf(out,n,"%s %s",number,p4Units[i]);else snprintf(out,n,"%s",number);
}
enum class P4Read : uint8_t { Live,Stale,Waiting,Missing,Offline };
struct P4Reading { P4Read state; float shown; uint32_t age; };
static bool p4IsTrans(int i) { return i>=P4_GEAR&&i<=P4_TRANS_LIMP; }
static P4Reading p4Resolve(const P4Snapshot &s,int i,uint32_t now) {
  const P4Metric &m=s.metric[i];
  if(s.connected&&p4Current(m,now))return {P4Read::Live,p4American(i,m.value),0};
  if(p4Last[i].has&&uint32_t(now-p4Last[i].at)<600000u)return {P4Read::Stale,p4American(i,p4Last[i].value),uint32_t(now-p4Last[i].at)};
  if(!s.connected)return {P4Read::Offline,NAN,0};
  if(p4SessionStarted&&uint32_t(now-p4SessionStarted)>=10000u)return {P4Read::Missing,NAN,0};
  return {P4Read::Waiting,NAN,0};
}
static void p4Age(uint32_t ms,char *out,size_t n) {
  const unsigned long s=ms/1000u;
  if(s<120)snprintf(out,n,"%lu s",s); else snprintf(out,n,"%lu min",s/60u);
}
static lv_obj_t *p4Panel(lv_obj_t *parent,int x,int y,int w,int h,uint32_t color) {
  lv_obj_t *o=lv_obj_create(parent); lv_obj_set_pos(o,x,y); lv_obj_set_size(o,w,h);
  lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_style_pad_all(o,0,0);
  lv_obj_set_style_bg_color(o,lv_color_hex(color),0); lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
  lv_obj_set_style_border_color(o,lv_color_hex(0x293e55),0); lv_obj_set_style_border_width(o,1,0);
  lv_obj_set_style_radius(o,16,0); return o;
}
static lv_obj_t *p4Card(lv_obj_t *parent,int x,int y,int w,int h,lv_style_t *style=&p4StyleCard) {
  lv_obj_t *o=lv_obj_create(parent); lv_obj_set_pos(o,x,y); lv_obj_set_size(o,w,h);
  lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE); lv_obj_add_style(o,style,0); return o;
}
static lv_obj_t *p4Text(lv_obj_t *parent,const char *text,int x,int y,const lv_font_t *font,lv_style_t *style=&p4StyleText) {
  lv_obj_t *l=lv_label_create(parent); lv_label_set_text(l,text); lv_obj_set_pos(l,x,y);
  lv_obj_add_style(l,style,0); lv_obj_set_style_text_font(l,font,0); return l;
}
static lv_obj_t *p4Button(lv_obj_t *parent,const char *text,int x,int y,int w,int h,lv_event_cb_t cb,void *data=nullptr,const lv_font_t *font=&lv_font_montserrat_20) {
  lv_obj_t *b=p4Card(parent,x,y,w,h,&p4StyleRaised);
  lv_obj_add_style(b,&p4StyleSelected,LV_STATE_CHECKED);lv_obj_add_style(b,&p4StyleDisabled,LV_STATE_DISABLED);
  lv_obj_add_flag(b,LV_OBJ_FLAG_CLICKABLE); p4PressFeedback(b);
  if(cb)lv_obj_add_event_cb(b,cb,LV_EVENT_CLICKED,data);
  lv_obj_center(p4Text(b,text,0,0,font)); return b;
}
// Movement lock: a fresh vehicle speed above 3 mph holds the lock for 10 s.
static bool p4Driving() { return p4MovingUntil&&int32_t(p4MovingUntil-millis())>0; }
static void p4ShowToast(const char *text) {
  if(!p4Toast)return;
  p4SetText(lv_obj_get_child(p4Toast,0),text);p4Show(p4Toast,true);
  p4ToastUntil=millis()+2500;if(!p4ToastUntil)p4ToastUntil=1;
}
// Gestures send CLICKED on release as well; a swiped press is not a tap.
static bool p4Swiping() { lv_indev_t *indev=lv_indev_get_act(); return indev&&lv_indev_get_gesture_dir(indev)!=LV_DIR_NONE; }
#include "p4_operator_tests.h"
#include "p4_alerts_page.h"
#include "p4_audible_controls.h"
#include "p4_faults_page.h"
static P4AlertsSnapshot p4AlertsShared{};
#include "p4_vehicle_view.h"
static P4VehicleView p4VehicleShared{};
static P4VehicleView p4ReadVehicle() {
  P4VehicleView v; portENTER_CRITICAL(&p4SnapshotLock); v=p4VehicleShared; portEXIT_CRITICAL(&p4SnapshotLock); return v;
}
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
static const ValueState p4NoValue{};  // derived metrics: filled on the display task
static void p4PublishReadings() {
  const ValueState *v[P4_CHANNELS]={&engCoolant,&engOilTemp,&engBattery,&engRail,&engBoost,&engLowFuel,&engRailTarget,&engBoostTarget,&engIntake,&engFuelTemp,&engEgtPre,&engEgtPost,&engLoad,&engEgr,&engBoostDuty,&engFuelQty,&engRpm,&engSpeed,&p4NoValue,&p4NoValue,&engFuelRate,&engPedal1,&engDrvCurrent,&engAtmos,&egsGear,&egsTemp,&egsConverterSlip,&egsTurbineRpm,&egsShiftPressure,&egsLimp,&engMaf,&engMafTarget,&engIdleTarget};
  P4Snapshot s{}; for(int i=0;i<P4_CHANNELS;i++) s.metric[i]=p4Metric(*v[i]);
  s.connected=cr2Connected&&diagnosticSession;s.module=(uint8_t)activeModule;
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
  // Boost / rail warning: an active one, else the most recent this boot.
  int perf=-1;
  for(int k=0;k<deviation::Count;k++){
    const deviation::State &d=deviationStates[k];
    if(d.active){perf=k;break;}
    if(d.lastActiveMs&&(perf<0||int32_t(d.lastActiveMs-deviationStates[perf].lastActiveMs)>0))perf=k;
  }
  uint32_t perfEpisodes=0;bool perfKnown=false;
  for(int k=0;k<deviation::Count;k++){perfEpisodes+=deviationStates[k].episodes;perfKnown|=deviationStates[k].lastUsableMs!=0;}
  alerts.perf.known=perfKnown;alerts.perf.episodes=perfEpisodes;
  if(perf>=0){
    const deviation::Rule &r=deviation::Rules[perf];const deviation::State &d=deviationStates[perf];
    const float scale=r.boost?0.0145038f:14.5038f;
    alerts.perf.active=d.active;alerts.perf.label=r.label;alerts.perf.chip=r.chip;alerts.perf.action=r.action;
    alerts.perf.deviationPsi=isfinite(d.deviation)?float(d.deviation)*scale:NAN;alerts.perf.worstPsi=float(d.worst)*scale;
    alerts.perf.lastActiveAgoMs=now-d.lastActiveMs;
  }
  // Fault codes from the automatic engine and transmission scans.
  static P4FaultsSnapshot faults;
  uint32_t revision=2166136261u;
  auto mix=[&](uint32_t v){for(int k=0;k<4;k++){revision=(revision^(v&0xFF))*16777619u;v>>=8;}};
  for(int i=0;i<2;i++){
    const MonModule &mm=monModules[P4_FAULT_MODULES[i]];P4FaultModule &out=faults.module[i];
    out.baseline=mm.dtcBaseline;out.count=mm.dtcCount>32?32:mm.dtcCount;
    out.scannedAgoMs=mm.lastDtcUptimeMs?now-mm.lastDtcUptimeMs:0;
    mix(out.baseline);mix(out.count);
    if(i==1)mix(mm.acceptedDtcScan);
    for(uint8_t k=0;k<out.count;k++){
      P4FaultCode &c=out.codes[k];c.raw=mm.codes[k];c.status=mm.statuses[k];c.detail=mm.details[k];
      c.unread=faultInbox.find(P4_FAULT_MODULES[i],c.raw)!=0;
      if(i==1)readEgsPublishedFrame(mm.acceptedDtcScan,c.raw,faults.transmissionFrames[k]);
      mix(c.raw|uint32_t(c.status)<<16|uint32_t(c.unread)<<24);mix(c.detail.kind|c.detail.value<<8|c.detail.state<<16|uint32_t(c.detail.nrc)<<24);
    }
  }
  faults.revision=revision;
  P4VehicleView vehicle{};vehicleChecksView(vehicle);
  portENTER_CRITICAL(&p4SnapshotLock);
  p4Snapshot=s; p4AlertsShared=alerts; p4FaultsShared=faults; p4VehicleShared=vehicle;
  portEXIT_CRITICAL(&p4SnapshotLock);
}
#endif
// Fuel economy readings, refreshed by p4Observe once a second.
static P4Metric p4MpgNow{NAN,0,false},p4MpgTrip{NAN,0,false};
static P4Snapshot p4ReadSnapshot() {
  P4Snapshot s; portENTER_CRITICAL(&p4SnapshotLock); s=p4Snapshot; portEXIT_CRITICAL(&p4SnapshotLock);
  s.metric[P4_MPG_NOW]=p4MpgNow;s.metric[P4_MPG_TRIP]=p4MpgTrip;
  return s;
}
// ---------------------------------------------------------------------------
// Drive tile picker. Opened by a long press, never by a tap, and only parked.
static void p4UpdateUi();
static void p4ChartDetailOpen(int metric);
static void p4ClosePicker(lv_event_t *) { if(p4Picker) { lv_obj_del(p4Picker); p4Picker=nullptr; } }
static void p4SaveLayout() {
  Preferences pref; if(pref.begin("p4dashboard",false)) { pref.putBytes("drive",p4Choice,sizeof(p4Choice)); pref.end(); }
}
static void p4ChooseMetric(lv_event_t *event) {
  const int metric=(int)(intptr_t)lv_event_get_user_data(event);
  if(p4PickerSlot>=0 && p4PickerSlot<P4_DRIVE_SLOTS && metric>=0 && metric<P4_METRICS && !p4Driving()) {
    p4Choice[p4PickerSlot]=metric; p4SaveLayout();
  }
  p4ClosePicker(nullptr); p4UpdateUi();
}
static void p4OpenPicker(int slot) {
  if(p4Picker||slot<0||slot>=P4_DRIVE_SLOTS)return;
  p4PickerSlot=slot;
  p4Picker=p4Card(lv_scr_act(),0,0,1024,600,&p4StyleScreen);
  lv_obj_set_style_bg_opa(p4Picker,LV_OPA_80,0); lv_obj_add_flag(p4Picker,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t *panel=p4Card(p4Picker,172,24,680,552,&p4StyleRaised); lv_obj_add_flag(panel,LV_OBJ_FLAG_CLICKABLE);
  char title[64]; snprintf(title,sizeof(title),"Replace %s with",p4Names[p4Choice[slot]]);
  p4Text(panel,title,24,22,&lv_font_montserrat_24);
  p4Button(panel,"Cancel",516,12,148,52,p4ClosePicker);
  lv_obj_t *list=lv_obj_create(panel); lv_obj_remove_style_all(list);
  lv_obj_set_pos(list,16,78); lv_obj_set_size(list,648,458); lv_obj_set_scroll_dir(list,LV_DIR_VER);
  const P4Snapshot available=p4ReadSnapshot();
  int row=0;
  for(int i=0;i<P4_METRICS;i++) {
    if((i==10||i==11||i==13||i==14)&&!available.metric[i].valid)continue;
    lv_obj_t *item=p4Button(list,p4Names[i],0,row++*62,632,56,p4ChooseMetric,(void *)(intptr_t)i);
    lv_obj_t *label=lv_obj_get_child(item,0); lv_obj_align(label,LV_ALIGN_LEFT_MID,18,0);
    lv_obj_align(p4Text(item,p4Units[i],0,0,&lv_font_montserrat_20,&p4StyleMuted),LV_ALIGN_RIGHT_MID,-18,0);
    p4Check(item,i==p4Choice[slot]);
  }
}
static void p4TileTap(lv_event_t *event) {
  if(p4Page!=P4_DRIVE||p4Picker||p4Swiping())return;
  const int slot=(int)(intptr_t)lv_event_get_user_data(event);
  if(slot>=0&&slot<P4_DRIVE_SLOTS)p4ChartDetailOpen(p4Choice[slot]);
}
static void p4TileLongPress(lv_event_t *event) {
  if(p4Page!=P4_DRIVE||p4Picker||p4Swiping())return;
  if(p4Driving()){p4ShowToast("Stop the vehicle to change Drive tiles");return;}
  p4OpenPicker((int)(intptr_t)lv_event_get_user_data(event));
}
// ---------------------------------------------------------------------------
// Session history: fixed-size cache over the whole connected session. Successive
// compression halves older points and doubles the interval instead of dropping trip start.
static void p4Capture(const P4Snapshot &s,uint32_t now) {
  // Only a new engine session clears the cache (engine_session.h). Link losses
  // and scheduled visits to other modules keep the session and its history.
  if(s.connected&&(s.generation!=p4HistoryGeneration||s.admittedAt!=p4SessionAdmittedAt)) {
    p4HistoryGeneration=s.generation; p4SessionAdmittedAt=s.admittedAt; p4HistoryCount=0; p4SamplePeriod=5000;
    p4LastSample=now-5000; p4SessionStarted=now; p4HistoryRevision++;
    for(int i=0;i<P4_METRICS;i++){p4Last[i]={0,0,false};p4PeakHigh[i]=-INFINITY;p4PeakLow[i]=INFINITY;}
  }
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
// Peaks, last-known values, trip totals and the movement lock from live readings.
// Trip, fuel totals and calibration survive restarts (NVS "p4trip"). The
// scanner loses power with the key, so saving only at engine stop lost the end
// of most drives. Saved once a minute while changing, and whenever the van comes
// to a stop, the engine stops, the vehicle link drops, the trip is reset or a
// fill-up is entered. About 200 bytes a minute is well within NVS wear levelling.
struct P4TripBlob {
  uint32_t magic,size; double meters; uint32_t movingMs,elapsedMs;
  float high[P4Trip::Metrics],low[P4Trip::Metrics]; uint8_t seen[P4Trip::Metrics];
  double econKm,econL; uint64_t econMs;
  double tankKm,tankL; uint64_t tankMs; uint8_t baseline; float factor; double pumpedL,estimatedL; uint16_t fills;
};
static constexpr uint32_t P4_TRIP_MAGIC=0x50495254;  // "TRIP"
static bool p4TripDirty=false;
static uint32_t p4TripSavedAt=0;
static void p4TripSave(uint32_t now) {
  P4TripBlob b{};b.magic=P4_TRIP_MAGIC;b.size=sizeof(b);
  b.meters=p4Trip.meters;b.movingMs=p4Trip.movingMs;b.elapsedMs=now-p4Trip.startedAt;
  for(int i=0;i<P4Trip::Metrics;i++){b.high[i]=p4Trip.high[i];b.low[i]=p4Trip.low[i];b.seen[i]=p4Trip.seen[i];}
  b.econKm=p4Trip.economy.km();b.econL=p4Trip.economy.liters();b.econMs=p4Trip.economy.coveredMs();
  b.tankKm=p4Tank.tank.km();b.tankL=p4Tank.tank.liters();b.tankMs=p4Tank.tank.coveredMs();b.baseline=p4Tank.baseline;
  b.factor=p4Tank.factor;b.pumpedL=p4Tank.pumpedL;b.estimatedL=p4Tank.estimatedL;b.fills=p4Tank.fills;
  Preferences pref;
  if(pref.begin("p4trip",false)){pref.putBytes("v1",&b,sizeof(b));pref.end();}
  p4TripSavedAt=now?now:1;p4TripDirty=false;
}
static void p4TripLoad(uint32_t now) {
  P4TripBlob b{};bool ok=false;
  Preferences pref;
  if(pref.begin("p4trip",true)){ok=pref.getBytesLength("v1")==sizeof(b)&&pref.getBytes("v1",&b,sizeof(b))==sizeof(b);pref.end();}
  if(!ok||b.magic!=P4_TRIP_MAGIC||b.size!=sizeof(b)||!isfinite(b.meters)||b.meters<0)return;
  p4Trip.meters=b.meters;p4Trip.movingMs=b.movingMs;p4Trip.startedAt=now-b.elapsedMs;
  for(int i=0;i<P4Trip::Metrics;i++){p4Trip.high[i]=b.high[i];p4Trip.low[i]=b.low[i];p4Trip.seen[i]=b.seen[i]!=0;}
  p4Trip.economy.restore(b.econKm,b.econL,b.econMs);
  p4Tank.tank.restore(b.tankKm,b.tankL,b.tankMs);p4Tank.baseline=b.baseline!=0;
  if(isfinite(b.factor)&&b.factor>=P4FuelCal::MinFactor&&b.factor<=P4FuelCal::MaxFactor)p4Tank.factor=b.factor;
  p4Tank.pumpedL=b.pumpedL;p4Tank.estimatedL=b.estimatedL;p4Tank.fills=b.fills;
  p4FuelCal=p4Tank.factor;p4TripSavedAt=now?now:1;
}
static void p4TripPersistTick(uint32_t now) {
  if(p4TripDirty&&uint32_t(now-p4TripSavedAt)>=60000u)p4TripSave(now);
}
static void p4Observe(const P4Snapshot &s,uint32_t now) {
  for(int i=0;i<P4_METRICS;i++) {
    const P4Metric &m=s.metric[i];
    if(!s.connected||!p4Current(m,now)||!isfinite(m.value))continue;
    p4Last[i]={m.value,m.updated,true};
    const float shown=p4American(i,m.value);
    if(shown>p4PeakHigh[i])p4PeakHigh[i]=shown;
    if(shown<p4PeakLow[i])p4PeakLow[i]=shown;
    p4Trip.sample(i,shown);
  }
  const P4Metric &speed=s.metric[17],&rpm=s.metric[16];
  const bool speedLive=s.connected&&p4Current(speed,now)&&isfinite(speed.value);
  static bool rolling=false,linked=false;
  if(speedLive){
    p4Trip.speed(speed.value,speed.updated);
    if(speed.value>4.8f){p4MovingUntil=now+10000;if(!p4MovingUntil)p4MovingUntil=1;}
    if(speed.value>1.0f){p4TripDirty=true;rolling=true;}
    // Stopped (parking, or at a light): save what this stretch added.
    else if(rolling){rolling=false;if(p4TripDirty&&uint32_t(now-p4TripSavedAt)>=10000u)p4TripSave(now);}
  } else p4Trip.gap();
  if(linked&&!s.connected&&p4TripDirty)p4TripSave(now);  // link lost: the key may be off
  linked=s.connected;
  const bool wasRunning=p4Running;
  p4Running=s.connected&&p4Current(rpm,now)&&health::engineRunning(rpm.valid,rpm.value);
  if(wasRunning&&!p4Running&&p4TripDirty)p4TripSave(now);  // engine stopped: keep the trip
  // Fuel economy once a second. Speed, fuel flow and RPM each refresh every few
  // seconds; a value is held only while it is under 15 s old.
  static uint32_t fuelAt=0;
  if(uint32_t(now-fuelAt)>=P4Trip::FuelStepMs){
    fuelAt=now;driveFuelCal=p4FuelCal;  // drive-log summaries use the same calibration
    const P4Metric &flow=s.metric[P4_FUEL_RATE];
    auto recent=[&](const P4Metric &m){return s.connected&&p4Current(m,now)&&uint32_t(now-m.updated)<15000&&isfinite(m.value);};
    const bool fresh=recent(speed)&&recent(flow)&&recent(rpm);
    p4Trip.fuel(now,fresh,speed.value,flow.value*p4FuelCal,fresh&&rpm.value>0);
    p4Tank.add(now,fresh,speed.value,flow.value,fresh&&rpm.value>0);
    if(fresh)p4TripDirty=true;
    // Instant MPG: 0 while stopped, capped at 99 (coasting on fuel cut).
    const fuel_economy::Instant instant=p4Trip.instant(now);
    if(!fresh)p4MpgNow.valid=false;
    else if(instant.state==fuel_economy::InstantState::Estimated)p4MpgNow={float(instant.mpg>99?99:instant.mpg),now,true};
    else if(instant.state==fuel_economy::InstantState::NoFuel)p4MpgNow={99,now,true};
    else p4MpgNow.valid=false;
    double average;
    if(p4Trip.economy.averageMpg(average)){if(fresh||!p4MpgTrip.valid)p4MpgTrip={float(average),now,true};}
    else p4MpgTrip.valid=false;
    p4TripPersistTick(now);
  }
}
// Display-task copy of the same retained points the user sees in the trend view.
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
#include "p4_drive_logs_page.h"
#include "p4_session_chart_detail.h"
#include "p4_saved_trend_page.h"
#include "p4_wifi_page.h"
#include "p4_update_page.h"
#include "p4_fillup_page.h"
// ---------------------------------------------------------------------------
// Reading tiles.
static lv_obj_t *p4ValueRow(lv_obj_t *parent,int x,int y,const lv_font_t *font,P4Tile &t) {
  lv_obj_t *row=lv_obj_create(parent); lv_obj_remove_style_all(row);
  lv_obj_set_pos(row,x,y); lv_obj_set_size(row,LV_SIZE_CONTENT,LV_SIZE_CONTENT);
  lv_obj_clear_flag(row,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(row,LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row,LV_FLEX_ALIGN_START,LV_FLEX_ALIGN_END,LV_FLEX_ALIGN_END);
  lv_obj_set_style_pad_column(row,8,0);
  t.value=p4Text(row,"--",0,0,font);
  t.unit=p4Text(row,"",0,0,&lv_font_montserrat_20,&p4StyleMuted); lv_obj_set_style_pad_bottom(t.unit,4,0);
  return row;
}
static lv_obj_t *p4MakeArc(lv_obj_t *parent,int x,int y,int size,int width) {
  lv_obj_t *arc=lv_arc_create(parent); lv_obj_set_pos(arc,x,y); lv_obj_set_size(arc,size,size);
  lv_obj_remove_style(arc,nullptr,LV_PART_KNOB); lv_obj_clear_flag(arc,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_pad_all(arc,0,LV_PART_MAIN); lv_obj_set_style_pad_all(arc,0,LV_PART_INDICATOR);
  lv_obj_set_style_arc_width(arc,width,LV_PART_MAIN); lv_obj_set_style_arc_width(arc,width,LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(arc,false,LV_PART_MAIN); lv_obj_set_style_arc_rounded(arc,false,LV_PART_INDICATOR);
  lv_arc_set_bg_angles(arc,135,45); lv_arc_set_range(arc,0,1000); lv_arc_set_value(arc,0);
  return arc;
}
static lv_obj_t *p4MakeZone(lv_obj_t *parent) {
  lv_obj_t *zone=p4MakeArc(parent,21,18,256,6);
  lv_obj_set_style_arc_opa(zone,LV_OPA_TRANSP,LV_PART_INDICATOR); lv_obj_add_flag(zone,LV_OBJ_FLAG_HIDDEN);
  return zone;
}
static void p4BuildTile(P4Tile &t,lv_obj_t *parent,P4Kind kind,int x,int y,int w,int h,int slot) {
  t={}; t.kind=kind;
  t.card=p4Card(parent,x,y,w,h);
  if(slot>=0) {
    lv_obj_add_flag(t.card,LV_OBJ_FLAG_CLICKABLE); p4PressFeedback(t.card);
    lv_obj_add_event_cb(t.card,p4TileTap,LV_EVENT_SHORT_CLICKED,(void *)(intptr_t)slot);
    lv_obj_add_event_cb(t.card,p4TileLongPress,LV_EVENT_LONG_PRESSED,(void *)(intptr_t)slot);
  }
  if(kind==P4Kind::Gauge) {
    t.zoneWarn=p4MakeZone(t.card); t.zoneBad=p4MakeZone(t.card);
    t.arc=p4MakeArc(t.card,31,28,236,18);
    t.value=p4Text(t.card,"--",0,0,&p4_font_dash_72); lv_obj_align(t.value,LV_ALIGN_TOP_MID,0,96);
    t.unit=p4Text(t.card,"",0,0,&lv_font_montserrat_20,&p4StyleMuted); lv_obj_align(t.unit,LV_ALIGN_TOP_MID,0,156);
    t.title=p4Text(t.card,"",0,0,&lv_font_montserrat_20,&p4StyleMuted); lv_obj_align(t.title,LV_ALIGN_TOP_MID,0,216);
    t.detail=p4Text(t.card,"",0,0,&lv_font_montserrat_14,&p4StyleMuted); lv_obj_align(t.detail,LV_ALIGN_TOP_MID,0,244);
    return;
  }
  t.title=p4Text(t.card,"",16,10,&lv_font_montserrat_20,&p4StyleMuted);
  if(kind==P4Kind::Bar) {
    p4ValueRow(t.card,16,40,&p4_font_dash_44,t);
    t.detail=p4Text(t.card,"",0,0,&lv_font_montserrat_20,&p4StyleMuted); lv_obj_align(t.detail,LV_ALIGN_TOP_RIGHT,-16,10);
    t.bar=lv_bar_create(t.card); lv_obj_set_pos(t.bar,16,98); lv_obj_set_size(t.bar,w-34,14);
    lv_obj_clear_flag(t.bar,LV_OBJ_FLAG_CLICKABLE); lv_bar_set_range(t.bar,0,1000);
    lv_obj_set_style_bg_opa(t.bar,LV_OPA_COVER,LV_PART_MAIN);
    lv_obj_set_style_radius(t.bar,4,LV_PART_MAIN); lv_obj_set_style_radius(t.bar,4,LV_PART_INDICATOR);
    t.marker=p4Card(t.card,16,86,6,38); lv_obj_set_style_radius(t.marker,3,0); lv_obj_set_style_border_width(t.marker,0,0);
    lv_obj_add_flag(t.marker,LV_OBJ_FLAG_HIDDEN);
    t.delta=p4Text(t.card,"",0,0,&lv_font_montserrat_28); lv_obj_align(t.delta,LV_ALIGN_TOP_RIGHT,-16,46);
  } else if(kind==P4Kind::Compact) {
    p4ValueRow(t.card,16,44,&p4_font_dash_44,t);
    t.detail=p4Text(t.card,"",16,122,&lv_font_montserrat_14,&p4StyleMuted);
  } else {
    p4ValueRow(t.card,18,58,&p4_font_dash_44,t);
    t.detail=p4Text(t.card,"",18,140,&lv_font_montserrat_20,&p4StyleMuted);
  }
}
static void p4TileRefresh(P4Tile &t,int i,const P4Snapshot &s,uint32_t now) {
  const P4Palette &p=p4Pal();
  const P4Reading r=p4Resolve(s,i,now);
  const bool live=r.state==P4Read::Live;
  char value[24]="--",detail[64]="",number[24];
  bool targetText=false;
  if(isfinite(r.shown))p4Number(i,r.shown,value,sizeof(value));
  p4SetText(t.title,p4Names[i]); p4SetText(t.value,value); p4SetText(t.unit,p4Units[i]);
  const health::Level level=live?p4Level(i,s.metric[i].value,p4Running):health::Level::Neutral;
  p4Tint(t.value,live?p4LevelColor(level,p.text):p.dim);
  p4Tint(t.unit,live?p.muted:p.dim);
  p4Outline(t.card,level==health::Level::Bad?p.bad:level==health::Level::Warn?p.warn:p.border);
  const int target=p4TargetOf(i);
  const bool targetLive=target>=0&&s.connected&&p4Current(s.metric[target],now);
  const float targetShown=targetLive?p4American(target,s.metric[target].value):NAN;
  if(r.state==P4Read::Stale){char age[16];p4Age(r.age,age,sizeof(age));snprintf(detail,sizeof(detail),t.kind==P4Kind::Bar?"STALE  %s":"NO FRESH DATA  %s",age);}
  else if(r.state==P4Read::Waiting)snprintf(detail,sizeof(detail),"Waiting for data");
  else if(r.state==P4Read::Missing)snprintf(detail,sizeof(detail),i==P4_MPG_NOW||i==P4_MPG_TRIP?"Needs speed and fuel data":p4IsTrans(i)?"Transmission not connected":"Not reported by ECU");
  else if(r.state==P4Read::Offline)snprintf(detail,sizeof(detail),"No ECU link");
  else if(level==health::Level::Bad)snprintf(detail,sizeof(detail),i==2?"OUT OF RANGE":"CRITICAL");
  else if(level==health::Level::Warn)snprintf(detail,sizeof(detail),i==2?"CHECK CHARGING":"HIGH");
  else if(targetLive){
    p4Number(target,targetShown,number,sizeof(number));
    if(t.kind==P4Kind::Bar||!live)snprintf(detail,sizeof(detail),"TARGET %s",number);
    else {char gap[32];p4Delta(i,r.shown-targetShown,gap,sizeof(gap));snprintf(detail,sizeof(detail),"TARGET %s   %s",number,gap);}
    targetText=true;
  }
  else if(i==P4_GEAR&&s.connected&&p4Current(s.metric[P4_TRANS_TEMP],now)){
    p4Number(P4_TRANS_TEMP,p4American(P4_TRANS_TEMP,s.metric[P4_TRANS_TEMP].value),number,sizeof(number));
    snprintf(detail,sizeof(detail),"TRANS %s F",number);
  }
  else if(i==P4_GEAR||i==P4_TRANS_LIMP)detail[0]=0;  // a peak gear or limp flag means nothing
  else if(i==P4_MPG_NOW&&p4MpgTrip.valid)snprintf(detail,sizeof(detail),"TRIP %.1f",double(p4MpgTrip.value));
  else if(i==P4_MPG_TRIP)snprintf(detail,sizeof(detail),"%.2f gal used",p4Trip.gallons());
  else if(i==P4_MPG_NOW)snprintf(detail,sizeof(detail),"Trip average pending");
  else if(isfinite(p4PeakHigh[i])){p4Number(i,p4PeakHigh[i],number,sizeof(number));snprintf(detail,sizeof(detail),"MAX %s",number);}
  p4SetText(t.detail,detail);
  p4Tint(t.detail,targetText?p4TargetColor():p.muted);
  if(t.delta) {
    // Actual minus target, green inside the tolerance band and amber outside it.
    char gap[32]="";
    const bool both=live&&targetLive&&targetText;
    if(both)p4Delta(i,r.shown-targetShown,gap,sizeof(gap));
    p4SetText(t.delta,gap);
    if(both)p4Tint(t.delta,fabsf(r.shown-targetShown)<=p4TargetTolerance(i)?p.ok:p.warn);
  }
  if(t.arc) {
    lv_arc_set_value(t.arc,p4ScalePos(i,r.shown));
    p4ArcTint(t.arc,p.border,LV_PART_MAIN);
    p4ArcTint(t.arc,live?p4LevelColor(level,p.accent):p.dim,LV_PART_INDICATOR);
    float warn,bad;const bool zones=p4Zone(i,warn,bad);
    p4Show(t.zoneWarn,zones);p4Show(t.zoneBad,zones);
    if(zones) {
      const int a=(135+p4ScalePos(i,warn)*270/1000)%360,b=(135+p4ScalePos(i,bad)*270/1000)%360;
      p4ArcAngles(t.zoneWarn,a,b); p4ArcAngles(t.zoneBad,b,45);
      p4ArcTint(t.zoneWarn,p.warn,LV_PART_MAIN); p4ArcTint(t.zoneBad,p.bad,LV_PART_MAIN);
    }
  }
  if(t.bar) {
    lv_bar_set_value(t.bar,p4ScalePos(i,r.shown),LV_ANIM_OFF);
    const lv_color_t track=lv_color_hex(p.border),fill=lv_color_hex(live?p.accent:p.dim);
    if(lv_obj_get_style_bg_color(t.bar,LV_PART_MAIN).full!=track.full)lv_obj_set_style_bg_color(t.bar,track,LV_PART_MAIN);
    if(lv_obj_get_style_bg_color(t.bar,LV_PART_INDICATOR).full!=fill.full)lv_obj_set_style_bg_color(t.bar,fill,LV_PART_INDICATOR);
    p4Show(t.marker,targetLive);
    if(targetLive) {
      const lv_coord_t x=lv_coord_t(13+p4ScalePos(target,targetShown)*(lv_obj_get_style_width(t.bar,0))/1000);
      if(lv_obj_get_style_x(t.marker,0)!=x)lv_obj_set_x(t.marker,x);
      p4Fill(t.marker,p4TargetColor());
    }
  }
}
// ---------------------------------------------------------------------------
// Status bar, alert chip and nav badge.
static lv_obj_t *p4TripValue[6],*p4TripFuelNote[2],*p4TripPeak[9],*p4TripReset,*p4TripFill,*p4TripCalNote,*p4BrightValue,*p4BrightLabel,*p4VolumeValue,*p4NightMode,*p4ToolLock,*p4LayoutReset,*p4SoundRules,*p4WifiButton,*p4UpdateButton;
static constexpr uint8_t p4TripPeakMetric[9]={0,1,4,3,10,8,2,16,17};
static void p4GoTo(int page);
// The header chip shows a low tire when nothing else is (39_tpms.ino); a tap
// then opens Tire sensors instead of the Alerts page.
static bool p4AlertChipTire;
static void p4AlertNavRefresh(const P4AlertsSnapshot &alerts,const audible::View &sound) {
  const P4Palette &p=p4Pal();
  unsigned critical=0,custom=0;
  for(uint8_t i=0;i<alerts.count&&i<3;i++)critical+=alerts.rows[i].active&&!alerts.rows[i].acknowledged;
  for(const auto &state:sound.custom)custom+=state.active&&!state.acknowledged;
  const unsigned count=critical+custom;
  const bool perf=alerts.perf.active&&alerts.perf.chip;
  const P4VehicleView vehicle=p4ReadVehicle();
  const bool tire=vehicle.tpms.lowMask&&vehicle.tpms.alert.enabled;
  static uint32_t tireToast=0;
  if(tire&&vehicle.tpms.lowGeneration!=tireToast&&vehicle.tpms.lowText[0]){
    char t[96];snprintf(t,sizeof(t),LV_SYMBOL_WARNING "  %s",vehicle.tpms.lowText);p4ShowToast(t);
  }
  tireToast=tire?vehicle.tpms.lowGeneration:0;
  const bool visible=count!=0||perf;
  p4AlertChipTire=!visible&&tire;
  p4Show(p4AlertNavBadge,visible); p4Show(p4AlertChip,visible||tire);
  if(p4AlertChipTire){
    p4SetText(p4AlertChipText,LV_SYMBOL_WARNING " LOW TIRE");
    p4Fill(p4AlertChip,p.bad); p4Tint(p4AlertChipText,p.screen);
  } else if(!count&&perf){
    // A boost / rail warning: amber chip naming it, no count of critical alerts.
    char label[48];snprintf(label,sizeof(label),LV_SYMBOL_WARNING "  %s",alerts.perf.chip);
    p4SetText(p4AlertChipText,label);p4SetText(p4AlertNavCount,"!");
    p4Fill(p4AlertNavBadge,p.warn); p4Fill(p4AlertChip,p.warn);
    p4Tint(p4AlertNavCount,p.screen); p4Tint(p4AlertChipText,p.screen);
  } else if(visible){
    char label[24];snprintf(label,sizeof(label),"%u",count);
    p4SetText(p4AlertNavCount,label);
    snprintf(label,sizeof(label),LV_SYMBOL_WARNING "  %u ALERT%s",count,count==1?"":"S");
    p4SetText(p4AlertChipText,label);
    const uint32_t fill=critical?p.bad:p.warn;
    p4Fill(p4AlertNavBadge,fill); p4Fill(p4AlertChip,fill);
    p4Tint(p4AlertNavCount,p.screen); p4Tint(p4AlertChipText,p.screen);
  }
}
static void p4StatusRefresh(const P4Snapshot &s,uint32_t now,const audible::View &sound) {
  const P4Palette &p=p4Pal();
  // A scheduled check of another module pauses engine readings for ~15 s.
  const bool visiting=s.connected&&s.module!=0;
  p4SetText(p4Status,!s.connected?"NO ECU LINK":!visiting?"ECU LINK":s.module==2?"CHECKING TCM":s.module==3?"CHECKING HVAC":"OTHER MODULE");
  p4Tint(p4Status,s.connected?p.text:p.muted);
  p4Fill(p4StatusDot,!s.connected?p.dim:visiting?p.warn:p.ok);
  const bool rpmLive=s.connected&&p4Current(s.metric[16],now);
  p4SetText(p4EngineState,visiting?"DATA PAUSED":p4Running?"ENGINE ON":rpmLive?"ENGINE OFF":"ENGINE --");
  p4Tint(p4EngineState,p4Running?p.ok:p.muted);
  char clock[40];
  if(s.connected&&p4SessionStarted){
    const unsigned long t=(now-p4SessionStarted)/1000u;
    snprintf(clock,sizeof(clock),"SESSION %02lu:%02lu:%02lu",t/3600ul,(t/60ul)%60ul,t%60ul);
  } else snprintf(clock,sizeof(clock),"NO SESSION");
  p4SetText(p4SessionClock,clock);
  p4Show(p4DriveLock,p4Driving());
  p4SetText(p4MuteText,sound.settings.customMute?LV_SYMBOL_MUTE:LV_SYMBOL_VOLUME_MAX);
  p4Tint(p4MuteText,sound.settings.customMute?p.warn:sound.settings.enabled?p.text:p.muted);
  p4SetText(p4NightText,p4Night?"DAY":"NIGHT");
  if(lv_obj_get_style_img_recolor(p4Logo,0).full!=lv_color_hex(p.text).full)lv_obj_set_style_img_recolor(p4Logo,lv_color_hex(p.text),0);
}
// ---------------------------------------------------------------------------
// Critical-alert takeover on the top layer: the one thing the driver must see.
static lv_obj_t *p4Takeover,*p4TakeoverTitle,*p4TakeoverValue,*p4TakeoverUnit,*p4TakeoverAction,*p4TakeoverLimit,*p4TakeoverStatus,*p4TakeoverAck;
static int p4TakeoverRow=-1;
static uint32_t p4TakeoverDismissed[3]{};
static bool p4TakeoverQueued(int i,const P4AlertRow &r) {
  return p4AlertQueuedIndex==i&&p4AlertQueuedGeneration==r.generation&&
    (uint32_t)(lv_tick_get()-p4AlertQueuedAt)<3000;
}
static int p4TakeoverWanted(const P4AlertsSnapshot &alerts) {
  for(int i=0;i<alerts.count&&i<3;i++){
    const P4AlertRow &r=alerts.rows[i];
    if(!r.active||r.acknowledged||!r.generation||p4TakeoverDismissed[i]==r.generation)continue;
    if(p4TakeoverQueued(i,r)&&!p4AlertQueueBusy)continue;
    return i;
  }
  return -1;
}
static void p4TakeoverRefresh(const P4AlertsSnapshot &alerts) {
  if(!p4Takeover)return;
  const int row=p4TakeoverWanted(alerts);
  p4TakeoverRow=row;
  p4Show(p4Takeover,row>=0);
  if(row<0)return;
  p4Fill(p4Takeover,p4Pal().alarm); p4Outline(p4Takeover,p4Pal().bad);
  const P4AlertRow &r=alerts.rows[row];
  p4SetText(p4TakeoverTitle,p4AlertTextOr(r.label,"Critical reading"));
  char value[24]="--",unit[12]="";
  if(r.hasSample&&std::isfinite(r.value)){
    const bool celsius=r.unit&&(!strcmp(r.unit,"C")||!strcmp(r.unit,"°C"));
    snprintf(value,sizeof(value),celsius?"%.0f":"%.1f",celsius?(double)r.value*1.8+32.0:(double)r.value);
    snprintf(unit,sizeof(unit),"%s",celsius?"F":p4AlertTextOr(r.unit,""));
  }
  p4SetText(p4TakeoverValue,value); p4SetText(p4TakeoverUnit,unit);
  p4SetText(p4TakeoverAction,p4AlertTextOr(r.action,"Stop safely and check the vehicle."));
  char limit[105];p4AlertLimit(r,limit,sizeof(limit));
  if(!p4AlertFresh(r))snprintf(limit+strlen(limit),sizeof(limit)-strlen(limit),"  /  last reading");
  p4SetText(p4TakeoverLimit,limit);
  p4SetText(p4TakeoverStatus,p4TakeoverQueued(row,r)&&p4AlertQueueBusy?"Scanner busy. Try again.":"");
}
static void p4TakeoverAckClicked(lv_event_t *) {
  const P4AlertsSnapshot alerts=p4ReadAlerts();
  const int row=p4TakeoverRow;
  if(row<0||row>=alerts.count)return;
  const P4AlertRow &r=alerts.rows[row];
  if(!r.active||r.acknowledged||!r.id||!r.generation)return;
  if(p4TakeoverQueued(row,r)&&!p4AlertQueueBusy)return;
  p4AlertQueuedIndex=(uint8_t)row;p4AlertQueuedGeneration=r.generation;p4AlertQueuedAt=lv_tick_get();
  p4AlertQueueBusy=!p4AlertQueueAck(r.id,r.generation);
  p4TakeoverRefresh(alerts);
}
static void p4TakeoverView(lv_event_t *) {
  const P4AlertsSnapshot alerts=p4ReadAlerts();
  if(p4TakeoverRow>=0&&p4TakeoverRow<alerts.count){
    p4TakeoverDismissed[p4TakeoverRow]=alerts.rows[p4TakeoverRow].generation;
    p4AlertSelected=p4TakeoverRow;
  }
  p4TakeoverRefresh(alerts);
  p4GoTo(P4_ALERTS);
}
static void p4BuildTakeover() {
  const P4Palette &p=p4Pal();
  p4Takeover=p4Card(lv_layer_top(),0,0,1024,600,&p4StyleScreen);
  lv_obj_set_style_border_width(p4Takeover,6,0);
  lv_obj_add_flag(p4Takeover,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t *head=p4Text(p4Takeover,LV_SYMBOL_WARNING "  CRITICAL",0,0,&lv_font_montserrat_28);
  lv_obj_set_style_text_color(head,lv_color_hex(p.bad),0); lv_obj_align(head,LV_ALIGN_TOP_MID,0,34);
  // Fixed alarm red for the heading and button in both palettes.
  p4TakeoverTitle=p4Text(p4Takeover,"",0,0,&lv_font_montserrat_36); lv_obj_align(p4TakeoverTitle,LV_ALIGN_TOP_MID,0,84);
  lv_obj_t *row=lv_obj_create(p4Takeover); lv_obj_remove_style_all(row);
  lv_obj_set_size(row,LV_SIZE_CONTENT,LV_SIZE_CONTENT); lv_obj_align(row,LV_ALIGN_TOP_MID,0,146);
  lv_obj_clear_flag(row,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(row,LV_FLEX_FLOW_ROW); lv_obj_set_flex_align(row,LV_FLEX_ALIGN_START,LV_FLEX_ALIGN_END,LV_FLEX_ALIGN_END);
  lv_obj_set_style_pad_column(row,12,0);
  p4TakeoverValue=p4Text(row,"--",0,0,&p4_font_dash_72);
  p4TakeoverUnit=p4Text(row,"",0,0,&lv_font_montserrat_36); lv_obj_set_style_pad_bottom(p4TakeoverUnit,6,0);
  p4TakeoverLimit=p4Text(p4Takeover,"",0,0,&lv_font_montserrat_20,&p4StyleMuted); lv_obj_align(p4TakeoverLimit,LV_ALIGN_TOP_MID,0,222);
  p4TakeoverAction=p4Text(p4Takeover,"",0,0,&lv_font_montserrat_28);
  lv_obj_set_width(p4TakeoverAction,900); lv_obj_set_style_text_align(p4TakeoverAction,LV_TEXT_ALIGN_CENTER,0);
  lv_obj_align(p4TakeoverAction,LV_ALIGN_TOP_MID,0,272);
  p4TakeoverStatus=p4Text(p4Takeover,"",0,0,&lv_font_montserrat_20); lv_obj_align(p4TakeoverStatus,LV_ALIGN_TOP_MID,0,404);
  p4TakeoverAck=p4Button(p4Takeover,"ACKNOWLEDGE",96,446,420,104,p4TakeoverAckClicked,nullptr,&lv_font_montserrat_28);
  lv_obj_set_style_bg_color(p4TakeoverAck,lv_color_hex(0x7b3439),0);
  p4Button(p4Takeover,"VIEW ALERTS",536,446,392,104,p4TakeoverView,nullptr,&lv_font_montserrat_28);
  lv_obj_add_flag(p4Takeover,LV_OBJ_FLAG_HIDDEN);
}
#include "p4_vehicle_pages.h"
// ---------------------------------------------------------------------------
// Sensors page. Targets puts each reading beside the ECU's target for it;
// the last tab is the overhead wheel-speed view.
struct P4TargetPair { int actual,target; float low,high; const char *name; };
// Idle speed uses the idle-target channel, which only means something while stopped.
static constexpr P4TargetPair P4_TARGET_PAIRS[4]={
  {4,7,0,45,"Boost"},{3,6,0,23000,"Fuel rail pressure"},
  {P4_MAF,P4_MAF_TARGET,0,600,"Air mass"},{16,P4_IDLE_TARGET,500,1500,"Idle speed"},
};
struct P4PairCard { lv_obj_t *card,*actual,*actualUnit,*target,*targetUnit,*targetLabel,*delta,*bar,*marker,*status; };
static P4PairCard p4Pairs[4];
static lv_obj_t *p4TargetPanel;
static void p4PairTap(lv_event_t *event){
  if(p4Page!=P4_SENSORS||p4Swiping())return;
  p4ChartDetailOpen(P4_TARGET_PAIRS[(uintptr_t)lv_event_get_user_data(event)].actual);
}
static void p4BuildTargets(lv_obj_t *page) {
  p4TargetPanel=lv_obj_create(page); lv_obj_remove_style_all(p4TargetPanel);
  lv_obj_set_pos(p4TargetPanel,0,64); lv_obj_set_size(p4TargetPanel,992,384);
  lv_obj_clear_flag(p4TargetPanel,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
  for(int k=0;k<4;k++){
    P4PairCard &c=p4Pairs[k];
    c.card=p4Card(p4TargetPanel,(k%2)*502,(k/2)*198,490,186);
    lv_obj_add_flag(c.card,LV_OBJ_FLAG_CLICKABLE); p4PressFeedback(c.card);
    lv_obj_add_event_cb(c.card,p4PairTap,LV_EVENT_SHORT_CLICKED,(void*)(uintptr_t)k);
    p4Text(c.card,P4_TARGET_PAIRS[k].name,16,10,&lv_font_montserrat_20,&p4StyleMuted);
    c.delta=p4Text(c.card,"",0,0,&lv_font_montserrat_28); lv_obj_align(c.delta,LV_ALIGN_TOP_RIGHT,-16,6);
    p4Text(c.card,"ACTUAL",16,44,&lv_font_montserrat_14,&p4StyleMuted);
    c.targetLabel=p4Text(c.card,"TARGET",256,44,&lv_font_montserrat_14);
    P4Tile row{};
    p4ValueRow(c.card,16,62,&p4_font_dash_44,row); c.actual=row.value; c.actualUnit=row.unit;
    p4ValueRow(c.card,256,62,&p4_font_dash_44,row); c.target=row.value; c.targetUnit=row.unit;
    c.bar=lv_bar_create(c.card); lv_obj_set_pos(c.bar,16,128); lv_obj_set_size(c.bar,456,14);
    lv_obj_clear_flag(c.bar,LV_OBJ_FLAG_CLICKABLE); lv_bar_set_range(c.bar,0,1000);
    lv_obj_set_style_bg_opa(c.bar,LV_OPA_COVER,LV_PART_MAIN);
    lv_obj_set_style_radius(c.bar,4,LV_PART_MAIN); lv_obj_set_style_radius(c.bar,4,LV_PART_INDICATOR);
    c.marker=p4Card(c.card,16,116,6,38); lv_obj_set_style_radius(c.marker,3,0); lv_obj_set_style_border_width(c.marker,0,0);
    c.status=p4Text(c.card,"",16,158,&lv_font_montserrat_14,&p4StyleMuted);
  }
}
static int16_t p4PairPos(const P4TargetPair &q,float v) {
  if(!isfinite(v))return 0;
  float f=(v-q.low)/(q.high-q.low); if(f<0)f=0; if(f>1)f=1;
  return int16_t(f*1000.0f+0.5f);
}
static void p4TargetsRefresh(const P4Snapshot &s,uint32_t now) {
  const P4Palette &p=p4Pal();
  const P4Metric &speed=s.metric[17];
  const bool stopped=speed.valid&&uint32_t(now-speed.updated)<10000&&speed.value<2.0f;
  for(int k=0;k<4;k++){
    const P4TargetPair &q=P4_TARGET_PAIRS[k];
    P4PairCard &c=p4Pairs[k];
    const int i=q.actual;
    const P4Reading r=p4Resolve(s,i,now);
    const bool live=r.state==P4Read::Live;
    const bool idle=q.target==P4_IDLE_TARGET;
    const bool targetLive=s.connected&&p4Current(s.metric[q.target],now)&&(!idle||stopped);
    const float target=targetLive?p4American(q.target,s.metric[q.target].value):NAN;
    char value[24]="--",goal[24]="--",gap[32]="",status[80]="";
    if(isfinite(r.shown))p4Number(i,r.shown,value,sizeof(value));
    if(targetLive)p4Number(i,target,goal,sizeof(goal));
    p4SetText(c.actual,value);p4SetText(c.actualUnit,p4Units[i]);
    p4SetText(c.target,goal);p4SetText(c.targetUnit,p4Units[i]);
    p4Tint(c.actual,live?p.text:p.dim);
    const uint32_t violet=p4TargetColor();
    p4Tint(c.target,targetLive?violet:p.dim);p4Tint(c.targetLabel,violet);p4Tint(c.targetUnit,targetLive?violet:p.dim);
    const float tol=p4TargetTolerance(i);
    bool off=false;
    if(live&&targetLive){
      const float d=r.shown-target;off=fabsf(d)>tol;
      p4Delta(i,d,gap,sizeof(gap));
      char band[24];p4Format(i,tol,band,sizeof(band));
      char size[24];p4Format(i,fabsf(d),size,sizeof(size));
      if(!off)snprintf(status,sizeof(status),"On target (within %s)",band);
      else snprintf(status,sizeof(status),"%s %s target",size,d<0?"below":"above");
    } else if(r.state==P4Read::Offline)snprintf(status,sizeof(status),"No ECU link");
    else if(r.state==P4Read::Waiting)snprintf(status,sizeof(status),"Waiting for data");
    else if(r.state==P4Read::Stale){char age[16];p4Age(r.age,age,sizeof(age));snprintf(status,sizeof(status),"No fresh reading for %s",age);}
    else if(r.state==P4Read::Missing)snprintf(status,sizeof(status),"Not reported by ECU");
    else if(idle&&!stopped)snprintf(status,sizeof(status),"Idle target is shown while stopped");
    else snprintf(status,sizeof(status),"Target not reported by ECU");
    p4SetText(c.delta,gap);
    if(*gap)p4Tint(c.delta,off?p.warn:p.ok);
    p4SetText(c.status,status);
    p4Tint(c.status,off?p.warn:p.muted);
    p4Outline(c.card,off?p.warn:p.border);
    lv_bar_set_value(c.bar,p4PairPos(q,r.shown),LV_ANIM_OFF);
    const lv_color_t track=lv_color_hex(p.border),fill=lv_color_hex(live?p.accent:p.dim);
    if(lv_obj_get_style_bg_color(c.bar,LV_PART_MAIN).full!=track.full)lv_obj_set_style_bg_color(c.bar,track,LV_PART_MAIN);
    if(lv_obj_get_style_bg_color(c.bar,LV_PART_INDICATOR).full!=fill.full)lv_obj_set_style_bg_color(c.bar,fill,LV_PART_INDICATOR);
    p4Show(c.marker,targetLive);
    if(targetLive){
      const lv_coord_t x=lv_coord_t(13+p4PairPos(q,target)*456/1000);
      if(lv_obj_get_style_x(c.marker,0)!=x)lv_obj_set_x(c.marker,x);
      p4Fill(c.marker,violet);
    }
  }
}
static void p4SetSensorGroup(unsigned group) {
  if(group>=P4_SENSOR_TABS)return;
  p4SensorGroup=group;
  for(unsigned i=0;i<P4_SENSOR_TABS;i++)p4Check(p4SensorTabs[i],i==p4SensorGroup);
  for(int slot=0;slot<6;slot++)p4Show(p4Sensor[slot].card,P4_SENSOR_GROUP[group][slot]!=P4_NO_TILE);
  p4Show(p4WheelPanel,group==P4_WHEELS_TAB);
  p4Show(p4TargetPanel,group==P4_TARGETS_TAB);
  p4UpdateUi();
}
static void p4SensorTabClicked(lv_event_t *event){
  const auto next=(uintptr_t)lv_event_get_user_data(event);
  if(p4Page!=P4_SENSORS||next>=P4_SENSOR_TABS||p4Swiping())return;
  if(next!=p4SensorGroup)p4SetSensorGroup(next);
}
static void p4BuildSensors(lv_obj_t *page) {
  static const char *const groups[]={"Basics","Targets","Temps","Engine","Economy","Trans","Wheels"};
  static_assert(sizeof(groups)/sizeof(*groups)==P4_SENSOR_TABS,"Label every sensor tab");
  for(unsigned i=0;i<P4_SENSOR_TABS;i++){
    p4SensorTabs[i]=p4Button(page,groups[i],i*143,0,135,52,p4SensorTabClicked,(void*)(uintptr_t)i);
    p4Check(p4SensorTabs[i],i==p4SensorGroup);
  }
  for(int i=0;i<6;i++)p4BuildTile(p4Sensor[i],page,P4Kind::Sensor,(i%3)*335,64+(i/3)*198,322,186,-1);
  p4BuildWheels(page);
  p4BuildTargets(page);
  p4Show(p4TargetPanel,p4SensorGroup==P4_TARGETS_TAB);
}
// ---------------------------------------------------------------------------
// Trip page.
static void p4TripResetClicked(lv_event_t *) {
  const uint32_t now=millis();
  if(p4TripArmedUntil&&int32_t(p4TripArmedUntil-now)>0){
    p4Trip.reset(now);p4TripArmedUntil=0;p4TripSave(now);p4ShowToast("Trip reset");
  } else {p4TripArmedUntil=now+4000;if(!p4TripArmedUntil)p4TripArmedUntil=1;}
  p4UpdateUi();
}
static void p4BuildTrip(lv_obj_t *page) {
  lv_obj_t *left=p4Card(page,0,0,484,448);
  p4Text(left,"TRIP",20,16,&lv_font_montserrat_20,&p4StyleMuted);
  // Fuel economy first, then distance and time. Index order is kept stable.
  static const char *const names[6]={"DISTANCE  mi","MOVING TIME","AVERAGE MOVING  mph","SINCE RESET  h:mm","INSTANT  mpg","TRIP AVERAGE  mpg"};
  static const uint8_t cell[6]={2,3,4,5,0,1};
  for(int i=0;i<6;i++){
    const int x=20+(cell[i]%2)*232,y=50+(cell[i]/2)*100;
    p4Text(left,names[i],x,y,&lv_font_montserrat_14,&p4StyleMuted);
    p4TripValue[i]=p4Text(left,"--",x,y+20,&p4_font_dash_44);
  }
  for(int i=0;i<2;i++)p4TripFuelNote[i]=p4Text(left,"",20+i*232,124,&lv_font_montserrat_14,&p4StyleMuted);
  p4TripFill=p4Button(left,LV_SYMBOL_CHARGE "  Fill-up",20,352,214,76,p4FillOpen);
  p4TripReset=p4Button(left,"Reset trip",250,352,214,76,p4TripResetClicked);
  lv_obj_t *right=p4Card(page,496,0,496,448);
  p4Text(right,"TRIP PEAKS",20,16,&lv_font_montserrat_20,&p4StyleMuted);
  for(int i=0;i<9;i++){
    const int metric=p4TripPeakMetric[i];
    char name[40];snprintf(name,sizeof(name),metric==2?"%s low / high":"%s max",p4Names[metric]);
    p4Text(right,name,20,52+i*38,&lv_font_montserrat_20,&p4StyleMuted);
    p4TripPeak[i]=p4Text(right,"--",0,0,&lv_font_montserrat_20);
    lv_obj_align(p4TripPeak[i],LV_ALIGN_TOP_RIGHT,-20,52+i*38);
  }
  p4TripCalNote=p4Text(right,"",20,392,&lv_font_montserrat_14,&p4StyleMuted);
}
static void p4TripRefresh(uint32_t now) {
  char text[40];
  snprintf(text,sizeof(text),"%.1f",p4Trip.miles());p4SetText(p4TripValue[0],text);
  const unsigned long moving=p4Trip.movingMs/1000u,since=(now-p4Trip.startedAt)/1000u;
  snprintf(text,sizeof(text),"%lu:%02lu:%02lu",moving/3600ul,(moving/60ul)%60ul,moving%60ul);p4SetText(p4TripValue[1],text);
  const double avg=p4Trip.averageMph();
  if(isfinite(avg))snprintf(text,sizeof(text),"%.0f",avg);else snprintf(text,sizeof(text),"--");
  p4SetText(p4TripValue[2],text);
  snprintf(text,sizeof(text),"%lu:%02lu",since/3600ul,(since/60ul)%60ul);p4SetText(p4TripValue[3],text);
  // Instant: MPG while moving; fuel per hour while stopped.
  const fuel_economy::Instant fuel=p4Trip.instant(now);
  const double gph=fuel.litersPerHour/fuel_economy::litersPerUsGallon;
  char note[48]="";
  const bool cruising=fuel.mpg*gph*fuel_economy::kmPerMile>=P4Trip::MovingKmh;  // speed of the same sample
  if(fuel.state==fuel_economy::InstantState::Estimated&&cruising){
    if(fuel.mpg>=99.5)snprintf(text,sizeof(text),"99+");else snprintf(text,sizeof(text),"%.1f",fuel.mpg);
    snprintf(note,sizeof(note),"%.2f gal/h",gph);
  } else if(fuel.state==fuel_economy::InstantState::Estimated){snprintf(text,sizeof(text),"IDLE");snprintf(note,sizeof(note),"%.2f gal/h stopped",gph);}
  else if(fuel.state==fuel_economy::InstantState::NoFuel){snprintf(text,sizeof(text),"99+");snprintf(note,sizeof(note),"Coasting, no fuel");}
  else if(fuel.state==fuel_economy::InstantState::EngineOff){snprintf(text,sizeof(text),"--");snprintf(note,sizeof(note),"Engine off");}
  else {snprintf(text,sizeof(text),"--");snprintf(note,sizeof(note),"Waiting for fuel data");}
  p4SetText(p4TripValue[4],text);p4SetText(p4TripFuelNote[0],note);
  double mpg;
  if(p4Trip.economy.averageMpg(mpg))snprintf(text,sizeof(text),"%.1f",mpg);else snprintf(text,sizeof(text),"--");
  p4SetText(p4TripValue[5],text);
  snprintf(note,sizeof(note),"%.2f gal used",p4Trip.gallons());p4SetText(p4TripFuelNote[1],note);
  for(int i=0;i<9;i++){
    const int m=p4TripPeakMetric[i];
    if(!p4Trip.seen[m])snprintf(text,sizeof(text),"--");
    else if(m==2){char lo[16],hi[16];p4Number(m,p4Trip.low[m],lo,sizeof(lo));p4Number(m,p4Trip.high[m],hi,sizeof(hi));snprintf(text,sizeof(text),"%s / %s %s",lo,hi,p4Units[m]);}
    else p4Format(m,p4Trip.high[m],text,sizeof(text));
    p4SetText(p4TripPeak[i],text);
  }
  const bool armed=p4TripArmedUntil&&int32_t(p4TripArmedUntil-now)>0;
  if(!armed)p4TripArmedUntil=0;
  p4SetText(lv_obj_get_child(p4TripReset,0),armed?"Tap again":"Reset trip");
  p4Enable(p4TripFill,!p4Driving());
  char cal[120];
  if(p4Tank.fills)snprintf(cal,sizeof(cal),"MPG is from the ECU's injected fuel, calibrated\nfrom %u fill-up%s (x %.3f).",unsigned(p4Tank.fills),p4Tank.fills==1?"":"s",double(p4Tank.factor));
  else if(p4Tank.baseline)snprintf(cal,sizeof(cal),"MPG is from the ECU's injected fuel. Enter your\nnext full fill-up to calibrate it.");
  else snprintf(cal,sizeof(cal),"MPG is from the ECU's injected fuel. Enter fill-ups\n(tank filled to full) to calibrate it.");
  p4SetText(p4TripCalNote,cal);
  p4FillRefresh();
}
// ---------------------------------------------------------------------------
// More page: display, sound and the tools that are locked while moving.
static void p4ApplyBrightness() { p4SetBacklight(p4Night?p4NightBright:p4DayBright); }
static void p4SaveDisplay() {
  Preferences pref;
  if(pref.begin("p4dashboard",false)){pref.putUChar("bright",p4DayBright);pref.putUChar("nbright",p4NightBright);pref.putBool("night",p4Night);pref.end();}
}
static void p4BrightStep(lv_event_t *event) {
  const int step=(int)(intptr_t)lv_event_get_user_data(event);
  uint8_t &level=p4Night?p4NightBright:p4DayBright;
  int next=int(level)+step; if(next<30)next=30; if(next>100)next=100;
  if(next==level)return;
  level=(uint8_t)next; p4ApplyBrightness(); p4SaveDisplay(); p4UpdateUi();
}
static void p4SetNight(bool night) {
  if(night==p4Night)return;
  p4Night=night; p4ApplyPalette(); p4ApplyBrightness(); p4SaveDisplay(); p4UpdateUi();
}
static void p4ToggleNight(lv_event_t *) { p4SetNight(!p4Night); }
static void p4SoundQuick(bool mute,int volumeStep) {
  const audible::View v=audibleRead();
  audible::Request r; r.command=audible::Command::Save; r.settings=v.settings; r.revision=v.revision;
  if(volumeStep){
    int next=int(v.settings.volume)+volumeStep; if(next<0)next=0; if(next>audible::MaxVolume)next=audible::MaxVolume;
    if(next==v.settings.volume)return;
    r.settings.volume=(uint8_t)next;
  } else if(mute) r.settings.customMute=!v.settings.customMute;
  if(!audibleEnqueue(r)){p4ShowToast("Sound controls busy. Try again.");return;}
  if(mute)p4ShowToast(r.settings.customMute?"Custom alert sounds muted. Critical siren stays on.":"Custom alert sounds on");
}
static void p4ToggleMute(lv_event_t *) { p4SoundQuick(true,0); }
static void p4VolumeStep(lv_event_t *event) { p4SoundQuick(false,(int)(intptr_t)lv_event_get_user_data(event)); }
// Sound settings stay usable while moving; the screen locks rule editing itself.
static void p4SoundRulesClicked(lv_event_t *event) { p4SoundOpen(event); }
static void p4LayoutResetClicked(lv_event_t *) {
  const uint32_t now=millis();
  if(p4Driving())return;
  if(p4LayoutArmedUntil&&int32_t(p4LayoutArmedUntil-now)>0){
    memcpy(p4Choice,P4_DEFAULT_DRIVE,sizeof(p4Choice));p4SaveLayout();p4LayoutArmedUntil=0;p4ShowToast("Drive layout reset");
  } else {p4LayoutArmedUntil=now+4000;if(!p4LayoutArmedUntil)p4LayoutArmedUntil=1;}
  p4UpdateUi();
}
static lv_obj_t *p4Stepper(lv_obj_t *parent,int y,const char *title,lv_event_cb_t cb,int step,lv_obj_t *&caption) {
  caption=p4Text(parent,title,20,y,&lv_font_montserrat_20,&p4StyleMuted);
  p4Button(parent,LV_SYMBOL_MINUS,20,y+30,96,64,cb,(void*)(intptr_t)-step);
  lv_obj_t *value=p4Text(parent,"--",0,0,&p4_font_dash_44); lv_obj_align(value,LV_ALIGN_TOP_MID,0,y+42);
  p4Button(parent,LV_SYMBOL_PLUS,366,y+30,96,64,cb,(void*)(intptr_t)step);
  return value;
}
static void p4BuildMore(lv_obj_t *page) {
  lv_obj_t *left=p4Card(page,0,0,484,448);
  p4Text(left,"DISPLAY AND SOUND",20,16,&lv_font_montserrat_20,&p4StyleMuted);
  p4BrightValue=p4Stepper(left,56,"Brightness",p4BrightStep,10,p4BrightLabel);
  p4NightMode=p4Button(left,"Night mode",20,170,444,64,p4ToggleNight);
  lv_obj_t *volumeCaption;
  p4VolumeValue=p4Stepper(left,252,"Alert volume",p4VolumeStep,10,volumeCaption);
  p4Text(left,"Mute custom sounds from the speaker button above.",20,384,&lv_font_montserrat_14,&p4StyleMuted);
  lv_obj_t *right=p4Card(page,496,0,496,448);
  p4Text(right,"TOOLS",20,16,&lv_font_montserrat_20,&p4StyleMuted);
  p4SoundRules=p4Button(right,LV_SYMBOL_BELL "  Alerts and sound",20,48,456,44,p4SoundRulesClicked);
  p4CsvButton=p4Button(right,LV_SYMBOL_DOWNLOAD "  Export session CSV",20,95,456,44,p4CsvOpen);
  p4SavedOpen=p4Button(right,LV_SYMBOL_SD_CARD "  Saved history",20,142,456,44,p4MakeSavedPage);
  p4DriveLogsButton=p4Button(right,LV_SYMBOL_SD_CARD "  Drive logs",20,189,456,44,p4DriveLogsOpen);
  p4Button(right,LV_SYMBOL_OK "  Last start-up check",20,236,456,44,p4StartupOpenLatest);
  p4WifiButton=p4Button(right,LV_SYMBOL_WIFI "  Wi-Fi network",20,283,456,44,p4WifiOpen);
  p4UpdateButton=p4Button(right,LV_SYMBOL_DOWNLOAD "  Software update",20,330,456,44,p4UpdateOpen);
  p4LayoutReset=p4Button(right,LV_SYMBOL_REFRESH "  Reset Drive layout",20,377,456,44,p4LayoutResetClicked);
  p4Text(right,"Long-press a Drive tile to change it.",20,426,&lv_font_montserrat_14,&p4StyleMuted);
  p4ToolLock=p4Text(right,"Locked while moving",0,0,&lv_font_montserrat_20);
  lv_obj_align(p4ToolLock,LV_ALIGN_TOP_RIGHT,-20,16); lv_obj_add_flag(p4ToolLock,LV_OBJ_FLAG_HIDDEN);
}
static void p4MoreRefresh(const audible::View &sound,uint32_t now) {
  char text[24];
  snprintf(text,sizeof(text),"%u%%",unsigned(p4Night?p4NightBright:p4DayBright)); p4SetText(p4BrightValue,text);
  p4SetText(p4BrightLabel,p4Night?"Brightness (night)":"Brightness (day)");
  p4SetText(lv_obj_get_child(p4NightMode,0),p4Night?"Night mode: ON":"Night mode: OFF");
  p4Check(p4NightMode,p4Night);
  snprintf(text,sizeof(text),"%u%%",unsigned(sound.settings.volume)); p4SetText(p4VolumeValue,text);
  const bool locked=p4Driving();
  p4Show(p4ToolLock,locked); p4Tint(p4ToolLock,p4Pal().warn);
  p4Enable(p4LayoutReset,!locked); p4Enable(p4WifiButton,!locked); p4Enable(p4DriveLogsButton,!locked);
  {
    selfupdate::View u; selfUpdateRead(u);
    p4SetText(lv_obj_get_child(p4UpdateButton,0),u.state==selfupdate::State::Available?LV_SYMBOL_DOWNLOAD "  Software update: new version":LV_SYMBOL_DOWNLOAD "  Software update");
    p4Tint(lv_obj_get_child(p4UpdateButton,0),u.state==selfupdate::State::Available?p4Pal().ok:p4Pal().text);
  }
  const bool armed=!locked&&p4LayoutArmedUntil&&int32_t(p4LayoutArmedUntil-now)>0;
  if(!armed)p4LayoutArmedUntil=0;
  p4SetText(lv_obj_get_child(p4LayoutReset,0),armed?"Tap again to reset layout":LV_SYMBOL_REFRESH "  Reset Drive layout");
}
// ---------------------------------------------------------------------------
// Navigation.
static bool p4ModalOpen() {
  return p4Picker||p4ChartOverlay||p4SoundOverlay||p4SavedPage||p4WifiOverlay||p4UpdOverlay||p4TpmsOverlay||p4DriveLogsPage||p4GuidePage||
    (p4CsvPage&&!lv_obj_has_flag(p4CsvPage,LV_OBJ_FLAG_HIDDEN))||(p4Takeover&&!lv_obj_has_flag(p4Takeover,LV_OBJ_FLAG_HIDDEN))||p4StartupOpen();
}
static void p4ChromeRefresh() {
  for(int i=0;i<P4_PAGES;i++){p4Show(p4Pages[i],i==p4Page);p4Check(p4Nav[i],i==p4Page);}
  p4SetText(p4Footer,p4TestReadGuide(operatorGuide(p4TestSelected))?"Read only. No outputs are activated.":"Finish setup, then tap Start Test.");
  const bool lock=p4Driving()&&!operatorDisplayRead().pending;
  if(lock&&p4TestPicker&&lv_dropdown_is_open(p4TestPicker))lv_dropdown_close(p4TestPicker);
  p4Show(p4TestLock,lock);
}
static void p4GoTo(int page) {
  if(page<0||page>=P4_PAGES)return;
  if(p4Page==P4_TESTS&&page!=P4_TESTS)p4TestLeave();
  p4Page=page;
  if(page==P4_TESTS)p4TestRefresh();
  if(page==P4_ALERTS){p4AlertsRefresh(p4ReadAlerts());p4AudibleRefresh();}
  if(page==P4_FAULTS)p4FaultsRefresh(true);
  p4UpdateUi(); p4LastUi=millis();
}
static void p4ChangePage(lv_event_t *event) {
  if(p4Swiping())return;
  p4GoTo((int)(intptr_t)lv_event_get_user_data(event));
}
static void p4AlertChipClicked(lv_event_t *) { if(p4Swiping())return; if(p4AlertChipTire)p4TpmsOpen(nullptr); else p4GoTo(P4_ALERTS); }
static void p4Gesture(lv_event_t *) {
  lv_indev_t *indev=lv_indev_get_act(); if(!indev)return;
  const lv_dir_t dir=lv_indev_get_gesture_dir(indev);
  if((dir!=LV_DIR_LEFT&&dir!=LV_DIR_RIGHT)||p4Page==P4_TESTS||p4ModalOpen())return;
  // One page per swipe even if the press is re-targeted mid-drag.
  static uint32_t last=0;
  const uint32_t at=lv_tick_get();
  if(last&&at-last<400)return;
  last=at;if(!last)last=1;
  const int step=dir==LV_DIR_LEFT?1:-1;
  if(p4Page==P4_SENSORS){
    const int group=int(p4SensorGroup)+step;
    if(group>=0&&group<int(P4_SENSOR_TABS)){p4SetSensorGroup(group);return;}
  }
  constexpr int count=sizeof(p4SwipeOrder)/sizeof(*p4SwipeOrder);
  for(int i=0;i<count;i++)if(p4SwipeOrder[i]==p4Page){
    const int next=i+step;
    if(next>=0&&next<count)p4GoTo(p4SwipeOrder[next]);
    return;
  }
}
// ---------------------------------------------------------------------------
static void p4UpdateUi() {
  if(p4Page==P4_TESTS)p4TestRefresh();
  const P4AlertsSnapshot alerts=p4ReadAlerts();
  const audible::View sound=audibleRead();
  p4SavedAlerts(alerts);
  if(p4Page==P4_ALERTS){p4AlertsRefresh(alerts);p4AudibleRefresh();}
  const P4Snapshot s=p4ReadSnapshot();
  const uint32_t now=millis();
  p4Capture(s,now);p4Observe(s,now);p4CsvRefresh();p4SavedAvailability();p4ChartDetailRefresh();
  p4StatusRefresh(s,now,sound);
  if(p4Page==P4_DRIVE)for(int slot=0;slot<P4_DRIVE_SLOTS;slot++)p4TileRefresh(p4Drive[slot],p4Choice[slot],s,now);
  else if(p4Page==P4_SENSORS&&p4SensorGroup==P4_WHEELS_TAB)p4WheelsRefresh();
  else if(p4Page==P4_SENSORS&&p4SensorGroup==P4_TARGETS_TAB)p4TargetsRefresh(s,now);
  else if(p4Page==P4_SENSORS)for(int slot=0;slot<6;slot++){
    const uint8_t metric=P4_SENSOR_GROUP[p4SensorGroup][slot];
    if(metric!=P4_NO_TILE)p4TileRefresh(p4Sensor[slot],metric,s,now);
  }
  else if(p4Page==P4_TRIP)p4TripRefresh(now);
  else if(p4Page==P4_MORE)p4MoreRefresh(sound,now);
  else if(p4Page==P4_FAULTS)p4FaultsRefresh();
  p4GuideRefresh();
  // A new fault code (one the scanner has not been told about yet): a toast on any page.
  {
    const P4FaultsSnapshot f=p4ReadFaults();
    static unsigned unreadShown=0;static bool first=true;
    unsigned unread=0;const P4FaultCode *latest=nullptr;
    for(const auto &m:f.module)for(uint8_t k=0;k<m.count;k++)if(m.codes[k].unread){unread++;latest=&m.codes[k];}
    if(!first&&unread>unreadShown&&latest){char code[8],t[48];fault_ref::codeText(latest->raw,code);snprintf(t,sizeof(t),LV_SYMBOL_WARNING "  New fault code %s",code);p4ShowToast(t);}
    unreadShown=unread;first=false;
  }
  p4ChromeRefresh();
  p4AlertNavRefresh(alerts,sound);
  static bool perfShown=false;
  if(alerts.perf.active&&!perfShown&&alerts.perf.label){char t[64];snprintf(t,sizeof(t),LV_SYMBOL_WARNING "  %s",alerts.perf.label);p4ShowToast(t);}
  perfShown=alerts.perf.active;
  p4TakeoverRefresh(alerts);
  p4StartupRefresh();
  p4WifiRefresh();p4UpdateTick();p4TpmsRefresh();p4DriveLogsRefresh();
  if(p4ToastUntil&&int32_t(now-p4ToastUntil)>=0){p4ToastUntil=0;p4Show(p4Toast,false);}
}
static void p4BuildChrome(lv_obj_t *screen) {
  lv_obj_t *bar=p4Card(screen,0,0,1024,56); lv_obj_add_flag(bar,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_radius(bar,0,0); lv_obj_set_style_border_side(bar,LV_BORDER_SIDE_BOTTOM,0);
  // AntLink van mark (p4_boot_logo.h), tinted with the text color so it
  // follows night mode.
  static const lv_img_dsc_t logo={{LV_IMG_CF_ALPHA_8BIT,0,0,P4_LOGO_MARK_W,P4_LOGO_MARK_H},uint32_t(P4_LOGO_MARK_W)*P4_LOGO_MARK_H,P4_LOGO_MARK_ALPHA};
  p4Logo=lv_img_create(bar); lv_img_set_src(p4Logo,&logo); lv_obj_set_pos(p4Logo,14,(56-P4_LOGO_MARK_H)/2);
  lv_obj_set_style_img_recolor(p4Logo,lv_color_hex(p4Pal().text),0); lv_obj_set_style_img_recolor_opa(p4Logo,LV_OPA_COVER,0);
  const int x=14+P4_LOGO_MARK_W+16;
  p4StatusDot=p4Card(bar,x,21,14,14); lv_obj_set_style_radius(p4StatusDot,LV_RADIUS_CIRCLE,0); lv_obj_set_style_border_width(p4StatusDot,0,0);
  p4Status=p4Text(bar,"NO ECU LINK",x+22,16,&lv_font_montserrat_20);
  p4EngineState=p4Text(bar,"ENGINE --",x+208,16,&lv_font_montserrat_20,&p4StyleMuted);
  p4SessionClock=p4Text(bar,"NO SESSION",x+368,16,&lv_font_montserrat_20,&p4StyleMuted);
  p4AlertChip=p4Card(bar,650,8,148,40); lv_obj_set_style_border_width(p4AlertChip,0,0);
  lv_obj_add_flag(p4AlertChip,LV_OBJ_FLAG_CLICKABLE); p4PressFeedback(p4AlertChip);
  lv_obj_add_event_cb(p4AlertChip,p4AlertChipClicked,LV_EVENT_CLICKED,nullptr);
  p4AlertChipText=p4Text(p4AlertChip,"",0,0,&lv_font_montserrat_20); lv_obj_center(p4AlertChipText);
  lv_obj_add_flag(p4AlertChip,LV_OBJ_FLAG_HIDDEN);
  p4DriveLock=p4Card(bar,804,8,78,40,&p4StyleRaised);
  lv_obj_center(p4Text(p4DriveLock,"DRIVING",0,0,&lv_font_montserrat_14)); lv_obj_add_flag(p4DriveLock,LV_OBJ_FLAG_HIDDEN);
  p4MuteButton=p4Button(bar,LV_SYMBOL_VOLUME_MAX,888,8,56,40,p4ToggleMute); p4MuteText=lv_obj_get_child(p4MuteButton,0);
  p4NightButton=p4Button(bar,"NIGHT",952,8,62,40,p4ToggleNight,nullptr,&lv_font_montserrat_14); p4NightText=lv_obj_get_child(p4NightButton,0);
  static const char *const labels[P4_PAGES]={LV_SYMBOL_HOME " DRIVE",LV_SYMBOL_LIST " SENSORS",LV_SYMBOL_SETTINGS " TESTS",
    LV_SYMBOL_WARNING " ALERTS",LV_SYMBOL_GPS " TRIP",LV_SYMBOL_BARS " MORE",LV_SYMBOL_FILE " FAULTS"};
  for(int pos=0;pos<P4_PAGES;pos++){
    const int page=p4NavOrder[pos];
    p4Nav[page]=p4Button(screen,labels[page],16+pos*142,524,134,68,p4ChangePage,(void *)(intptr_t)page,&lv_font_montserrat_20);
  }
  p4AlertNavBadge=p4Card(p4Nav[P4_ALERTS],100,4,30,30);
  lv_obj_set_style_radius(p4AlertNavBadge,LV_RADIUS_CIRCLE,0); lv_obj_set_style_border_width(p4AlertNavBadge,0,0);
  p4AlertNavCount=p4Text(p4AlertNavBadge,"",0,0,&lv_font_montserrat_14); lv_obj_center(p4AlertNavCount);
  lv_obj_add_flag(p4AlertNavBadge,LV_OBJ_FLAG_HIDDEN);
  p4Toast=p4Card(lv_layer_top(),212,452,600,56,&p4StyleRaised);
  lv_obj_set_style_border_width(p4Toast,2,0); lv_obj_center(p4Text(p4Toast,"",0,0,&lv_font_montserrat_20));
  lv_obj_add_flag(p4Toast,LV_OBJ_FLAG_HIDDEN);
}
static bool p4DashboardBegin() {
  p4UiReady=false;p4UiStage=1;
  if(!p4BeginBus()) { p4UiStage=-1;Serial.println("LT7381 8080 bus initialization failed"); return false; }
  if(!t1n_lvgl_pool_alloc(LV_MEM_SIZE)) { p4UiStage=-2;Serial.println("Dashboard memory unavailable; scanner remains online"); return false; }
  p4UiStage=2;
  p4TraceBegin();  // PSRAM trend trace; charts say so when it is unavailable
  lv_init(); lv_disp_draw_buf_init(&p4DrawBuffer,p4Pixels,nullptr,1024*8);
  lv_disp_drv_init(&p4DisplayDriver); p4DisplayDriver.hor_res=1024; p4DisplayDriver.ver_res=600;
  p4DisplayDriver.flush_cb=p4Flush; p4DisplayDriver.monitor_cb=p4RefreshMonitor; p4DisplayDriver.draw_buf=&p4DrawBuffer; lv_disp_drv_register(&p4DisplayDriver);
  lv_indev_drv_init(&p4InputDriver); p4InputDriver.type=LV_INDEV_TYPE_POINTER; p4InputDriver.read_cb=p4TouchRead;
  p4InputDriver.long_press_time=700; lv_indev_drv_register(&p4InputDriver);
  Preferences pref;
  if(pref.begin("p4dashboard",true)) {
    if(pref.getBytesLength("drive")==sizeof(p4Choice)) pref.getBytes("drive",p4Choice,sizeof(p4Choice));
    p4DayBright=pref.getUChar("bright",100); p4NightBright=pref.getUChar("nbright",40); p4Night=pref.getBool("night",false);
    pref.end();
  }
  for(int i=0;i<P4_DRIVE_SLOTS;i++) if(p4Choice[i]>=P4_METRICS) p4Choice[i]=P4_DEFAULT_DRIVE[i];
  // Once: put Instant MPG on a saved Drive layout that has no MPG tile.
  if(pref.begin("p4dashboard",false)) {
    if(!pref.getBool("mpgTile",false)){
      bool has=false;for(int i=0;i<P4_DRIVE_SLOTS;i++)has|=p4Choice[i]==P4_MPG_NOW||p4Choice[i]==P4_MPG_TRIP;
      if(!has){p4Choice[P4_DRIVE_SLOTS-1]=P4_MPG_NOW;pref.putBytes("drive",p4Choice,sizeof(p4Choice));}
      pref.putBool("mpgTile",true);
    }
    // Once: show the gear (with ATF temperature) on the Drive page, in place of
    // battery when battery is in its default compact slot, else the first compact slot.
    if(!pref.getBool("gearTile",false)){
      bool has=false;for(int i=0;i<P4_DRIVE_SLOTS;i++)has|=p4Choice[i]==P4_GEAR;
      if(!has){p4Choice[4]=P4_GEAR;pref.putBytes("drive",p4Choice,sizeof(p4Choice));}
      pref.putBool("gearTile",true);
    }
    pref.end();
  }
  if(p4DayBright<30||p4DayBright>100)p4DayBright=100;
  if(p4NightBright<30||p4NightBright>100)p4NightBright=40;
  p4ApplyPalette(); p4ApplyBrightness();
  p4Trip.reset(millis());p4TripLoad(millis());
  for(int i=0;i<P4_METRICS;i++){p4PeakHigh[i]=-INFINITY;p4PeakLow[i]=INFINITY;}
  lv_obj_t *screen=lv_scr_act(); lv_obj_add_style(screen,&p4StyleScreen,0); lv_obj_clear_flag(screen,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(screen,p4Gesture,LV_EVENT_GESTURE,nullptr);
  // Pages take presses on their empty areas. Their press lock keeps a swipe on
  // one target after it changes the page, instead of re-targeting the new page.
  for(int i=0;i<P4_PAGES;i++){p4Pages[i]=p4Card(screen,16,64,992,448,&p4StyleScreen);lv_obj_add_flag(p4Pages[i],LV_OBJ_FLAG_HIDDEN|LV_OBJ_FLAG_CLICKABLE);}
  lv_obj_t *drive=p4Pages[P4_DRIVE];
  p4BuildTile(p4Drive[0],drive,P4Kind::Gauge,0,0,300,276,0);
  p4BuildTile(p4Drive[1],drive,P4Kind::Gauge,312,0,300,276,1);
  p4BuildTile(p4Drive[2],drive,P4Kind::Bar,624,0,368,132,2);
  p4BuildTile(p4Drive[3],drive,P4Kind::Bar,624,144,368,132,3);
  for(int i=0;i<4;i++)p4BuildTile(p4Drive[4+i],drive,P4Kind::Compact,i*250,288,242,160,4+i);
  p4BuildSensors(p4Pages[P4_SENSORS]);
  p4TestBuild(p4Pages[P4_TESTS]);
  p4Footer=p4Text(p4Pages[P4_TESTS],"",0,358,&lv_font_montserrat_14,&p4StyleMuted);
  p4TestLock=p4Card(p4Pages[P4_TESTS],0,0,992,448,&p4StyleScreen); lv_obj_add_flag(p4TestLock,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_HIDDEN);
  lv_obj_center(p4Text(p4TestLock,"Tests are locked while the vehicle is moving.",0,0,&lv_font_montserrat_28));
  p4AlertsBuild(p4Pages[P4_ALERTS],p4AlertQueueAck);
  p4AudibleBuild(p4Pages[P4_ALERTS]);
  p4BuildTrip(p4Pages[P4_TRIP]);
  p4BuildMore(p4Pages[P4_MORE]);
  p4FaultsBuild(p4Pages[P4_FAULTS]);
  p4BuildChrome(screen);
  p4BuildTakeover();
  p4BuildStartup();
  p4LastTick=millis(); p4UpdateUi();p4UiStage=3;p4UiReady=true;return true;
}
static void p4DashboardTick() {
  uint32_t now=millis(); lv_tick_inc(now-p4LastTick); p4LastTick=now;
  p4TraceTick(now);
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
