// Display-task only. Trend chart over the high-resolution session trace
// (p4_trace.h): every genuine ECU update, with the ECU's own target as a second
// line where one exists. While open it asks the poller for its groups more often.
#include "p4_trace.h"
#include "live_focus.h"

// ---------------------------------------------------------------------------
// Trace storage: one PSRAM ring per channel, filled from the published snapshot.
static constexpr uint32_t P4_TRACE_CAPACITY=4096;  // ~55 min at fast updates
static P4TraceRing p4Trace[P4_CHANNELS];
static uint32_t p4TraceSeen[P4_CHANNELS],p4TraceGeneration,p4TraceAdmitted,p4TraceRevision,p4TraceLastPoll;
static bool p4TraceSession;
static constexpr int P4_PLOT=720;
static P4PlotPoint *p4ChartActualPlot,*p4ChartTargetPlot;  // PSRAM, with the trace
static bool p4TraceReady() { return p4Trace[0].capacity!=0; }
static void p4TraceBegin() {
  if(p4TraceReady())return;
  const size_t trace=sizeof(P4TracePoint)*P4_TRACE_CAPACITY*P4_CHANNELS;
  auto *memory=(uint8_t*)t1n_trace_alloc(trace+2*sizeof(P4PlotPoint)*P4_PLOT);
  if(!memory)return;
  auto *points=(P4TracePoint*)memory;
  for(int c=0;c<P4_CHANNELS;c++)p4Trace[c].bind(points+c*P4_TRACE_CAPACITY,P4_TRACE_CAPACITY);
  p4ChartActualPlot=(P4PlotPoint*)(memory+trace);p4ChartTargetPlot=p4ChartActualPlot+P4_PLOT;
}
static uint32_t p4TraceNow() { return p4TraceSession?millis()-p4TraceAdmitted:0; }
static void p4ChartDetailRefresh();
// Every 100 ms: copy each new ECU update (never a repeat of an old one) into its ring.
static void p4TraceTick(uint32_t now) {
  if(!p4TraceReady()||uint32_t(now-p4TraceLastPoll)<100)return;
  p4TraceLastPoll=now;
  const P4Snapshot s=p4ReadSnapshot();
  if(s.connected){
    if(!p4TraceSession||s.generation!=p4TraceGeneration||s.admittedAt!=p4TraceAdmitted){
      for(auto &ring:p4Trace)ring.clear();
      memset(p4TraceSeen,0,sizeof(p4TraceSeen));
      p4TraceGeneration=s.generation;p4TraceAdmitted=s.admittedAt;p4TraceSession=true;p4TraceRevision++;
    }
    // The idle target is the ECU's goal only while idling; it stays at the
    // warm-idle value (~680 rpm) when driving. Break its line unless stopped.
    const P4Metric &speed=s.metric[17];
    const bool stopped=speed.valid&&uint32_t(now-speed.updated)<10000&&speed.value<2.0f;
    if(!stopped&&p4Trace[P4_IDLE_TARGET].addBreak(now-s.admittedAt))p4TraceRevision++;
    for(int c=0;c<P4_CHANNELS;c++){
      const P4Metric &m=s.metric[c];
      if(c==P4_IDLE_TARGET&&!stopped)continue;
      if(!m.valid||m.updated==p4TraceSeen[c]||int32_t(m.updated-s.admittedAt)<0)continue;
      p4TraceSeen[c]=m.updated;
      if(p4Trace[c].add(m.updated-s.admittedAt,m.value))p4TraceRevision++;
    }
  }
  p4ChartDetailRefresh();
}

// ---------------------------------------------------------------------------
// Chart pairs and the live groups behind each channel (20_engine_dtc.ino).
static int p4ChartActualOf(int m) { return m==6?3:m==7?4:m==P4_MAF_TARGET?P4_MAF:m; }
static int p4ChartTargetOf(int m) { return m==3?6:m==4?7:m==16?P4_IDLE_TARGET:m==P4_MAF?P4_MAF_TARGET:-1; }
static const char *p4ChartTargetName(int c) { return c==P4_IDLE_TARGET?"Idle target":c==6?"Rail target":c==P4_MAF_TARGET?"Air-mass target":"Boost target"; }
static constexpr uint8_t P4_CHANNEL_GROUP[P4_CHANNELS]={0x10,0x12,0x13,0x12,0x12,0x13,0x30,0x30,0x10,0x12,0x12,0x13,0x10,0x18,0x18,0x28,0x10,0x10,0x28,0x28,0x28,0x10,0x22,0x13,0,0,0,0,0,0,0x10,0x30,0x30};  // transmission readings: no engine group
static constexpr uint32_t P4_CHART_WINDOWS[]={60000,300000,900000,0};  // 0 = whole session
static constexpr const char *P4_CHART_WINDOW_NAMES[]={"1 min","5 min","15 min","All"};
static constexpr int P4_CHART_WINDOW_COUNT=4, P4_CHART_W=900, P4_CHART_H=292;
static constexpr uint32_t P4_CHART_GAP=12000;  // longer silences break the line

