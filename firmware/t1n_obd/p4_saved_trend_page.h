#pragma once
#include "p4_saved_trend.h"
#include <time.h>

static lv_obj_t *p4SavedOpen,*p4SavedPage,*p4SavedMetric,*p4SavedRange,*p4SavedPlot,
  *p4SavedMessage,*p4SavedUpper,*p4SavedLower,*p4SavedStartLabel,*p4SavedEndLabel;
static lv_obj_t *p4SavedChart,*p4SavedAlarm,*p4SavedSession,*p4SavedLegend;
static lv_chart_series_t *p4SavedAverage;
static lv_coord_t p4SavedX[HISTORY_QUERY_LIMIT],p4SavedY[HISTORY_QUERY_LIMIT];
// Lives on the More page; browsing saved history is a parked task.
static void p4SavedAvailability(){
  if(!p4Driving())lv_obj_clear_state(p4SavedOpen,LV_STATE_DISABLED);
  else lv_obj_add_state(p4SavedOpen,LV_STATE_DISABLED);
}
static p4_saved_trend::Mark p4SavedMarks[HISTORY_QUERY_LIMIT];
static constexpr lv_coord_t P4_SAVED_SCALE=1000;
static uint32_t p4SavedToken=0;
static bool p4SavedDirty=false,p4SavedCancel=false;
static uint8_t p4SavedMetricIndex=0;
static P4SavedTrendJob::View p4SavedView{};
static P4SavedTrendJob::Point p4SavedPoints[HISTORY_QUERY_LIMIT];
static p4_saved_trend::Plot p4SavedAxes{};
static const char *p4SavedRanges="Last hour\nLast 24 hours\nLast 7 days\nLast 30 days\nAll retained";

