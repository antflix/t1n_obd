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
// Boost / rail pressure against target (deviation_alerts.h): a warning row,
// never a takeover. label and action point at static rule text.
struct P4PerfWarning {
 bool known=false,active=false;
 const char *label=nullptr,*chip=nullptr,*action=nullptr;
 float deviationPsi=NAN,worstPsi=0;
 uint32_t lastActiveAgoMs=0,episodes=0;
};
struct P4AlertsSnapshot {
 P4AlertRow rows[3]{};
 uint8_t count=0;
 P4PerfWarning perf{};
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
static int p4AlertSelected=-1;  // 0-2 sensor rows, 3 the boost / rail row
static lv_obj_t *p4PerfRow,*p4PerfLabel,*p4PerfValue,*p4PerfStatus;
static uint32_t p4PerfBorder=0,p4PerfColor=0;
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
 {
  const P4PerfWarning &w=p4AlertView.perf;
  const uint32_t color=w.active?0xf1d585:0xa9d9c4,border=w.active?0xb08a3a:p4AlertSelected==3?0x48a6bf:0x293e55;
  if(p4PerfColor!=color){lv_obj_set_style_text_color(p4PerfStatus,lv_color_hex(color),0);p4PerfColor=color;}
  if(p4PerfBorder!=border){lv_obj_set_style_border_color(p4PerfRow,lv_color_hex(border),0);p4PerfBorder=border;}
  p4SetText(p4PerfLabel,w.active&&w.label?w.label:"Boost & rail vs target");
  char value[48]="--";
  if(w.active&&std::isfinite(w.deviationPsi))snprintf(value,sizeof(value),"%.1f psi off",(double)w.deviationPsi);
  else if(w.episodes)snprintf(value,sizeof(value),"%u this drive",(unsigned)w.episodes);
  else if(w.known)snprintf(value,sizeof(value),"On target");
  p4SetText(p4PerfValue,value);
  p4SetText(p4PerfStatus,w.active?LV_SYMBOL_WARNING "  WARNING":w.known?LV_SYMBOL_OK "  MONITORING":"UNDER LOAD ONLY");
 }
 if(p4AlertSelected==3){
  const P4PerfWarning &w=p4AlertView.perf;
  p4SetText(p4AlertDetailTitle,w.active?"What to check":"Boost and rail pressure");
  char detail[200];
  if(w.active)snprintf(detail,sizeof(detail),"%s",p4AlertTextOr(w.action,"Check for leaks."));
  else if(w.episodes&&w.label)snprintf(detail,sizeof(detail),"Last warning: %s, worst %.1f psi, %lu min ago.",w.label,(double)w.worstPsi,(unsigned long)(w.lastActiveAgoMs/60000u));
  else snprintf(detail,sizeof(detail),"Compared with the ECU's targets under load. A warning needs about 7 s off target.");
  p4SetText(p4AlertDetailText,detail);
  p4SetText(p4AlertDetailStatus,w.active?"":"Checked while accelerating and cruising.");
  p4AlertShow(p4AlertAck,false);return;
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
 static bool perfWasActive=false;
 if(p4AlertView.perf.active&&!perfWasActive){
  bool critical=false;for(uint8_t i=0;i<p4AlertView.count;i++)critical|=p4AlertView.rows[i].active;
  if(!critical)p4AlertSelected=3;
 }
 perfWasActive=p4AlertView.perf.active;
 if(p4AlertSelected!=3&&(p4AlertSelected<0||p4AlertSelected>=p4AlertView.count)){
  p4AlertSelected=p4AlertView.count?0:-1;
  for(uint8_t i=0;i<p4AlertView.count;i++)if(p4AlertView.rows[i].active){p4AlertSelected=i;break;}
 }
 p4AlertRefreshWidgets();
}
static void p4AlertSelect(lv_event_t *event) {
 const auto i=(uint8_t)(uintptr_t)lv_event_get_user_data(event);
 if(i!=3&&i>=p4AlertView.count)return;
 p4AlertSelected=i;p4AlertRefreshWidgets();
}
static void p4AlertAcknowledge(lv_event_t *) {
 if(p4AlertSelected<0||p4AlertSelected>=p4AlertView.count||p4AlertSelected==3||!p4AlertAckCallback)return;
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
  w.row=p4Panel(parent,0,i*62,992,56,0x132635);
  lv_obj_add_flag(w.row,LV_OBJ_FLAG_CLICKABLE);p4PressFeedback(w.row);
  lv_obj_add_event_cb(w.row,p4AlertSelect,LV_EVENT_CLICKED,(void *)(uintptr_t)i);
  w.label=p4Label(w.row,"Sensor",18,13,&lv_font_montserrat_24,0xeaf3f8);
  lv_obj_set_width(w.label,350);lv_label_set_long_mode(w.label,LV_LABEL_LONG_DOT);
  w.value=p4Label(w.row,"--",380,13,&lv_font_montserrat_24,0xeaf3f8);
  lv_obj_set_width(w.value,300);lv_label_set_long_mode(w.value,LV_LABEL_LONG_DOT);
  w.status=p4Label(w.row,"",690,16,&lv_font_montserrat_20,0x9ab2c5);
  lv_obj_set_width(w.status,262);lv_label_set_long_mode(w.status,LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(w.status,LV_TEXT_ALIGN_RIGHT,0);
  p4Label(w.row,LV_SYMBOL_RIGHT,962,18,&lv_font_montserrat_14,0x91aebd);
 }
 p4PerfBorder=0;p4PerfColor=0;
 p4PerfRow=p4Panel(parent,0,3*62,992,56,0x132635);
 lv_obj_add_flag(p4PerfRow,LV_OBJ_FLAG_CLICKABLE);p4PressFeedback(p4PerfRow);
 lv_obj_add_event_cb(p4PerfRow,p4AlertSelect,LV_EVENT_CLICKED,(void *)(uintptr_t)3);
 p4PerfLabel=p4Label(p4PerfRow,"Boost & rail vs target",18,13,&lv_font_montserrat_24,0xeaf3f8);
 lv_obj_set_width(p4PerfLabel,350);lv_label_set_long_mode(p4PerfLabel,LV_LABEL_LONG_DOT);
 p4PerfValue=p4Label(p4PerfRow,"--",380,13,&lv_font_montserrat_24,0xeaf3f8);
 lv_obj_set_width(p4PerfValue,300);lv_label_set_long_mode(p4PerfValue,LV_LABEL_LONG_DOT);
 p4PerfStatus=p4Label(p4PerfRow,"",690,16,&lv_font_montserrat_20,0x9ab2c5);
 lv_obj_set_width(p4PerfStatus,262);lv_label_set_long_mode(p4PerfStatus,LV_LABEL_LONG_DOT);
 lv_obj_set_style_text_align(p4PerfStatus,LV_TEXT_ALIGN_RIGHT,0);
 p4Label(p4PerfRow,LV_SYMBOL_RIGHT,962,18,&lv_font_montserrat_14,0x91aebd);
 lv_obj_t *detail=p4Panel(parent,0,250,992,136,0x101f2c);
 p4AlertDetailTitle=p4Label(detail,"Waiting for alert data",18,8,&lv_font_montserrat_24,0xeaf3f8);
 p4AlertDetailText=p4Label(detail,"",18,42,&lv_font_montserrat_20,0xeaf3f8);
 lv_obj_set_width(p4AlertDetailText,710);
 p4AlertDetailStatus=p4Label(detail,"",18,100,&lv_font_montserrat_20,0xa4bac8);
 lv_obj_set_width(p4AlertDetailStatus,710);
 p4AlertAck=lv_btn_create(detail);p4PressFeedback(p4AlertAck);lv_obj_set_pos(p4AlertAck,742,30);lv_obj_set_size(p4AlertAck,230,76);
 lv_obj_set_style_bg_color(p4AlertAck,lv_color_hex(0x7b3439),0);
 lv_obj_add_event_cb(p4AlertAck,p4AlertAcknowledge,LV_EVENT_CLICKED,nullptr);
 p4AlertAckText=p4Label(p4AlertAck,"ACKNOWLEDGE",0,0,&lv_font_montserrat_20,0xffffff);
 lv_obj_center(p4AlertAckText);
 p4AlertsRefresh({});
}
