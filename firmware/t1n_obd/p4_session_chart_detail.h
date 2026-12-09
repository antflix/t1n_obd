// Display-task only. The LVGL XY chart plots the same retained samples exported to CSV.
static lv_obj_t *p4ChartOverlay,*p4ChartDetail,*p4ChartReading,*p4ChartTime,*p4ChartMin,*p4ChartMax,*p4ChartDuration,*p4ChartClose;
static lv_chart_series_t *p4ChartDetailSeries;
static lv_obj_t *p4ChartMarker;
static lv_coord_t p4ChartX[P4_POINTS],p4ChartY[P4_POINTS];
static int p4ChartMetric=-1,p4ChartPick=-1;
static uint32_t p4ChartRevision,p4ChartGeneration,p4ChartTarget;
static bool p4ChartInspecting;
static constexpr int p4ChartScale=1000;

// LVGL 8.3's chart cursor setters invalidate the entire chart. A plain
// non-clickable widget lets LVGL move just the old/new two-pixel strips.
static void p4ChartMoveMarker(int n) {
  if(n<0||n>=p4HistoryCount||p4ChartY[n]==LV_CHART_POINT_NONE) {
    if(!lv_obj_has_flag(p4ChartMarker,LV_OBJ_FLAG_HIDDEN))lv_obj_add_flag(p4ChartMarker,LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_update_layout(p4ChartDetail);
  lv_point_t point;
  lv_chart_get_point_pos_by_id(p4ChartDetail,p4ChartDetailSeries,n,&point);
  lv_area_t chart,plot,parent;
  lv_obj_get_coords(p4ChartDetail,&chart);
  lv_obj_get_content_coords(p4ChartDetail,&plot);
  lv_obj_get_content_coords(p4ChartOverlay,&parent);
  int x=chart.x1+point.x-1;
  if(x<plot.x1)x=plot.x1;
  if(x>=plot.x2)x=plot.x2-1;
  const int y=plot.y1-parent.y1,h=plot.y2-plot.y1+1;
  x-=parent.x1;
  if(lv_obj_get_style_height(p4ChartMarker,LV_PART_MAIN)!=h)lv_obj_set_height(p4ChartMarker,h);
  if(lv_obj_get_style_x(p4ChartMarker,LV_PART_MAIN)!=x||lv_obj_get_style_y(p4ChartMarker,LV_PART_MAIN)!=y)
    lv_obj_set_pos(p4ChartMarker,x,y);
  if(lv_obj_has_flag(p4ChartMarker,LV_OBJ_FLAG_HIDDEN))lv_obj_clear_flag(p4ChartMarker,LV_OBJ_FLAG_HIDDEN);
}
static void p4ChartSetReading() {
  char reading[44],time[56];
  const int n=p4ChartPick;
  p4ChartMoveMarker(n);
  if(n<0 || n>=p4HistoryCount) {
    p4SetText(p4ChartReading,"No readings yet");
    p4SetText(p4ChartTime,"Connect to start a session");
    return;
  }
  const float value=p4History[n][p4ChartMetric];
  if(isfinite(value))p4Format(p4ChartMetric,value,reading,sizeof(reading));
  else snprintf(reading,sizeof(reading),"No reading");
  const unsigned long sec=p4HistoryElapsed[n]/1000u;
  snprintf(time,sizeof(time),"%02lu:%02lu:%02lu into session",sec/3600ul,(sec/60ul)%60ul,sec%60ul);
  p4SetText(p4ChartReading,reading);p4SetText(p4ChartTime,time);
}
static int p4ChartNearest(uint32_t target){
  uint32_t dist=UINT32_MAX;int best=-1;
  for(int n=0;n<p4HistoryCount;n++){
    const uint32_t time=p4HistoryElapsed[n],d=time>target?time-target:target-time;
    if(d<dist){dist=d;best=n;}
  }
  return best;
}
static void p4ChartDetailRefresh(){
  if(!p4ChartOverlay||p4ChartRevision==p4HistoryRevision)return;
  p4ChartRevision=p4HistoryRevision;
  if(p4ChartGeneration!=p4HistoryGeneration){p4ChartGeneration=p4HistoryGeneration;p4ChartInspecting=false;}
  char low[38]="--",high[38]="--",duration[38];
  float lo=INFINITY,hi=-INFINITY;
  for(int n=0;n<p4HistoryCount;n++){
    const float v=p4History[n][p4ChartMetric];
    if(isfinite(v)){if(v<lo)lo=v;if(v>hi)hi=v;}
  }
  if(isfinite(lo)){p4Format(p4ChartMetric,lo,low,sizeof(low));p4Format(p4ChartMetric,hi,high,sizeof(high));}
  p4SetText(p4ChartMin,low);p4SetText(p4ChartMax,high);
  const uint32_t elapsed=p4HistoryCount?p4HistoryElapsed[p4HistoryCount-1]:0;
  const unsigned long sec=elapsed/1000u;
  snprintf(duration,sizeof(duration),"%02lu:%02lu:%02lu",sec/3600ul,(sec/60ul)%60ul,sec%60ul);
  p4SetText(p4ChartDuration,duration);
  lv_coord_t *x=lv_chart_get_x_array(p4ChartDetail,p4ChartDetailSeries);
  lv_coord_t *y=lv_chart_get_y_array(p4ChartDetail,p4ChartDetailSeries);
  for(int n=0;n<P4_POINTS;n++){
    x[n]=n<p4HistoryCount&&elapsed?(uint64_t(p4HistoryElapsed[n])*p4ChartScale)/elapsed:0;
    const float v=n<p4HistoryCount?p4History[n][p4ChartMetric]:NAN;
    const double span=double(hi)-lo;
    y[n]=!isfinite(v)?LV_CHART_POINT_NONE:span<0.0001?500:30+int((double(v)-lo)*940/span);
  }
  p4ChartPick=p4ChartInspecting?p4ChartNearest(p4ChartTarget):int(p4HistoryCount)-1;
  p4ChartSetReading();
  lv_chart_refresh(p4ChartDetail);
}
static void p4ChartSelect(unsigned fraction){
  if(!p4ChartOverlay||!p4HistoryCount)return;
  if(fraction>p4ChartScale)fraction=p4ChartScale;
  const uint32_t target=uint64_t(p4HistoryElapsed[p4HistoryCount-1])*fraction/p4ChartScale;
  const int best=p4ChartNearest(target);
  if(best<0)return;
  p4ChartInspecting=true;p4ChartTarget=p4HistoryElapsed[best];
  if(best==p4ChartPick)return;
  p4ChartPick=best;
  p4ChartSetReading();
}
// The stock scatter widget draws line segments, but a lone valid reading
// between gaps has no line. Draw just those isolated sample markers.
static void p4ChartDrawIsolated(lv_event_t *event){
  lv_draw_ctx_t *ctx=lv_event_get_draw_ctx(event);if(!ctx)return;
  lv_area_t area;lv_obj_get_coords(p4ChartDetail,&area);
  lv_draw_rect_dsc_t dsc;lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color=lv_color_hex(0x42c3df);dsc.bg_opa=LV_OPA_COVER;dsc.radius=LV_RADIUS_CIRCLE;
  for(int n=0;n<p4HistoryCount;n++){
    if(p4ChartY[n]==LV_CHART_POINT_NONE ||
      (n>0&&p4ChartY[n-1]!=LV_CHART_POINT_NONE) ||
      (n+1<p4HistoryCount&&p4ChartY[n+1]!=LV_CHART_POINT_NONE))continue;
    lv_point_t p;lv_chart_get_point_pos_by_id(p4ChartDetail,p4ChartDetailSeries,n,&p);
    const int x=area.x1+p.x,y=area.y1+p.y;
    const lv_area_t dot={lv_coord_t(x-3),lv_coord_t(y-3),lv_coord_t(x+3),lv_coord_t(y+3)};
    lv_draw_rect(ctx,&dsc,&dot);
  }
}
static void p4ChartTouch(lv_event_t *){
  lv_indev_t *indev=lv_indev_get_act(); if(!indev)return;
  lv_area_t area;lv_obj_get_content_coords(p4ChartDetail,&area);
  lv_point_t point{};lv_indev_get_point(indev,&point);
  if(area.x2<=area.x1)return;
  const int px=point.x<area.x1?area.x1:point.x>area.x2?area.x2:point.x;
  p4ChartSelect(unsigned(px-area.x1)*p4ChartScale/(area.x2-area.x1));
}
static void p4ChartDetailClose(lv_event_t *){
  if(!p4ChartOverlay)return;
  lv_obj_del(p4ChartOverlay);p4ChartOverlay=nullptr;p4ChartMetric=-1;
}
static void p4ChartDetailOpen(int metric){
  if(p4ChartOverlay||metric<0||metric>=P4_METRICS)return;
  p4ChartMetric=metric;p4ChartPick=-1;p4ChartInspecting=false;p4ChartRevision=~p4HistoryRevision;
  p4ChartOverlay=p4Panel(lv_scr_act(),0,70,1024,530,0x08131e);
  lv_obj_set_style_radius(p4ChartOverlay,0,0);lv_obj_set_style_border_width(p4ChartOverlay,0,0);
  lv_obj_add_flag(p4ChartOverlay,LV_OBJ_FLAG_CLICKABLE);
  p4Label(p4ChartOverlay,p4Names[metric],26,20,&lv_font_montserrat_24,0xeaf3f8);
  p4ChartReading=p4Label(p4ChartOverlay,"",27,62,&lv_font_montserrat_28,0x6be0ee);
  p4ChartTime=p4Label(p4ChartOverlay,"",28,104,&lv_font_montserrat_14,0xa4bacb);
  p4ChartClose=p4CsvAction(p4ChartOverlay,"Back",826,18,170,56,p4ChartDetailClose);
  p4ChartDetail=lv_chart_create(p4ChartOverlay);
  if(!p4ChartDetail){p4ChartDetailClose(nullptr);return;}
  lv_obj_set_pos(p4ChartDetail,143,155);lv_obj_set_size(p4ChartDetail,835,252);
  lv_obj_clear_flag(p4ChartDetail,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(p4ChartDetail,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_pad_all(p4ChartDetail,4,0);
  lv_obj_set_style_bg_color(p4ChartDetail,lv_color_hex(0x101f2c),0);
  lv_obj_set_style_border_width(p4ChartDetail,0,0);lv_obj_set_style_radius(p4ChartDetail,8,0);
  lv_obj_set_style_line_color(p4ChartDetail,lv_color_hex(0x2c4254),LV_PART_MAIN);
  lv_obj_set_style_line_width(p4ChartDetail,1,LV_PART_MAIN);
  lv_obj_set_style_line_width(p4ChartDetail,3,LV_PART_ITEMS);
  lv_obj_set_style_size(p4ChartDetail,0,LV_PART_INDICATOR);
  lv_chart_set_type(p4ChartDetail,LV_CHART_TYPE_SCATTER);
  lv_chart_set_point_count(p4ChartDetail,P4_POINTS);
  lv_chart_set_range(p4ChartDetail,LV_CHART_AXIS_PRIMARY_X,0,p4ChartScale);
  lv_chart_set_range(p4ChartDetail,LV_CHART_AXIS_PRIMARY_Y,0,p4ChartScale);
  lv_chart_set_div_line_count(p4ChartDetail,5,5);
  p4ChartDetailSeries=lv_chart_add_series(p4ChartDetail,lv_color_hex(0x42c3df),LV_CHART_AXIS_PRIMARY_Y);
  if(!p4ChartDetailSeries){p4ChartDetailClose(nullptr);return;}
  // LVGL 8.3 allocates scatter X data but does not release it in the
  // destructor. Adopt fixed caller-owned arrays so reopen stays bounded.
  p4ChartDetailSeries->x_ext_buf_assigned=false;
  lv_chart_set_ext_x_array(p4ChartDetail,p4ChartDetailSeries,p4ChartX);
  lv_chart_set_ext_y_array(p4ChartDetail,p4ChartDetailSeries,p4ChartY);
  p4ChartMarker=lv_obj_create(p4ChartOverlay);
  if(!p4ChartMarker){p4ChartDetailClose(nullptr);return;}
  lv_obj_remove_style_all(p4ChartMarker);
  lv_obj_clear_flag(p4ChartMarker,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(p4ChartMarker,LV_OBJ_FLAG_HIDDEN|LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_set_width(p4ChartMarker,2);
  lv_obj_set_style_bg_color(p4ChartMarker,lv_color_hex(0xc4f0f5),LV_PART_MAIN);
  lv_obj_set_style_bg_opa(p4ChartMarker,LV_OPA_COVER,LV_PART_MAIN);
  lv_obj_add_event_cb(p4ChartDetail,p4ChartTouch,LV_EVENT_PRESSING,nullptr);
  lv_obj_add_event_cb(p4ChartDetail,p4ChartTouch,LV_EVENT_PRESSED,nullptr);
  lv_obj_add_event_cb(p4ChartDetail,p4ChartDrawIsolated,LV_EVENT_DRAW_POST,nullptr);
  p4Label(p4ChartOverlay,"HIGH",28,146,&lv_font_montserrat_14,0xa4bacb);
  p4ChartMax=p4Label(p4ChartOverlay,"",28,165,&lv_font_montserrat_14,0xeaf3f8);
  p4Label(p4ChartOverlay,"LOW",28,366,&lv_font_montserrat_14,0xa4bacb);
  p4ChartMin=p4Label(p4ChartOverlay,"",28,385,&lv_font_montserrat_14,0xeaf3f8);
  p4Label(p4ChartOverlay,"00:00:00",149,417,&lv_font_montserrat_14,0xa4bacb);
  p4ChartDuration=p4Label(p4ChartOverlay,"",888,417,&lv_font_montserrat_14,0xa4bacb);
  p4Label(p4ChartOverlay,"Touch or drag along the chart to inspect a sample.",149,463,&lv_font_montserrat_14,0xa4bacb);
  p4ChartDetailRefresh();
}
