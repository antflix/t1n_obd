#pragma once
// Included after p4Panel / p4Label. The LVGL task owns these objects.
// Text pointers must reference immutable strings with static lifetime.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdint.h>

struct P4AlertRow {
 const char *id,*label,*unit,*action;
 float low,high,value;
 uint32_t generation,ageMs;
 bool active,acknowledged,fresh,hasSample;
};
struct P4AlertsSnapshot {
 P4AlertRow rows[3]{};
 uint8_t count=0;
};
using P4AlertAcknowledge=bool (*)(const char *id,uint32_t generation);

struct P4AlertWidgets {
 lv_obj_t *row,*label,*value,*status;
 uint32_t border=0,statusColor=0;
};
static P4AlertWidgets p4AlertWidgets[3];
static P4AlertsSnapshot p4AlertView;
static P4AlertAcknowledge p4AlertAckCallback;
static lv_obj_t *p4AlertDetailTitle,*p4AlertDetailText,*p4AlertDetailStatus,*p4AlertAck,*p4AlertAckText;
static int p4AlertSelected=-1;
static uint8_t p4AlertQueuedIndex=UINT8_MAX;
static uint32_t p4AlertQueuedGeneration=0,p4AlertQueuedAt=0;
static bool p4AlertQueueBusy=false;

