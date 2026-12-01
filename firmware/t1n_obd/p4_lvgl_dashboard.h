#pragma once
#include <lvgl.h>
#include <stdio.h>
#include <esp_lcd_io_i80.h>
#include <esp_lcd_panel_io.h>
#include <esp_heap_caps.h>
#include <freertos/semphr.h>

// The diagnostic loop publishes plain numeric values; LVGL owns all its objects
// on the display task and never opens ECU sessions or accesses browser history.
struct P4Metric { float value; uint32_t updated; bool valid; };
struct P4Snapshot { P4Metric coolant, oil, battery, rail, railTarget, boost, boostTarget, lowFuel; bool connected; };
static portMUX_TYPE p4SnapshotLock=portMUX_INITIALIZER_UNLOCKED;
static P4Snapshot p4Snapshot{};
static P4Metric p4Metric(const ValueState &v) { return {(float)v.value,v.updatedMs,v.valid}; }
static void p4PublishReadings() {
  P4Snapshot s{p4Metric(engCoolant),p4Metric(engOilTemp),p4Metric(engBattery),p4Metric(engRail),p4Metric(engRailTarget),p4Metric(engBoost),p4Metric(engBoostTarget),p4Metric(engLowFuel),cr2Connected&&diagnosticSession&&livePolling};
  portENTER_CRITICAL(&p4SnapshotLock); p4Snapshot=s; portEXIT_CRITICAL(&p4SnapshotLock);
}
static lv_disp_draw_buf_t p4DrawBuffer;
static lv_color_t *p4Pixels;
static esp_lcd_i80_bus_handle_t p4Bus;
static esp_lcd_panel_io_handle_t p4Io;
static SemaphoreHandle_t p4TransferDone;
static lv_disp_drv_t p4DisplayDriver;
static lv_indev_drv_t p4InputDriver;
static lv_obj_t *p4Status,*p4StatusDot,*p4PageTitle,*p4Footer,*p4Values[2][6],*p4Details[2][6],*p4Cards[2][6],*p4Gauge[2],*p4Pages[2],*p4Nav[2];
static int p4Page=0;
static int p4Selected=-1;
static uint32_t p4LastTick=0,p4LastUi=0;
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
  const int w=area->x2-area->x1+1, h=area->y2-area->y1+1;
  bool ok=p4Write16(0x56,area->x1) && p4Write16(0x58,area->y1) &&
    p4Write16(0x5a,w) && p4Write16(0x5c,h) &&
    p4Write16(0x5f,area->x1) && p4Write16(0x61,area->y1);
  if(ok && esp_lcd_panel_io_tx_color(p4Io,0x04,pixels,w*h*sizeof(lv_color_t))==ESP_OK) {
    xSemaphoreTake(p4TransferDone,portMAX_DELAY);
  } else Serial.println("LT7381 display transfer failed");
  lv_disp_flush_ready(driver);
}
static void p4TouchRead(lv_indev_drv_t *,lv_indev_data_t *data) {
  GslTouch points[5]; uint8_t count=0;
  if(touchReady && touch.readTouch(points,5,count) && count && points[0].x<1024 && points[0].y<600) {
    data->point.x=points[0].x; data->point.y=points[0].y; data->state=LV_INDEV_STATE_PRESSED;
  } else data->state=LV_INDEV_STATE_RELEASED;
}
static lv_obj_t *p4Label(lv_obj_t *parent,const char *text,int x,int y,const lv_font_t *font,uint32_t color) {
  lv_obj_t *label=lv_label_create(parent); lv_label_set_text(label,text); lv_obj_set_pos(label,x,y);
  lv_obj_set_style_text_color(label,lv_color_hex(color),0); lv_obj_set_style_text_font(label,font,0); return label;
}
static void p4CardTapped(lv_event_t *event) { p4Selected=(int)(intptr_t)lv_event_get_user_data(event); p4LastUi=0; }
static lv_obj_t *p4Panel(lv_obj_t *parent,int x,int y,int w,int h,uint32_t color) {
  lv_obj_t *o=lv_obj_create(parent); lv_obj_set_pos(o,x,y); lv_obj_set_size(o,w,h);
  lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_style_pad_all(o,0,0);
  lv_obj_set_style_bg_color(o,lv_color_hex(color),0); lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
  lv_obj_set_style_border_color(o,lv_color_hex(0x293e55),0); lv_obj_set_style_border_width(o,1,0);
  lv_obj_set_style_radius(o,16,0); return o;
}
static void p4MakeGauge(lv_obj_t *parent,int i,const char *title,int x) {
  lv_obj_t *card=p4Panel(parent,x,0,224,340,0x111f2d); p4Cards[0][i]=card;
  lv_obj_add_flag(card,LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(card,p4CardTapped,LV_EVENT_CLICKED,(void *)(intptr_t)i);
  p4Label(card,title,18,18,&lv_font_montserrat_14,0xa9bed0);
  p4Label(card,LV_SYMBOL_TINT,184,15,&lv_font_montserrat_20,0x54b6d5);
  lv_obj_t *arc=lv_arc_create(card); p4Gauge[i]=arc; lv_obj_set_pos(arc,18,60); lv_obj_set_size(arc,186,186);
  lv_arc_set_rotation(arc,135); lv_arc_set_bg_angles(arc,0,270); lv_arc_set_range(arc,100,i==0?260:300); lv_arc_set_value(arc,100);
  lv_obj_set_style_arc_width(arc,12,LV_PART_MAIN); lv_obj_set_style_arc_color(arc,lv_color_hex(0x263d4e),LV_PART_MAIN);
  lv_obj_set_style_arc_width(arc,12,LV_PART_INDICATOR); lv_obj_set_style_arc_color(arc,lv_color_hex(0x42c3df),LV_PART_INDICATOR);
  lv_obj_set_style_opa(arc,LV_OPA_TRANSP,LV_PART_KNOB); lv_obj_clear_flag(arc,LV_OBJ_FLAG_CLICKABLE);
  p4Values[0][i]=p4Label(card,"--",0,0,&lv_font_montserrat_36,0xf0f6fb);
  lv_obj_align(p4Values[0][i],LV_ALIGN_TOP_MID,0,126);
  lv_obj_t *caption=p4Label(card,"TEMPERATURE",0,0,&lv_font_montserrat_14,0x8198aa);
  lv_obj_align(caption,LV_ALIGN_TOP_MID,0,178);
  p4Details[0][i]=p4Label(card,"Waiting for data",18,266,&lv_font_montserrat_14,0xa6bac9);
  p4Label(card,i==0?"SCALE  100 - 260 F":"SCALE  100 - 300 F",18,301,&lv_font_montserrat_14,0x6b8497);
}
static void p4MakeTile(lv_obj_t *parent,int page,int i,const char *title,const char *icon,int x,int y,int w,int h) {
  lv_obj_t *card=p4Panel(parent,x,y,w,h,0x111f2d); p4Cards[page][i]=card;
  lv_obj_add_flag(card,LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(card,p4CardTapped,LV_EVENT_CLICKED,(void *)(intptr_t)i);
  p4Label(card,title,18,17,&lv_font_montserrat_14,0xa4bacb);
  p4Label(card,icon,w-44,14,&lv_font_montserrat_20,0x53bad6);
  p4Values[page][i]=p4Label(card,"--",18,49,&lv_font_montserrat_28,0xf0f6fb);
  p4Details[page][i]=p4Label(card,"Waiting for data",18,112,&lv_font_montserrat_14,0x8da7b9);
}
static void p4ChangePage(lv_event_t *event) {
  p4Page=(int)(intptr_t)lv_event_get_user_data(event);
  for(int i=0;i<2;i++) { if(i==p4Page) lv_obj_clear_flag(p4Pages[i],LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(p4Pages[i],LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(p4Nav[i],lv_color_hex(i==p4Page?0x185269:0x101f2c),0);
    lv_obj_set_style_border_color(p4Nav[i],lv_color_hex(i==p4Page?0x3eafc9:0x263b4b),0); }
  lv_label_set_text(p4PageTitle,p4Page==0?"Engine health":"Sensor readings");
  p4LastUi=0;
}
static void p4SetText(lv_obj_t *label,const char *text) { if(strcmp(lv_label_get_text(label),text)) lv_label_set_text(label,text); }
static bool p4Fresh(const P4Metric &m,uint32_t now) { return m.valid && (uint32_t)(now-m.updated)<24000; }
static void p4UpdateUi() {
  P4Snapshot s; portENTER_CRITICAL(&p4SnapshotLock); s=p4Snapshot; portEXIT_CRITICAL(&p4SnapshotLock);
  uint32_t now=millis(); char value[48],detail[72];
  p4SetText(p4Status,s.connected?"ENGINE ONLINE":"ENGINE OFFLINE");
  static int previousConnection=-1;
  if(previousConnection!=(int)s.connected) { previousConnection=s.connected; lv_obj_set_style_text_color(p4Status,lv_color_hex(s.connected?0x81d4bc:0xff9b94),0); lv_obj_set_style_bg_color(p4StatusDot,lv_color_hex(s.connected?0x54d2a4:0xff7771),0); }
  const P4Metric a[]={s.coolant,s.oil,s.battery,s.rail,s.boost,s.lowFuel};
  const char *names[]={"Coolant","Oil temperature","Battery","Fuel rail","Boost / MAP","Low-side fuel"};
  for(int i=0;i<6;i++) {
    bool fresh=p4Fresh(a[i],now);
    if(!fresh) { snprintf(value,sizeof(value),"--"); snprintf(detail,sizeof(detail),"%s",a[i].valid?"STALE":"Waiting for data"); }
    else {
      if(i==0||i==1) snprintf(value,sizeof(value),"%.0f F",a[i].value*1.8f+32.0f);
      else if(i==2) snprintf(value,sizeof(value),"%.1f V",a[i].value);
      else if(i==3||i==5) snprintf(value,sizeof(value),"%.0f psi",a[i].value*14.5038f);
      else snprintf(value,sizeof(value),"%.1f psi",a[i].value*0.0145038f);
      if(i==3 && p4Fresh(s.railTarget,now)) snprintf(detail,sizeof(detail),"TARGET  %.0f psi",s.railTarget.value*14.5038f);
      else if(i==4 && p4Fresh(s.boostTarget,now)) snprintf(detail,sizeof(detail),"TARGET  %.1f psi",s.boostTarget.value*0.0145038f);
      else if(i==0 && a[i].value>115) snprintf(detail,sizeof(detail),"CRITICAL - ENGINE HOT");
      else if(i==0 && a[i].value>105) snprintf(detail,sizeof(detail),"HIGH TEMPERATURE");
      else snprintf(detail,sizeof(detail),"LIVE READING");
    }
    for(int page=0;page<2;page++) { p4SetText(p4Values[page][i],value); p4SetText(p4Details[page][i],detail); }
    static uint32_t previousColor[6]={};
    uint32_t color=fresh&&i==0&&a[i].value>115?0xff6868:fresh&&i==0&&a[i].value>105?0xffc15a:0xe2efff;
    if(previousColor[i]!=color) {previousColor[i]=color;for(int page=0;page<2;page++)lv_obj_set_style_text_color(p4Values[page][i],lv_color_hex(color),0);}
    if(i<2) { int target=fresh?(int)(a[i].value*1.8f+32.0f):100; int maximum=i==0?260:300; target=target<100?100:target>maximum?maximum:target;
      if(lv_arc_get_value(p4Gauge[i])!=target) lv_arc_set_value(p4Gauge[i],target); }
  }
  if(p4Selected>=0 && p4Selected<6) {
    if(a[p4Selected].valid) snprintf(detail,sizeof(detail),"%s  /  updated %lu sec ago",names[p4Selected],(unsigned long)((now-a[p4Selected].updated)/1000));
    else snprintf(detail,sizeof(detail),"%s  /  no reading received",names[p4Selected]);
    p4SetText(p4Footer,detail);
  }
}
static bool p4DashboardBegin() {
  if(!p4BeginBus()) { Serial.println("LT7381 8080 bus initialization failed"); return false; }
  lv_init(); lv_disp_draw_buf_init(&p4DrawBuffer,p4Pixels,nullptr,1024*8);
  lv_disp_drv_init(&p4DisplayDriver); p4DisplayDriver.hor_res=1024; p4DisplayDriver.ver_res=600;
  p4DisplayDriver.flush_cb=p4Flush; p4DisplayDriver.draw_buf=&p4DrawBuffer; lv_disp_drv_register(&p4DisplayDriver);
  lv_indev_drv_init(&p4InputDriver); p4InputDriver.type=LV_INDEV_TYPE_POINTER; p4InputDriver.read_cb=p4TouchRead; lv_indev_drv_register(&p4InputDriver);
  lv_obj_t *screen=lv_scr_act(); lv_obj_set_style_bg_color(screen,lv_color_hex(0x08131e),0); lv_obj_clear_flag(screen,LV_OBJ_FLAG_SCROLLABLE);
  p4Label(screen,"T1N",25,19,&lv_font_montserrat_28,0xf1f7fb);
  p4Label(screen,"SPRINTER  /  VEHICLE MONITOR",98,29,&lv_font_montserrat_14,0x839eaf);
  lv_obj_t *status=p4Panel(screen,780,16,218,44,0x132632); lv_obj_set_style_radius(status,22,0);
  p4StatusDot=p4Panel(status,15,17,9,9,0x728795); lv_obj_set_style_radius(p4StatusDot,LV_RADIUS_CIRCLE,0); lv_obj_set_style_border_width(p4StatusDot,0,0);
  p4Status=p4Label(status,"CONNECTING",34,14,&lv_font_montserrat_14,0x9db4c1);
  p4PageTitle=p4Label(screen,"Engine health",25,77,&lv_font_montserrat_24,0xeaf3f8);
  p4Label(screen,"LIVE VEHICLE DATA",26,109,&lv_font_montserrat_14,0x6e8b9c);
  p4Pages[0]=p4Panel(screen,24,138,976,342,0x08131e); lv_obj_set_style_border_width(p4Pages[0],0,0);
  p4MakeGauge(p4Pages[0],0,"COOLANT",0); p4MakeGauge(p4Pages[0],1,"ENGINE OIL",238);
  p4MakeTile(p4Pages[0],0,2,"BATTERY",LV_SYMBOL_CHARGE,478,0,241,162);
  p4MakeTile(p4Pages[0],0,3,"FUEL RAIL",LV_SYMBOL_TINT,733,0,241,162);
  p4MakeTile(p4Pages[0],0,4,"BOOST / MAP",LV_SYMBOL_SETTINGS,478,178,241,162);
  p4MakeTile(p4Pages[0],0,5,"LOW-SIDE FUEL",LV_SYMBOL_TINT,733,178,241,162);
  p4Pages[1]=p4Panel(screen,24,138,976,342,0x08131e); lv_obj_set_style_border_width(p4Pages[1],0,0);
  const char *names[]={"COOLANT","ENGINE OIL","BATTERY","FUEL RAIL","BOOST / MAP","LOW-SIDE FUEL"};
  const char *icons[]={LV_SYMBOL_TINT,LV_SYMBOL_TINT,LV_SYMBOL_CHARGE,LV_SYMBOL_TINT,LV_SYMBOL_SETTINGS,LV_SYMBOL_TINT};
  for(int i=0;i<6;i++) p4MakeTile(p4Pages[1],1,i,names[i],icons[i],(i%3)*330,(i/3)*178,314,162);
  lv_obj_add_flag(p4Pages[1],LV_OBJ_FLAG_HIDDEN);
  p4Footer=p4Label(screen,"Tap a reading for its last update",27,494,&lv_font_montserrat_14,0x809bad);
  const char *nav[]={LV_SYMBOL_HOME "   HEALTH",LV_SYMBOL_LIST "   SENSORS"};
  for(int i=0;i<2;i++) { p4Nav[i]=p4Panel(screen,24+i*246,526,232,59,i==0?0x185269:0x101f2c);
    lv_obj_set_style_border_color(p4Nav[i],lv_color_hex(i==0?0x3eafc9:0x263b4b),0);
    lv_obj_add_flag(p4Nav[i],LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(p4Nav[i],p4ChangePage,LV_EVENT_CLICKED,(void *)(intptr_t)i);
    lv_obj_t *label=p4Label(p4Nav[i],nav[i],0,0,&lv_font_montserrat_20,0xe2f0f6); lv_obj_center(label); }
  p4Label(screen,"T1N   /   LIVE MONITOR",769,550,&lv_font_montserrat_14,0x627e90);
  p4LastTick=millis(); p4UpdateUi(); return true;
}
static void p4DashboardTick() {
  uint32_t now=millis(); lv_tick_inc(now-p4LastTick); p4LastTick=now;
  if(now-p4LastUi>=1000) { p4LastUi=now; p4UpdateUi(); }
  lv_timer_handler();
}
