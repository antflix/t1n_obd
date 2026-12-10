#pragma once
// High-resolution session trace: one entry per genuine ECU update, stamped in
// milliseconds since the session was admitted. Nothing is interpolated or
// invented; the chart only thins points it cannot draw, keeping each bin's
// minimum and maximum so short oscillations stay visible on long windows.
#include <stdint.h>
#include <math.h>

struct P4TracePoint { uint32_t at; float value; };

struct P4TraceRing {
  P4TracePoint *p=nullptr; uint32_t capacity=0,head=0,count=0;
  void bind(P4TracePoint *memory,uint32_t size) { p=memory; capacity=memory?size:0; clear(); }
  void clear() { head=count=0; }
  // Times must not go backwards; a repeat of the newest time is the same update.
  bool add(uint32_t at,float value) {
    if(!capacity||!isfinite(value))return false;
    if(count&&at<=newest().at)return false;
    p[head]={at,value}; head=(head+1)%capacity; if(count<capacity)count++;
    return true;
  }
  // Marks that the value stopped applying (for example an idle target while
  // driving). Stored as a NAN entry; consecutive breaks collapse into one.
  bool addBreak(uint32_t at) {
    if(!capacity||!count||!isfinite(newest().value))return false;
    if(at<=newest().at)at=newest().at+1;
    p[head]={at,NAN}; head=(head+1)%capacity; if(count<capacity)count++;
    return true;
  }
  const P4TracePoint &get(uint32_t i) const { return p[(head+capacity-count+i)%capacity]; }  // 0 = oldest
  const P4TracePoint &newest() const { return get(count-1); }
  // First index whose time is >= t (count if none).
  uint32_t lowerBound(uint32_t t) const {
    uint32_t lo=0,hi=count;
    while(lo<hi){const uint32_t mid=(lo+hi)/2; if(get(mid).at<t)lo=mid+1; else hi=mid;}
    return lo;
  }
};

struct P4PlotPoint { uint32_t at; float value; };  // NAN value = break the line here

struct P4TraceStats { uint32_t count; float low,high,mean; uint32_t interval; };

// Samples with t0 <= at <= t1. Raw when they fit, else per-bin min/max in time
// order. A NAN break separates samples more than gapMs apart, and stands in
// for each stored break entry. Stats count real samples only.
inline int p4TracePlot(const P4TraceRing &ring,uint32_t t0,uint32_t t1,uint32_t gapMs,P4PlotPoint *out,int capacity,P4TraceStats *stats=nullptr) {
  if(stats)*stats={0,NAN,NAN,NAN,0};
  if(!ring.count||t1<t0||capacity<4)return 0;
  const uint32_t first=ring.lowerBound(t0),last=ring.lowerBound(t1+1);
  const uint32_t n=last>first?last-first:0;
  if(!n)return 0;
  if(stats){
    double sum=0; float lo=INFINITY,hi=-INFINITY; uint32_t real=0,firstAt=0,lastAt=0;
    for(uint32_t i=first;i<last;i++){
      const P4TracePoint &s=ring.get(i);
      if(!isfinite(s.value))continue;
      if(!real)firstAt=s.at;
      lastAt=s.at;real++;sum+=s.value;
      if(s.value<lo)lo=s.value;
      if(s.value>hi)hi=s.value;
    }
    if(real){stats->count=real;stats->low=lo;stats->high=hi;stats->mean=float(sum/real);}
    stats->interval=real>1?(lastAt-firstAt)/(real-1):0;
  }
  int used=0;
  auto push=[&](uint32_t at,float value){
    if(!isfinite(value)&&(!used||!isfinite(out[used-1].value)))return;  // no leading or doubled breaks
    if(used<capacity)out[used++]={at,value};
  };
  // Every sample, plus room for a break before each, fits: draw them all.
  if(n*2<=uint32_t(capacity)){
    for(uint32_t i=first;i<last;i++){
      const P4TracePoint &s=ring.get(i);
      if(i>first&&s.at-ring.get(i-1).at>gapMs)push(s.at,NAN);
      push(s.at,s.value);
    }
    return used;
  }
  const uint32_t bins=uint32_t(capacity)/3,span=t1-t0+1;
  uint32_t bin=UINT32_MAX; P4TracePoint lo{},hi{}; bool open=false;
  auto flush=[&](){
    if(!open)return;
    if(lo.at==hi.at)push(lo.at,lo.value);
    else if(lo.at<hi.at){push(lo.at,lo.value);push(hi.at,hi.value);}
    else {push(hi.at,hi.value);push(lo.at,lo.value);}
    open=false;
  };
  for(uint32_t i=first;i<last;i++){
    const P4TracePoint &s=ring.get(i);
    const uint32_t b=uint32_t(uint64_t(s.at-t0)*bins/span);
    if(!isfinite(s.value)){flush();push(s.at,NAN);bin=UINT32_MAX;continue;}
    if(i>first&&s.at-ring.get(i-1).at>gapMs){flush();push(s.at,NAN);bin=UINT32_MAX;}
    if(b!=bin){flush();bin=b;lo=hi=s;open=true;continue;}
    if(s.value<lo.value)lo=s;
    if(s.value>hi.value)hi=s;
  }
  flush();
  return used;
}

// Nearest sample at or before t, for reading a target alongside an actual.
inline bool p4TraceAtOrBefore(const P4TraceRing &ring,uint32_t t,P4TracePoint &out) {
  const uint32_t i=ring.lowerBound(t+1);
  if(!i)return false;
  out=ring.get(i-1); return true;
}

// A readable axis: 3-6 intervals on a 1/2/2.5/5 x 10^n step that covers lo..hi.
inline void p4NiceAxis(float lo,float hi,float &min,float &max,float &step,int &intervals) {
  if(!isfinite(lo)||!isfinite(hi)){lo=0;hi=1;}
  if(hi<lo){const float t=lo;lo=hi;hi=t;}
  float range=hi-lo;
  if(range<1e-6f){const float pad=fabsf(lo)>1?fabsf(lo)*0.01f:1.0f;lo-=pad;hi+=pad;range=hi-lo;}
  const float raw=range/4;
  const float magnitude=powf(10.0f,floorf(log10f(raw)));
  const float steps[]={1,2,2.5f,5,10};
  step=magnitude*10;
  for(float s:steps)if(magnitude*s>=raw){step=magnitude*s;break;}
  min=floorf(lo/step)*step; max=ceilf(hi/step)*step;
  if(max-min<step){max=min+step;}
  intervals=int(lroundf((max-min)/step));
  while(intervals>6){step*=2;min=floorf(lo/step)*step;max=ceilf(hi/step)*step;intervals=int(lroundf((max-min)/step));}
  if(intervals<1)intervals=1;
}