static lv_obj_t *p4ChartOverlay,*p4ChartDetail,*p4ChartReading,*p4ChartTargetText,*p4ChartTime,*p4ChartStats,*p4ChartClose;
static lv_obj_t *p4ChartLive,*p4ChartMarker,*p4ChartEmpty,*p4ChartLegend;
static lv_obj_t *p4ChartWindowButton[P4_CHART_WINDOW_COUNT],*p4ChartYLabel[7],*p4ChartXLabel[5];
static lv_chart_series_t *p4ChartActualSeries,*p4ChartTargetSeries;
static lv_coord_t p4ChartAX[P4_PLOT],p4ChartAY[P4_PLOT],p4ChartTX[P4_PLOT],p4ChartTY[P4_PLOT];
static int p4ChartMetric=-1,p4ChartTarget=-1,p4ChartWindow=0;
static bool p4ChartPaused,p4ChartInspecting;
static uint32_t p4ChartEnd,p4ChartInspect,p4ChartDrawnRevision,p4ChartDrawnAt,p4ChartFocusAt;
static uint32_t p4ChartT0,p4ChartT1;
static float p4ChartYMin,p4ChartYMax;
static bool p4ChartForce;

static void p4ChartClock(uint32_t ms,char *out,size_t n) {
  const unsigned long s=ms/1000u;
  if(s>=3600)snprintf(out,n,"%lu:%02lu:%02lu",s/3600ul,(s/60ul)%60ul,s%60ul);
  else snprintf(out,n,"%02lu:%02lu",s/60ul,s%60ul);
}
static void p4ChartRange(uint32_t &t0,uint32_t &t1) {
  t1=p4ChartPaused?p4ChartEnd:p4TraceNow();
  const uint32_t w=P4_CHART_WINDOWS[p4ChartWindow];
  // Before a full window exists, show what there is from the session start.
  t0=w&&t1>w?t1-w:0;
  if(t1-t0<10000)t1=t0+10000;
}
static lv_coord_t p4ChartY(float shown) {
  const float f=(shown-p4ChartYMin)/(p4ChartYMax-p4ChartYMin);
  return lv_coord_t(lroundf((f<0?0:f>1?1:f)*1000));
}
static void p4ChartFill(const P4PlotPoint *plot,int n,lv_coord_t *x,lv_coord_t *y) {
  const uint64_t span=uint64_t(p4ChartT1-p4ChartT0);
  for(int i=0;i<P4_PLOT;i++){
    if(i>=n){x[i]=0;y[i]=LV_CHART_POINT_NONE;continue;}
    x[i]=lv_coord_t(uint64_t(plot[i].at-p4ChartT0)*1000/span);
    y[i]=isfinite(plot[i].value)?p4ChartY(p4American(p4ChartMetric,plot[i].value)):LV_CHART_POINT_NONE;
  }
}
static void p4ChartSigned(float delta,char *out,size_t n) {
  char number[24];p4Number(p4ChartMetric,fabsf(delta),number,sizeof(number));
  snprintf(out,n,"%s%s %s",delta<0?"-":"+",number,p4Units[p4ChartMetric]);
}
// Readout: the inspected sample, or the newest one while following live.
static void p4ChartReadout() {
  const P4TraceRing &ring=p4Trace[p4ChartMetric];
  char reading[48],target[96],time[64];
  P4TracePoint s{};bool have=false;
  if(ring.count){
    if(p4ChartInspecting){
      // Nearest sample in time to the touched point.
      uint32_t i=ring.lowerBound(p4ChartInspect);
      if(i>=ring.count)i=ring.count-1;
      else if(i>0&&p4ChartInspect-ring.get(i-1).at<ring.get(i).at-p4ChartInspect)i--;
      s=ring.get(i);
      have=s.at>=p4ChartT0&&s.at<=p4ChartT1;
    } else {s=ring.newest();have=true;}
  }
  if(!have){
    p4SetText(p4ChartReading,"--");p4SetText(p4ChartTargetText,"");
    p4SetText(p4ChartTime,ring.count?"No reading at this point":"Waiting for readings");
    p4Show(p4ChartMarker,false);return;
  }
  const float shown=p4American(p4ChartMetric,s.value);
  p4Format(p4ChartMetric,shown,reading,sizeof(reading));p4SetText(p4ChartReading,reading);
  target[0]=0;
  P4TracePoint t;
  const bool hasTarget=p4ChartTarget>=0&&p4TraceAtOrBefore(p4Trace[p4ChartTarget],s.at,t);
  if(hasTarget&&!isfinite(t.value))snprintf(target,sizeof(target),"%s: only applies when stopped",p4ChartTargetName(p4ChartTarget));
  else if(hasTarget){
    const float goal=p4American(p4ChartMetric,t.value);
    char value[32],delta[32];p4Format(p4ChartMetric,goal,value,sizeof(value));p4ChartSigned(shown-goal,delta,sizeof(delta));
    snprintf(target,sizeof(target),"%s %s   (%s)",p4ChartTargetName(p4ChartTarget),value,delta);
  } else if(p4ChartTarget>=0)snprintf(target,sizeof(target),"%s: not reported yet",p4ChartTargetName(p4ChartTarget));
  p4SetText(p4ChartTargetText,target);
  char clock[24];p4ChartClock(s.at,clock,sizeof(clock));
  const uint32_t now=p4TraceNow(),age=now>s.at?now-s.at:0;
  if(p4ChartInspecting)snprintf(time,sizeof(time),"At %s (%.1f s ago)",clock,age/1000.0);
  else snprintf(time,sizeof(time),"Latest, %.1f s ago",age/1000.0);
  p4SetText(p4ChartTime,time);
  if(p4ChartInspecting){
    const int x=88+int(uint64_t(s.at-p4ChartT0)*(P4_CHART_W-2)/(p4ChartT1-p4ChartT0));
    if(lv_obj_get_x(p4ChartMarker)!=x)lv_obj_set_x(p4ChartMarker,x);
  }
  p4Show(p4ChartMarker,p4ChartInspecting);
}
static void p4ChartAxes(float step,int intervals) {
  char text[24];
  const int decimals=step<0.1f?2:step<1?1:0;
  for(int k=0;k<7;k++){
    if(k>intervals){p4Show(p4ChartYLabel[k],false);continue;}
    snprintf(text,sizeof(text),"%.*f",decimals,double(p4ChartYMin+step*k));
    p4SetText(p4ChartYLabel[k],text);
    lv_obj_set_y(p4ChartYLabel[k],136+P4_CHART_H-(P4_CHART_H*k)/intervals-9);
    p4Show(p4ChartYLabel[k],true);
  }
  lv_chart_set_div_line_count(p4ChartDetail,intervals+1,5);
  for(int k=0;k<5;k++){
    const uint32_t t=p4ChartT0+uint32_t(uint64_t(p4ChartT1-p4ChartT0)*k/4);
    if(k==4&&!p4ChartPaused)snprintf(text,sizeof(text),"now");
    else p4ChartClock(t,text,sizeof(text));
    p4SetText(p4ChartXLabel[k],text);
  }
}
static void p4ChartFocus(uint32_t now) {
  if(p4ChartFocusAt&&uint32_t(now-p4ChartFocusAt)<1000)return;
  p4ChartFocusAt=now?now:1;
  liveFocusRequest(P4_CHANNEL_GROUP[p4ChartMetric],p4ChartTarget>=0?P4_CHANNEL_GROUP[p4ChartTarget]:0,now+5000);
}
static void p4ChartDetailRefresh() {
  if(!p4ChartOverlay)return;
  const uint32_t ms=millis();
  p4ChartFocus(ms);
  const bool changed=p4ChartDrawnRevision!=p4TraceRevision;
  const bool due=!p4ChartPaused&&uint32_t(ms-p4ChartDrawnAt)>=1000;
  if(!p4ChartForce&&!((changed||due)&&uint32_t(ms-p4ChartDrawnAt)>=250))return;
  p4ChartForce=false;p4ChartDrawnRevision=p4TraceRevision;p4ChartDrawnAt=ms;
  if(!p4TraceReady()){p4SetText(p4ChartEmpty,"Detailed history needs PSRAM, which is unavailable.");p4Show(p4ChartEmpty,true);return;}
  p4ChartRange(p4ChartT0,p4ChartT1);
  P4TraceStats a,t{};
  const int na=p4TracePlot(p4Trace[p4ChartMetric],p4ChartT0,p4ChartT1,P4_CHART_GAP,p4ChartActualPlot,P4_PLOT,&a);
  const int nt=p4ChartTarget>=0?p4TracePlot(p4Trace[p4ChartTarget],p4ChartT0,p4ChartT1,P4_CHART_GAP,p4ChartTargetPlot,P4_PLOT,&t):0;
  float lo=INFINITY,hi=-INFINITY;
  if(a.count){lo=p4American(p4ChartMetric,a.low);hi=p4American(p4ChartMetric,a.high);}
  if(t.count){lo=fminf(lo,p4American(p4ChartMetric,t.low));hi=fmaxf(hi,p4American(p4ChartMetric,t.high));}
  float step;int intervals;
  p4NiceAxis(lo,hi,p4ChartYMin,p4ChartYMax,step,intervals);
  p4ChartFill(p4ChartActualPlot,na,p4ChartAX,p4ChartAY);
  p4ChartFill(p4ChartTargetPlot,nt,p4ChartTX,p4ChartTY);
  // Dots on every point while sparse, so the real sample spacing is visible.
  const lv_coord_t dot=na+nt<=200?6:0;
  if(lv_obj_get_style_width(p4ChartDetail,LV_PART_INDICATOR)!=dot){
    lv_obj_set_style_width(p4ChartDetail,dot,LV_PART_INDICATOR);lv_obj_set_style_height(p4ChartDetail,dot,LV_PART_INDICATOR);
  }
  p4ChartAxes(step,intervals);
  char stats[160];
  if(a.count){
    char low[24],mean[24],high[24],swing[24];
    const float l=p4American(p4ChartMetric,a.low),h=p4American(p4ChartMetric,a.high);
    p4Number(p4ChartMetric,l,low,sizeof(low));p4Number(p4ChartMetric,p4American(p4ChartMetric,a.mean),mean,sizeof(mean));
    p4Number(p4ChartMetric,h,high,sizeof(high));p4Number(p4ChartMetric,h-l,swing,sizeof(swing));
    int len=snprintf(stats,sizeof(stats),"Min %s   Avg %s   Max %s   Swing %s %s",low,mean,high,swing,p4Units[p4ChartMetric]);
    if(a.count>1&&len>0&&len<int(sizeof(stats)))snprintf(stats+len,sizeof(stats)-len,"     %lu readings, every %.1f s",(unsigned long)a.count,a.interval/1000.0);
  } else snprintf(stats,sizeof(stats),"No readings in this window");
  p4SetText(p4ChartStats,stats);
  p4Show(p4ChartEmpty,!a.count&&!t.count);
  if(!a.count&&!t.count)p4SetText(p4ChartEmpty,p4TraceSession?"No readings in this window yet":"Connect to the engine to start recording");
  p4Show(p4ChartLive,p4ChartPaused);
  for(int i=0;i<P4_CHART_WINDOW_COUNT;i++)p4Check(p4ChartWindowButton[i],i==p4ChartWindow);
  p4ChartReadout();
  lv_chart_refresh(p4ChartDetail);
}
static void p4ChartTouch(lv_event_t *) {
  lv_indev_t *indev=lv_indev_get_act(); if(!indev||p4ChartT1<=p4ChartT0)return;
  lv_area_t area;lv_obj_get_content_coords(p4ChartDetail,&area);
  lv_point_t point{};lv_indev_get_point(indev,&point);
  if(area.x2<=area.x1)return;
  const int px=point.x<area.x1?area.x1:point.x>area.x2?area.x2:point.x;
  if(!p4ChartPaused){p4ChartPaused=true;p4ChartEnd=p4ChartT1;}
  p4ChartInspecting=true;
  p4ChartInspect=p4ChartT0+uint32_t(uint64_t(p4ChartT1-p4ChartT0)*(px-area.x1)/(area.x2-area.x1));
  p4ChartForce=true;p4ChartDetailRefresh();
}
static void p4ChartLiveClicked(lv_event_t *) { p4ChartPaused=false;p4ChartInspecting=false;p4ChartForce=true;p4ChartDetailRefresh(); }
static void p4ChartWindowClicked(lv_event_t *event) {
  const int w=(int)(intptr_t)lv_event_get_user_data(event);
  if(w<0||w>=P4_CHART_WINDOW_COUNT||p4Swiping())return;
  p4ChartWindow=w;
  // A paused view keeps its end time; the inspected sample stays if still inside.
  p4ChartForce=true;p4ChartDetailRefresh();
}
static void p4ChartDetailClose(lv_event_t *) {
  if(!p4ChartOverlay)return;
  lv_obj_del(p4ChartOverlay);p4ChartOverlay=nullptr;p4ChartMetric=-1;p4ChartTarget=-1;
  liveFocusRequest(0,0,0);
}
static void p4ChartDetailOpen(int metric) {
  if(p4ChartOverlay||metric<0||metric>=P4_METRICS)return;
  const P4Palette &pal=p4Pal();
  p4ChartMetric=p4ChartActualOf(metric);p4ChartTarget=p4ChartTargetOf(p4ChartMetric);
  p4ChartPaused=p4ChartInspecting=false;p4ChartForce=true;p4ChartFocusAt=0;
  p4ChartOverlay=p4Card(lv_scr_act(),0,60,1024,540,&p4StyleScreen);
  lv_obj_add_flag(p4ChartOverlay,LV_OBJ_FLAG_CLICKABLE);
  p4Text(p4ChartOverlay,p4Names[p4ChartMetric],24,14,&lv_font_montserrat_28);
  for(int i=0;i<P4_CHART_WINDOW_COUNT;i++)
    p4ChartWindowButton[i]=p4Button(p4ChartOverlay,P4_CHART_WINDOW_NAMES[i],452+i*104,8,96,52,p4ChartWindowClicked,(void*)(intptr_t)i);
  p4ChartClose=p4Button(p4ChartOverlay,LV_SYMBOL_LEFT "  Back",872,8,128,52,p4ChartDetailClose);
  p4ChartReading=p4Text(p4ChartOverlay,"--",24,60,&lv_font_montserrat_36);
  p4ChartTargetText=p4Text(p4ChartOverlay,"",24,104,&lv_font_montserrat_20);
  lv_obj_set_style_text_color(p4ChartTargetText,lv_color_hex(P4_TARGET_COLOR),0);
  p4ChartTime=p4Text(p4ChartOverlay,"",420,72,&lv_font_montserrat_20,&p4StyleMuted);
  p4ChartLive=p4Button(p4ChartOverlay,LV_SYMBOL_PLAY "  Live",872,70,128,52,p4ChartLiveClicked);
  lv_obj_add_flag(p4ChartLive,LV_OBJ_FLAG_HIDDEN);

  p4ChartDetail=lv_chart_create(p4ChartOverlay);
  lv_obj_set_pos(p4ChartDetail,88,136);lv_obj_set_size(p4ChartDetail,P4_CHART_W,P4_CHART_H);
  lv_obj_clear_flag(p4ChartDetail,LV_OBJ_FLAG_SCROLLABLE);lv_obj_add_flag(p4ChartDetail,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_pad_all(p4ChartDetail,0,0);
  lv_obj_set_style_bg_color(p4ChartDetail,lv_color_hex(pal.card),0);
  lv_obj_set_style_border_color(p4ChartDetail,lv_color_hex(pal.border),0);lv_obj_set_style_border_width(p4ChartDetail,1,0);
  lv_obj_set_style_radius(p4ChartDetail,0,0);
  lv_obj_set_style_line_color(p4ChartDetail,lv_color_hex(pal.border),LV_PART_MAIN);
  lv_obj_set_style_line_width(p4ChartDetail,1,LV_PART_MAIN);
  lv_obj_set_style_line_width(p4ChartDetail,2,LV_PART_ITEMS);
  lv_obj_set_style_width(p4ChartDetail,0,LV_PART_INDICATOR);lv_obj_set_style_height(p4ChartDetail,0,LV_PART_INDICATOR);
  lv_chart_set_type(p4ChartDetail,LV_CHART_TYPE_SCATTER);
  lv_chart_set_point_count(p4ChartDetail,P4_PLOT);
  lv_chart_set_range(p4ChartDetail,LV_CHART_AXIS_PRIMARY_X,0,1000);
  lv_chart_set_range(p4ChartDetail,LV_CHART_AXIS_PRIMARY_Y,0,1000);
  // Target first, so the actual line is drawn on top of it.
  p4ChartTargetSeries=lv_chart_add_series(p4ChartDetail,lv_color_hex(P4_TARGET_COLOR),LV_CHART_AXIS_PRIMARY_Y);
  p4ChartActualSeries=lv_chart_add_series(p4ChartDetail,lv_color_hex(pal.accent),LV_CHART_AXIS_PRIMARY_Y);
  // LVGL 8.3 allocates scatter X data but does not release it in the
  // destructor. Adopt fixed caller-owned arrays so reopen stays bounded.
  for(lv_chart_series_t *series:{p4ChartTargetSeries,p4ChartActualSeries})series->x_ext_buf_assigned=false;
  lv_chart_set_ext_x_array(p4ChartDetail,p4ChartActualSeries,p4ChartAX);lv_chart_set_ext_y_array(p4ChartDetail,p4ChartActualSeries,p4ChartAY);
  lv_chart_set_ext_x_array(p4ChartDetail,p4ChartTargetSeries,p4ChartTX);lv_chart_set_ext_y_array(p4ChartDetail,p4ChartTargetSeries,p4ChartTY);
  lv_obj_add_event_cb(p4ChartDetail,p4ChartTouch,LV_EVENT_PRESSING,nullptr);
  lv_obj_add_event_cb(p4ChartDetail,p4ChartTouch,LV_EVENT_PRESSED,nullptr);

  for(int k=0;k<7;k++){
    p4ChartYLabel[k]=p4Text(p4ChartOverlay,"",4,0,&lv_font_montserrat_14,&p4StyleMuted);
    lv_obj_set_width(p4ChartYLabel[k],76);lv_obj_set_style_text_align(p4ChartYLabel[k],LV_TEXT_ALIGN_RIGHT,0);
  }
  for(int k=0;k<5;k++){
    p4ChartXLabel[k]=p4Text(p4ChartOverlay,"",88+(P4_CHART_W*k)/4-40,434,&lv_font_montserrat_14,&p4StyleMuted);
    lv_obj_set_width(p4ChartXLabel[k],80);
    lv_obj_set_style_text_align(p4ChartXLabel[k],k==0?LV_TEXT_ALIGN_LEFT:k==4?LV_TEXT_ALIGN_RIGHT:LV_TEXT_ALIGN_CENTER,0);
  }
  lv_obj_set_x(p4ChartXLabel[0],88);lv_obj_set_x(p4ChartXLabel[4],88+P4_CHART_W-80);
  p4ChartMarker=lv_obj_create(p4ChartOverlay);
  lv_obj_remove_style_all(p4ChartMarker);
  lv_obj_clear_flag(p4ChartMarker,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(p4ChartMarker,LV_OBJ_FLAG_HIDDEN|LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_set_size(p4ChartMarker,2,P4_CHART_H-2);lv_obj_set_y(p4ChartMarker,137);
  lv_obj_set_style_bg_color(p4ChartMarker,lv_color_hex(pal.text),0);lv_obj_set_style_bg_opa(p4ChartMarker,LV_OPA_COVER,0);
  p4ChartEmpty=p4Text(p4ChartOverlay,"",0,0,&lv_font_montserrat_20,&p4StyleMuted);
  lv_obj_align(p4ChartEmpty,LV_ALIGN_TOP_MID,44,270);lv_obj_add_flag(p4ChartEmpty,LV_OBJ_FLAG_HIDDEN);

  p4ChartStats=p4Text(p4ChartOverlay,"",24,462,&lv_font_montserrat_20);
  char legend[96];
  if(p4ChartTarget>=0)snprintf(legend,sizeof(legend),"#%06lx " LV_SYMBOL_MINUS " Actual#    #%06lx " LV_SYMBOL_MINUS " %s%s#",
    (unsigned long)pal.accent,(unsigned long)P4_TARGET_COLOR,p4ChartTargetName(p4ChartTarget),
    p4ChartTarget==P4_IDLE_TARGET?" (while stopped)":"");
  else snprintf(legend,sizeof(legend),"#%06lx " LV_SYMBOL_MINUS " %s#",(unsigned long)pal.accent,p4Names[p4ChartMetric]);
  p4ChartLegend=p4Text(p4ChartOverlay,legend,24,500,&lv_font_montserrat_14,&p4StyleMuted);
  lv_label_set_recolor(p4ChartLegend,true);
  p4Text(p4ChartOverlay,"Drag on the chart to inspect.  Faster ECU updates while this chart is open.",360,500,&lv_font_montserrat_14,&p4StyleMuted);
  p4ChartDetailRefresh();
}