static void p4SavedAlerts(const P4AlertsSnapshot &alerts){
  if(!p4SavedPage)return;
  bool active=false;
  for(uint8_t i=0;i<alerts.count&&i<3;i++)active|=alerts.rows[i].active&&!alerts.rows[i].acknowledged;
  p4AlertShow(p4SavedAlarm,active);
}
static void p4SavedAxisTime(lv_obj_t *label,uint32_t epoch){
  const time_t raw=(time_t)epoch;struct tm utc{};char text[30]{};
  if(gmtime_r(&raw,&utc))strftime(text,sizeof(text),"%b %d %H:%M UTC",&utc);
  p4SetText(label,text);
}
static void p4SavedTick(){
  using State=P4SavedTrendJob::State; using Range=P4SavedTrendJob::Range;
  if(p4SavedCancel){
    if(p4HistoryBridge.submit(0,Range::Hour,true))p4SavedCancel=false;
    return;
  }
  if(!p4SavedPage)return;
  p4Enable(p4SavedSession,!p4Driving());
  if(p4SavedDirty){
    p4SavedToken=p4HistoryBridge.submit(p4SavedMetricIndex,(Range)lv_dropdown_get_selected(p4SavedRange));
    if(!p4SavedToken)return;
    p4SavedDirty=false;
  }
  if(!p4SavedToken||!p4HistoryBridge.read(p4SavedToken,p4SavedView,p4SavedPoints,HISTORY_QUERY_LIMIT))return;
  p4SavedToken=0;
  const char *status=nullptr;
  switch(p4SavedView.state){
    case State::Ready: break;
    case State::Empty: status="No saved records in this range.";break;
    case State::Unavailable: status="No saved history. View readings from this session.";break;
    case State::ClockRequired: status="Clock not set. Select All retained.";break;
    case State::Busy: status="History is busy. Change range or reopen to retry.";break;
    case State::Invalid: status=p4SavedMetricIndex==P4_MPG_NOW||p4SavedMetricIndex==P4_MPG_TRIP?"MPG is worked out live, not saved. See Trip and the drive logs.":"Could not read saved history.";break;
    default: status="Could not read saved history.";break;
  }
  lv_obj_invalidate(p4SavedPlot);
  p4AlertShow(p4SavedSession,p4SavedView.state==State::Unavailable);
  p4AlertShow(p4SavedLegend,p4SavedView.state==State::Ready);
  if(status){p4SetText(p4SavedMessage,status);return;}
  char summary[85];
  snprintf(summary,sizeof(summary),"%u saved records%s",p4SavedView.count,p4SavedView.truncated?"  |  Showing newest only":"");
  p4SetText(p4SavedMessage,summary);
  float low=INFINITY,high=-INFINITY;
  for(unsigned i=0;i<p4SavedView.count;i++){
    const auto &pt=p4SavedPoints[i];
    float lo=p4American(p4SavedMetricIndex,pt.minimum),hi=p4American(p4SavedMetricIndex,pt.maximum);
    if(lo<low)low=lo;
    if(hi>high)high=hi;
  }
  if(!(low<high)){float pad=fmaxf(.1f,fabsf(low)*.02f);low-=pad;high+=pad;}
  uint32_t start=p4SavedView.start,end=p4SavedView.end;
  if(start==end&&start)start--;
  p4SavedAxes={start,end,low,high,P4_SAVED_SCALE+1,P4_SAVED_SCALE+1};
  lv_chart_set_point_count(p4SavedChart,p4SavedView.count);
  for(unsigned i=0;i<p4SavedView.count;i++){
    const auto &pt=p4SavedPoints[i];
    HistoryRecord r{};r.epoch=pt.epoch;
    r.minimum=p4American(p4SavedMetricIndex,pt.minimum);r.average=p4American(p4SavedMetricIndex,pt.average);
    r.maximum=p4American(p4SavedMetricIndex,pt.maximum);
    auto &mark=p4SavedMarks[i];
    if(p4_saved_trend::project(p4SavedAxes,r,mark)){
      p4SavedX[i]=mark.x;p4SavedY[i]=P4_SAVED_SCALE-mark.middle;
    }else {p4SavedX[i]=0;p4SavedY[i]=LV_CHART_POINT_NONE;}
  }
  lv_obj_clear_flag(p4SavedChart,LV_OBJ_FLAG_HIDDEN);
  lv_chart_refresh(p4SavedChart);
  p4SavedAxisTime(p4SavedStartLabel,start);p4SavedAxisTime(p4SavedEndLabel,end);
  char axis[36];p4Format(p4SavedMetricIndex,high,axis,sizeof(axis));p4SetText(p4SavedUpper,axis);
  p4Format(p4SavedMetricIndex,low,axis,sizeof(axis));p4SetText(p4SavedLower,axis);
}
// LVGL owns the grid, time-positioned points, clipping, and rendering.
// The draw hook adds only a small min/max mark behind each built-in dot.
static void p4SavedDraw(lv_event_t *e){
  auto *d=lv_event_get_draw_part_dsc(e);
  if(!d||d->type!=LV_CHART_DRAW_PART_LINE_AND_POINT||d->sub_part_ptr!=p4SavedAverage||
     !d->draw_area||d->value==LV_CHART_POINT_NONE||d->id>=p4SavedView.count)return;
  lv_area_t content{};lv_obj_get_content_coords(p4SavedChart,&content);
  const lv_coord_t x=(d->draw_area->x1+d->draw_area->x2)/2;
  const lv_coord_t height=lv_area_get_height(&content);
  const auto &m=p4SavedMarks[d->id];
  lv_point_t top{x,(lv_coord_t)(content.y1+(int32_t)height*m.top/P4_SAVED_SCALE)};
  lv_point_t bottom{x,(lv_coord_t)(content.y1+(int32_t)height*m.bottom/P4_SAVED_SCALE)};
  lv_draw_line_dsc_t line;lv_draw_line_dsc_init(&line);
  line.color=lv_color_hex(0x54a8b6);line.width=3;line.opa=LV_OPA_COVER;
  lv_draw_line(d->draw_ctx,&line,&top,&bottom);
}
static void p4SavedChanged(lv_event_t *){
  p4SavedMetricIndex=lv_dropdown_get_selected(p4SavedMetric);
  p4SavedView={};p4SavedToken=0;p4SavedDirty=true;
  lv_obj_add_flag(p4SavedChart,LV_OBJ_FLAG_HIDDEN);
  p4SetText(p4SavedMessage,"Reading saved history…");
  p4AlertShow(p4SavedSession,false);p4AlertShow(p4SavedLegend,false);
  p4SetText(p4SavedUpper,"");p4SetText(p4SavedLower,"");
  p4SetText(p4SavedStartLabel,"");p4SetText(p4SavedEndLabel,"");lv_obj_invalidate(p4SavedPlot);
}
static void p4SavedBack(lv_event_t *){
  p4SavedCancel=true;p4SavedDirty=false;p4SavedToken=0;
  if(p4SavedPage){lv_obj_del(p4SavedPage);p4SavedPage=nullptr;}
}
static void p4SavedOpenSession(lv_event_t *){
  if(!p4SavedPage||p4Driving()||p4SavedView.state!=P4SavedTrendJob::State::Unavailable||
     p4SavedMetricIndex>=P4_METRICS)return;
  const unsigned metric=p4SavedMetricIndex;
  p4SavedBack(nullptr);
  p4ChartDetailOpen(metric);
}
static void p4MakeSavedPage(lv_event_t *){
  if(p4SavedPage||p4ChartOverlay||p4Page!=P4_MORE||p4Driving())return;
  p4SavedPage=p4Panel(lv_scr_act(),0,0,1024,600,0x0a1421);
  lv_obj_set_style_radius(p4SavedPage,0,0);
  lv_obj_add_flag(p4SavedPage,LV_OBJ_FLAG_CLICKABLE);
  p4Label(p4SavedPage,"HISTORY  /  SAVED",28,22,&lv_font_montserrat_20,0x86ddd7);
  p4SavedAlarm=p4Label(p4SavedPage,LV_SYMBOL_WARNING "  ACTIVE ALERT",793,21,&lv_font_montserrat_20,0xffb1a5);
  p4SavedAlerts(p4ReadAlerts());
  p4SavedMetric=lv_dropdown_create(p4SavedPage);lv_obj_set_pos(p4SavedMetric,28,58);
  lv_obj_set_size(p4SavedMetric,570,56);
  char options[640]{};size_t used=0;
  for(unsigned i=0;i<P4_METRICS;i++){
    int n=snprintf(options+used,sizeof(options)-used,"%s%s",i?"\n":"",p4Names[i]);
    if(n<0||(size_t)n>=sizeof(options)-used)break;
    used+=(size_t)n;
  }
  lv_dropdown_set_options(p4SavedMetric,options);
  lv_dropdown_set_selected(p4SavedMetric,p4Choice[0]);
  p4SavedRange=lv_dropdown_create(p4SavedPage);lv_dropdown_set_options_static(p4SavedRange,p4SavedRanges);
  lv_obj_set_pos(p4SavedRange,742,58);lv_obj_set_size(p4SavedRange,250,56);
  lv_obj_t *controls[]={p4SavedMetric,p4SavedRange};
  for(auto *o:controls){
    lv_obj_set_style_text_font(o,&lv_font_montserrat_20,0);
    auto *list=lv_dropdown_get_list(o);
    lv_obj_set_style_text_font(list,&lv_font_montserrat_20,0);
    lv_obj_set_style_bg_color(o,lv_color_hex(0x192e3d),0);
    lv_obj_set_style_text_color(o,lv_color_hex(0xeaf4fc),0);
    lv_obj_set_style_border_color(o,lv_color_hex(0x3a5869),0);
    lv_obj_set_style_bg_color(list,lv_color_hex(0x192e3d),0);
    lv_obj_set_style_text_color(list,lv_color_hex(0xeaf4fc),0);
    lv_obj_set_style_text_color(list,lv_color_hex(0xeaf4fc),LV_PART_SELECTED);
    lv_obj_set_style_bg_color(list,lv_color_hex(0x204f5e),LV_PART_SELECTED);
    lv_obj_set_style_border_color(list,lv_color_hex(0x3a5869),0);
    lv_obj_add_event_cb(o,p4SavedChanged,LV_EVENT_VALUE_CHANGED,nullptr);
  }
  auto *sheet=p4Panel(p4SavedPage,28,131,968,354,0x131f2b);
  p4SavedMessage=p4Label(sheet,"Reading saved history…",23,14,&lv_font_montserrat_20,0xeaf4fc);
  p4SavedPlot=lv_obj_create(sheet);lv_obj_remove_style_all(p4SavedPlot);
  lv_obj_set_pos(p4SavedPlot,20,60);lv_obj_set_size(p4SavedPlot,925,267);
  p4SavedUpper=p4Label(p4SavedPlot,"",0,1,&lv_font_montserrat_20,0xb9ccd9);
  p4SavedLower=p4Label(p4SavedPlot,"",0,212,&lv_font_montserrat_20,0xb9ccd9);
  p4SavedStartLabel=p4Label(p4SavedPlot,"",111,237,&lv_font_montserrat_20,0xb9ccd9);
  p4SavedEndLabel=p4Label(p4SavedPlot,"",701,237,&lv_font_montserrat_20,0xb9ccd9);
  p4SavedChart=lv_chart_create(p4SavedPlot);
  lv_obj_set_pos(p4SavedChart,105,5);lv_obj_set_size(p4SavedChart,807,223);
  lv_obj_set_style_pad_all(p4SavedChart,6,0);lv_obj_set_style_border_width(p4SavedChart,0,0);
  lv_obj_set_style_bg_opa(p4SavedChart,LV_OPA_TRANSP,0);
  lv_obj_set_style_line_color(p4SavedChart,lv_color_hex(0x334757),0);
  lv_obj_set_style_line_width(p4SavedChart,1,0);
  lv_obj_set_style_line_width(p4SavedChart,0,LV_PART_ITEMS);
  lv_obj_set_style_size(p4SavedChart,8,LV_PART_INDICATOR);
  lv_obj_set_style_radius(p4SavedChart,LV_RADIUS_CIRCLE,LV_PART_INDICATOR);
  lv_obj_clear_flag(p4SavedChart,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
  lv_chart_set_type(p4SavedChart,LV_CHART_TYPE_SCATTER);
  lv_chart_set_div_line_count(p4SavedChart,5,0);
  lv_chart_set_range(p4SavedChart,LV_CHART_AXIS_PRIMARY_X,0,P4_SAVED_SCALE);
  lv_chart_set_range(p4SavedChart,LV_CHART_AXIS_PRIMARY_Y,0,P4_SAVED_SCALE);
  p4SavedAverage=lv_chart_add_series(p4SavedChart,lv_color_hex(0xa9fff8),LV_CHART_AXIS_PRIMARY_Y);
  if(!p4SavedAverage){p4SavedBack(nullptr);return;}
  // LVGL 8.3 scatter does not free its built-in X buffer on deletion.
  p4SavedAverage->x_ext_buf_assigned=false;
  lv_chart_set_ext_x_array(p4SavedChart,p4SavedAverage,p4SavedX);
  lv_chart_set_ext_y_array(p4SavedChart,p4SavedAverage,p4SavedY);
  lv_obj_add_event_cb(p4SavedChart,p4SavedDraw,LV_EVENT_DRAW_PART_BEGIN,nullptr);
  auto *back=p4Panel(p4SavedPage,28,512,148,60,0x192b39);
  lv_obj_add_flag(back,LV_OBJ_FLAG_CLICKABLE);p4PressFeedback(back);lv_obj_add_event_cb(back,p4SavedBack,LV_EVENT_CLICKED,nullptr);
  lv_obj_center(p4Label(back,LV_SYMBOL_LEFT "  Back",0,0,&lv_font_montserrat_20,0xf3f9fe));
  p4SavedLegend=p4Label(p4SavedPage,"Dot: average   |   Bar: recorded range",245,531,&lv_font_montserrat_20,0xb9ccd9);
  p4SavedSession=p4Button(p4SavedPage,"View session chart",245,512,310,60,p4SavedOpenSession);
  p4SavedChanged(nullptr);
}