static const char *p4AlertTextOr(const char *s,const char *fallback) {return s&&*s?s:fallback;}
// Hidden-flag writes invalidate even when unchanged; touch only real changes.
static void p4AlertShow(lv_obj_t *o,bool show) {
 if(!o||show!=lv_obj_has_flag(o,LV_OBJ_FLAG_HIDDEN))return;
 if(show)lv_obj_clear_flag(o,LV_OBJ_FLAG_HIDDEN);
 else lv_obj_add_flag(o,LV_OBJ_FLAG_HIDDEN);
}
static bool p4AlertFresh(const P4AlertRow &r) {
 return r.fresh&&r.hasSample&&std::isfinite(r.value)&&r.ageMs<=24000;
}
static void p4AlertNumber(float value,const char *unit,char *out,size_t n) {
 const bool temperature=unit&&(!strcmp(unit,"°C")||!strcmp(unit,"C"));
 if(temperature)snprintf(out,n,"%.0f F",(double)value*1.8+32.0);
 else snprintf(out,n,"%.1f %s",(double)value,p4AlertTextOr(unit,""));
}
static void p4AlertLimit(const P4AlertRow &r,char *out,size_t n) {
 char low[40],high[40];
 const bool hasLow=std::isfinite(r.low),hasHigh=std::isfinite(r.high);
 if(hasLow)p4AlertNumber(r.low,r.unit,low,sizeof(low));
 if(hasHigh)p4AlertNumber(r.high,r.unit,high,sizeof(high));
 if(hasLow&&hasHigh)snprintf(out,n,"Alert outside %s to %s",low,high);
 else if(hasHigh)snprintf(out,n,"Alert above %s",high);
 else if(hasLow)snprintf(out,n,"Alert below %s",low);
 else snprintf(out,n,"Limit unavailable");
}
static void p4AlertRefreshWidgets() {
 if(!p4AlertDetailTitle)return;
 for(uint8_t i=0;i<3;i++){
  auto &w=p4AlertWidgets[i];
  const bool visible=i<p4AlertView.count;
  p4AlertShow(w.row,visible);
  if(!visible)continue;
  const auto &r=p4AlertView.rows[i];
  const bool fresh=p4AlertFresh(r);
  const uint32_t color=r.active?0xffa49b:fresh?0xa9d9c4:0xe0bf87;
  const uint32_t border=r.active?0xa9494b:i==p4AlertSelected?0x48a6bf:0x293e55;
  const char *status=r.active
    ?(r.acknowledged?"CRITICAL / ACKNOWLEDGED":LV_SYMBOL_BELL "  CRITICAL")
    :fresh?LV_SYMBOL_OK "  MONITORING":"NO FRESH DATA";
  if(w.statusColor!=color){lv_obj_set_style_text_color(w.status,lv_color_hex(color),0);w.statusColor=color;}
  if(w.border!=border){lv_obj_set_style_border_color(w.row,lv_color_hex(border),0);w.border=border;}
  p4SetText(w.status,status);
  p4SetText(w.label,p4AlertTextOr(r.label,"Sensor"));
  char reading[78]="--";
  if(r.hasSample&&std::isfinite(r.value)){
   char number[40];p4AlertNumber(r.value,r.unit,number,sizeof(number));
   snprintf(reading,sizeof(reading),"%s%s",number,fresh?"":"  /  last reading");
  }
  p4SetText(w.value,reading);
 }
 if(p4AlertSelected<0||p4AlertSelected>=p4AlertView.count){
  p4SetText(p4AlertDetailTitle,"Waiting for alert data");
  p4SetText(p4AlertDetailText,"No current sensor condition has been confirmed.");
  p4SetText(p4AlertDetailStatus,"");
  p4AlertShow(p4AlertAck,false);return;
 }
 const auto &r=p4AlertView.rows[p4AlertSelected];
 const bool fresh=p4AlertFresh(r);
 const bool queued=p4AlertQueuedIndex==p4AlertSelected&&p4AlertQueuedGeneration==r.generation
  &&(uint32_t)(lv_tick_get()-p4AlertQueuedAt)<3000;
 char limit[105];p4AlertLimit(r,limit,sizeof(limit));
 p4SetText(p4AlertDetailTitle,r.active?"What to do":limit);
 p4SetText(p4AlertDetailText,r.active?p4AlertTextOr(r.action,"See vehicle guidance."):fresh
  ?"No warning is active for this reading.":"Current sensor condition is unknown.");
 p4SetText(p4AlertDetailStatus,r.active
  ?(!fresh?"Data stale. Recovery has not been confirmed.":r.acknowledged
    ?"Acknowledged. Warning remains active.":queued
      ?(p4AlertQueueBusy?"Scanner busy. Try again.":"Acknowledgment queued…")
      :"Warning stays visible until fresh data confirms recovery.")
  : "Tap any sensor for details.");
 const bool canAck=p4AlertAckCallback&&r.active&&!r.acknowledged&&r.id&&r.generation;
 p4AlertShow(p4AlertAck,canAck);
 if(canAck){
  p4SetText(p4AlertAckText,queued&&!p4AlertQueueBusy?"QUEUED":"ACKNOWLEDGE");
  if(queued&&!p4AlertQueueBusy)lv_obj_add_state(p4AlertAck,LV_STATE_DISABLED);
  else lv_obj_clear_state(p4AlertAck,LV_STATE_DISABLED);
 }
}
static void p4AlertsRefresh(const P4AlertsSnapshot &snapshot) {
 p4AlertView=snapshot;
 if(p4AlertView.count>3)p4AlertView.count=3;
 if(p4AlertSelected<0||p4AlertSelected>=p4AlertView.count){
  p4AlertSelected=p4AlertView.count?0:-1;
  for(uint8_t i=0;i<p4AlertView.count;i++)if(p4AlertView.rows[i].active){p4AlertSelected=i;break;}
 }
 p4AlertRefreshWidgets();
}
static void p4AlertSelect(lv_event_t *event) {
 const auto i=(uint8_t)(uintptr_t)lv_event_get_user_data(event);
 if(i>=p4AlertView.count)return;
 p4AlertSelected=i;p4AlertRefreshWidgets();
}
static void p4AlertAcknowledge(lv_event_t *) {
 if(p4AlertSelected<0||p4AlertSelected>=p4AlertView.count||!p4AlertAckCallback)return;
 const auto &r=p4AlertView.rows[p4AlertSelected];
 if(!r.active||r.acknowledged||!r.id||!r.generation)return;
 if(p4AlertQueuedIndex==p4AlertSelected&&p4AlertQueuedGeneration==r.generation&&!p4AlertQueueBusy
    &&(uint32_t)(lv_tick_get()-p4AlertQueuedAt)<3000)return;
 p4AlertQueuedIndex=(uint8_t)p4AlertSelected;p4AlertQueuedGeneration=r.generation;
 p4AlertQueuedAt=lv_tick_get();p4AlertQueueBusy=!p4AlertAckCallback(r.id,r.generation);
 p4AlertRefreshWidgets();
}
static void p4AlertsBuild(lv_obj_t *parent,P4AlertAcknowledge acknowledge) {
 p4AlertAckCallback=acknowledge;p4AlertSelected=-1;p4AlertQueuedIndex=UINT8_MAX;
 for(uint8_t i=0;i<3;i++){
  auto &w=p4AlertWidgets[i];w.border=0;w.statusColor=0;
  w.row=p4Panel(parent,0,i*76,992,68,0x132635);
  lv_obj_add_flag(w.row,LV_OBJ_FLAG_CLICKABLE);p4PressFeedback(w.row);
  lv_obj_add_event_cb(w.row,p4AlertSelect,LV_EVENT_CLICKED,(void *)(uintptr_t)i);
  w.label=p4Label(w.row,"Sensor",18,19,&lv_font_montserrat_24,0xeaf3f8);
  lv_obj_set_width(w.label,350);lv_label_set_long_mode(w.label,LV_LABEL_LONG_DOT);
  w.value=p4Label(w.row,"--",380,19,&lv_font_montserrat_24,0xeaf3f8);
  lv_obj_set_width(w.value,300);lv_label_set_long_mode(w.value,LV_LABEL_LONG_DOT);
  w.status=p4Label(w.row,"",690,22,&lv_font_montserrat_20,0x9ab2c5);
  lv_obj_set_width(w.status,262);lv_label_set_long_mode(w.status,LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(w.status,LV_TEXT_ALIGN_RIGHT,0);
  p4Label(w.row,LV_SYMBOL_RIGHT,962,24,&lv_font_montserrat_14,0x91aebd);
 }
 lv_obj_t *detail=p4Panel(parent,0,234,992,150,0x101f2c);
 p4AlertDetailTitle=p4Label(detail,"Waiting for alert data",18,12,&lv_font_montserrat_24,0xeaf3f8);
 p4AlertDetailText=p4Label(detail,"",18,50,&lv_font_montserrat_20,0xeaf3f8);
 lv_obj_set_width(p4AlertDetailText,700);
 p4AlertDetailStatus=p4Label(detail,"",18,112,&lv_font_montserrat_20,0xa4bac8);
 lv_obj_set_width(p4AlertDetailStatus,700);
 p4AlertAck=lv_btn_create(detail);p4PressFeedback(p4AlertAck);lv_obj_set_pos(p4AlertAck,742,36);lv_obj_set_size(p4AlertAck,230,76);
 lv_obj_set_style_bg_color(p4AlertAck,lv_color_hex(0x7b3439),0);
 lv_obj_add_event_cb(p4AlertAck,p4AlertAcknowledge,LV_EVENT_CLICKED,nullptr);
 p4AlertAckText=p4Label(p4AlertAck,"ACKNOWLEDGE",0,0,&lv_font_montserrat_20,0xffffff);
 lv_obj_center(p4AlertAckText);
 p4AlertsRefresh({});
}
