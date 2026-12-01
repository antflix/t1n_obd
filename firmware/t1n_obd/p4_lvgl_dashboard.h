#pragma once
#include <lvgl.h>
#include <stdio.h>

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
static lv_color_t p4Pixels[1024*8];
static lv_disp_drv_t p4DisplayDriver;
static lv_indev_drv_t p4InputDriver;
static lv_obj_t *p4Status,*p4Footer,*p4Values[6],*p4Details[6],*p4Cards[6];
static int p4Selected=-1;
static uint32_t p4LastTick=0,p4LastUi=0;
static void p4Flush(lv_disp_drv_t *driver,const lv_area_t *area,lv_color_t *pixels) {
  const int w=area->x2-area->x1+1, h=area->y2-area->y1+1;
  reg16(0x56,area->x1); reg16(0x58,area->y1); reg16(0x5a,w); reg16(0x5c,h);
  reg16(0x5f,area->x1); reg16(0x61,area->y1); lcdWrite(false,0x04);
  for(int i=0;i<w*h;i++) {
    uint16_t color=pixels[i].full;
    lcdWrite(true,(uint8_t)color); lcdWrite(true,(uint8_t)(color>>8));
    if((i&255)==255) vTaskDelay(1);
  }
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
static void p4MakeCard(lv_obj_t *parent,int i,const char *title,int x,int y) {
  lv_obj_t *card=lv_obj_create(parent); p4Cards[i]=card;
  lv_obj_set_pos(card,x,y); lv_obj_set_size(card,300,184); lv_obj_clear_flag(card,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(card,lv_color_hex(0x101e30),0); lv_obj_set_style_bg_opa(card,LV_OPA_COVER,0);
  lv_obj_set_style_border_color(card,lv_color_hex(0x29425d),0); lv_obj_set_style_border_width(card,1,0);
  lv_obj_set_style_radius(card,14,0); lv_obj_set_style_pad_all(card,0,0);
  lv_obj_add_flag(card,LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(card,p4CardTapped,LV_EVENT_CLICKED,(void *)(intptr_t)i);
  p4Label(card,title,18,16,&lv_font_montserrat_20,0xa8bed3);
  p4Values[i]=p4Label(card,"--",18,59,&lv_font_montserrat_28,0xe2efff);
  p4Details[i]=p4Label(card,"Waiting for data",18,126,&lv_font_montserrat_14,0x8ca7bd);
}
static void p4SetText(lv_obj_t *label,const char *text) { if(strcmp(lv_label_get_text(label),text)) lv_label_set_text(label,text); }
static bool p4Fresh(const P4Metric &m,uint32_t now) { return m.valid && (uint32_t)(now-m.updated)<24000; }
static void p4UpdateUi() {
  P4Snapshot s; portENTER_CRITICAL(&p4SnapshotLock); s=p4Snapshot; portEXIT_CRITICAL(&p4SnapshotLock);
  uint32_t now=millis(); char value[48],detail[56];
  p4SetText(p4Status,s.connected?"ENGINE CONNECTED":"ENGINE DISCONNECTED");
  static int previousConnection=-1;
  if(previousConnection!=(int)s.connected) { previousConnection=s.connected; lv_obj_set_style_text_color(p4Status,lv_color_hex(s.connected?0x55d99c:0xff7474),0); }
  const P4Metric a[]={s.coolant,s.oil,s.battery,s.rail,s.boost,s.lowFuel};
  const char *names[]={"Coolant","Oil temperature","Battery","Fuel rail","Boost / MAP","Low-side fuel"};
  for(int i=0;i<6;i++) {
    if(!p4Fresh(a[i],now)) { p4SetText(p4Values[i],"--"); p4SetText(p4Details[i],a[i].valid?"Reading is stale":"Waiting for data"); continue; }
    if(i==0||i==1) snprintf(value,sizeof(value),"%.0f F",a[i].value*1.8f+32.0f);
    else if(i==2) snprintf(value,sizeof(value),"%.1f V",a[i].value);
    else if(i==3||i==5) snprintf(value,sizeof(value),"%.0f psi",a[i].value*14.5038f);
    else snprintf(value,sizeof(value),"%.1f psi",a[i].value*0.0145038f);
    p4SetText(p4Values[i],value);
    if(i==3 && p4Fresh(s.railTarget,now)) snprintf(detail,sizeof(detail),"Target %.0f psi",s.railTarget.value*14.5038f);
    else if(i==4 && p4Fresh(s.boostTarget,now)) snprintf(detail,sizeof(detail),"Target %.1f psi",s.boostTarget.value*0.0145038f);
    else if(i==0 && a[i].value>115) snprintf(detail,sizeof(detail),"CRITICAL - engine hot");
    else if(i==0 && a[i].value>105) snprintf(detail,sizeof(detail),"HIGH - check temperature");
    else snprintf(detail,sizeof(detail),"Live reading");
    p4SetText(p4Details[i],detail);
    static uint32_t previousColor[6]={};
    uint32_t color=i==0&&a[i].value>115?0xff6868:i==0&&a[i].value>105?0xffc15a:0xe2efff;
    if(previousColor[i]!=color) {previousColor[i]=color;lv_obj_set_style_text_color(p4Values[i],lv_color_hex(color),0);}
  }
  if(p4Selected>=0 && p4Selected<6) {
    if(a[p4Selected].valid) snprintf(detail,sizeof(detail),"%s: last updated %lu seconds ago",names[p4Selected],(unsigned long)((now-a[p4Selected].updated)/1000));
    else snprintf(detail,sizeof(detail),"%s: no reading received",names[p4Selected]);
    p4SetText(p4Footer,detail);
  }
}
static bool p4DashboardBegin() {
  lv_init(); lv_disp_draw_buf_init(&p4DrawBuffer,p4Pixels,nullptr,1024*8);
  lv_disp_drv_init(&p4DisplayDriver); p4DisplayDriver.hor_res=1024; p4DisplayDriver.ver_res=600;
  p4DisplayDriver.flush_cb=p4Flush; p4DisplayDriver.draw_buf=&p4DrawBuffer; lv_disp_drv_register(&p4DisplayDriver);
  lv_indev_drv_init(&p4InputDriver); p4InputDriver.type=LV_INDEV_TYPE_POINTER; p4InputDriver.read_cb=p4TouchRead; lv_indev_drv_register(&p4InputDriver);
  lv_obj_t *screen=lv_scr_act(); lv_obj_set_style_bg_color(screen,lv_color_hex(0x07111f),0); lv_obj_clear_flag(screen,LV_OBJ_FLAG_SCROLLABLE);
  p4Label(screen,"T1N / ENGINE HEALTH",37,25,&lv_font_montserrat_24,0xdcecff);
  p4Status=p4Label(screen,"CONNECTING",692,31,&lv_font_montserrat_14,0x90a8bd);
  p4Label(screen,"LIVE MONITOR",38,75,&lv_font_montserrat_14,0x6eaaff);
  const char *names[]={"Coolant temperature","Oil temperature","Battery voltage","Fuel rail pressure","Boost / MAP","Low-side fuel"};
  for(int i=0;i<6;i++) p4MakeCard(screen,i,names[i],37+(i%3)*325,108+(i/3)*203);
  p4Footer=p4Label(screen,"Tap a card for its last update  |  -- means unavailable or stale",38,532,&lv_font_montserrat_14,0x829eb7);
  p4LastTick=millis(); p4UpdateUi(); return true;
}
static void p4DashboardTick() {
  uint32_t now=millis(); lv_tick_inc(now-p4LastTick); p4LastTick=now;
  if(now-p4LastUi>=1000) { p4LastUi=now; p4UpdateUi(); }
  lv_timer_handler();
}
