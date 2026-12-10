#pragma once
// Display-task trip summary. Kept in RAM across ECU reconnects; only the
// driver resets it. Distance integrates consecutive fresh speed samples and
// never bridges a gap longer than MaxGapMs, so dropouts are not guessed.
#include <cmath>
#include <stdint.h>
#include "fuel_economy.h"

struct P4Trip {
  static constexpr int Metrics=18;
  static constexpr uint32_t MaxGapMs=5000;
  static constexpr float MovingKmh=3.0f;
  double meters=0;
  uint32_t movingMs=0,startedAt=0;
  float high[Metrics],low[Metrics];
  bool seen[Metrics]{};
  uint32_t lastSpeedAt=0;
  float lastSpeed=NAN;
  // Fuel economy: fresh speed and estimated fuel flow, sampled once a second.
  // Both pause together on a dropout, so the average is a true ratio of
  // distance to fuel over the time both were known.
  static constexpr uint32_t FuelStepMs=1000,FuelMaxGapMs=2500;
  fuel_economy::Trip economy;

  void reset(uint32_t now) {
    meters=0;movingMs=0;startedAt=now;lastSpeedAt=0;lastSpeed=NAN;economy.reset();
    for(int i=0;i<Metrics;i++){seen[i]=false;high[i]=-INFINITY;low[i]=INFINITY;}
  }
  // value is in displayed units; non-finite values are ignored.
  void sample(int metric,float value) {
    if(metric<0||metric>=Metrics||!std::isfinite(value))return;
    if(!seen[metric]){seen[metric]=true;high[metric]=low[metric]=value;return;}
    if(value>high[metric])high[metric]=value;
    if(value<low[metric])low[metric]=value;
  }
  // kmh is the raw ECU speed; at is when the ECU measured it.
  void speed(float kmh,uint32_t at) {
    if(!std::isfinite(kmh)||kmh<0||at==lastSpeedAt)return;
    if(lastSpeedAt&&std::isfinite(lastSpeed)) {
      const uint32_t dt=at-lastSpeedAt;
      if(dt>0&&dt<=MaxGapMs) {
        meters+=double(lastSpeed+kmh)*0.5/3.6*dt/1000.0;
        if(kmh>=MovingKmh||lastSpeed>=MovingKmh)movingMs+=dt;
      }
    }
    lastSpeedAt=at;lastSpeed=kmh;
  }
  // One economy step. fresh=false when speed, flow or RPM is not current.
  void fuel(uint32_t now,bool fresh,float kmh,float litersPerHour,bool running) {
    if(!fresh){economy.gap();return;}
    economy.addFlow({now,kmh,litersPerHour,running},FuelMaxGapMs);
  }
  fuel_economy::Instant instant(uint32_t now) const {return economy.instant(now,FuelMaxGapMs);}
  double gallons() const {return economy.liters()/fuel_economy::litersPerUsGallon;}
  // Call when speed is not fresh so the next sample starts a new segment.
  void gap() {lastSpeedAt=0;lastSpeed=NAN;}
  double miles() const {return meters/1609.344;}
  // Average while moving, mph; NAN until the vehicle has moved.
  double averageMph() const {return movingMs>=1000?miles()/(movingMs/3600000.0):NAN;}
};
