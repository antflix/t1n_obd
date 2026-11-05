#pragma once
#include <stdint.h>
#include <math.h>

// Fixed-size state, independent of displays, SD history and the selected ECU.
// These are the existing dashboard's engineering limits, not ECU fault limits.
struct CriticalRule {
  const char *id, *label, *unit, *action;
  double low, high, hysteresis;
  uint32_t debounceMs;
};
struct CriticalState {
  bool active=false, acknowledged=false, fresh=false, pending=false;
  double value=0;
  uint32_t sampleMs=0, pendingMs=0, generation=0;
  void observe(const CriticalRule &rule,double reading,uint32_t sample,
               bool valid,uint32_t now) {
    fresh=valid&&isfinite(reading)&&(uint32_t)(now-sample)<=24000;
    if(!fresh){pending=false;return;} // Never resolve an alarm on lost telemetry.
    value=reading;sampleMs=sample;
    const bool outside=reading<rule.low||reading>rule.high;
    if(!active){
      if(!outside){pending=false;return;}
      if(!pending){pending=true;pendingMs=now;}
      if((uint32_t)(now-pendingMs)>=rule.debounceMs){
        active=true;acknowledged=false;pending=false;
        if(++generation==0)generation=1;
      }
    }else if(reading>=rule.low+rule.hysteresis&&reading<=rule.high-rule.hysteresis){
      active=false;acknowledged=false;pending=false;
    }
  }
  bool acknowledge(uint32_t episode){
    if(!active||episode!=generation)return false;
    acknowledged=true;return true;
  }
};
