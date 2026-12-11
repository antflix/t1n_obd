#pragma once
// Boost and rail pressure against the ECU's own targets: an early warning of
// a boost leak, a sticking turbo actuator or a fuel-delivery problem, before
// the ECU sets a fault or limits power. Pure logic; the main loop owns it.
//
// Actual and target come from different live groups, so each check pairs a new
// target sample with an actual read within 1.5 s of it (live_schedule.h puts
// them next to each other). A warning needs several deviating checks in a row
// (about 7 s), so a gear change or quick throttle step never sets it, and it
// clears after three normal checks or two minutes without a usable check.
#include <stdint.h>
#include <math.h>

namespace deviation {
enum Kind : uint8_t { LowBoost, HighBoost, LowRail, HighRail, Count };
struct Rule {
  const char *id,*label,*chip,*action;
  bool boost,below;          // boost or rail; actual below or above target
  double setAt,clearBelow;   // deviation, hPa or bar
  uint8_t confirm;           // deviating checks in a row
};
static const Rule Rules[Count]={
  {"lowBoost","Boost below target","LOW BOOST","Check the intercooler hoses and clamps, the charge-air cooler and the turbo actuator vacuum line for leaks. Low boost under load often comes before limp mode.",true,true,300,150,3},
  {"highBoost","Boost above target","OVERBOOST","The turbo is making more boost than requested. Check the turbo actuator, its vacuum line and the boost pressure solenoid. Ease off until it returns to normal.",true,false,300,150,2},
  {"lowRail","Rail pressure below target","LOW RAIL","Fuel delivery is not keeping up. Check the fuel filter, low-side fuel pressure and for air or leaks in the fuel lines.",false,true,150,75,3},
  {"highRail","Rail pressure above target","HIGH RAIL","Rail pressure is above what the ECU asked for. Check the pressure regulator valve and its wiring.",false,false,150,75,3},
};
static constexpr uint32_t PairMs=1500, FreshMs=5000, StaleClearMs=120000;
static constexpr double BoostMinRpm=1600, OverboostMinRpm=1200, BoostDemandHpa=250, RailMinRpm=600, RailMinTargetBar=200;

struct Reading { double value=0; uint32_t at=0; bool valid=false; };
struct State {
  bool active=false;
  uint8_t deviating=0,normal=0;
  uint32_t activeSince=0,lastUsableMs=0,lastActiveMs=0,episodes=0;
  double deviation=NAN,worst=0,target=NAN,actual=NAN,rpm=NAN;
};
enum class Change : uint8_t { None, Raised, Cleared };

inline bool fresh(const Reading &r,uint32_t now,uint32_t maxAge=FreshMs){
  return r.valid&&isfinite(r.value)&&uint32_t(now-r.at)<=maxAge;
}
// One check for one rule. Returns whether the warning was raised or cleared.
inline Change check(Kind k,State &s,const Reading &actual,const Reading &target,const Reading &rpm,const Reading &atmos,uint32_t now){
  const Rule &r=Rules[k];
  const bool paired=fresh(actual,now)&&fresh(target,now)&&fresh(rpm,now)&&
    (actual.at>target.at?actual.at-target.at:target.at-actual.at)<=PairMs;
  bool usable=paired;
  if(usable&&r.boost){
    const double baseline=fresh(atmos,now,120000)?atmos.value:1013;
    usable=r.below?rpm.value>=BoostMinRpm&&target.value-baseline>=BoostDemandHpa:rpm.value>=OverboostMinRpm;
  } else if(usable)usable=rpm.value>=RailMinRpm&&target.value>=RailMinTargetBar;
  if(!usable){
    s.deviating=0;s.normal=0;
    if(s.active&&uint32_t(now-s.lastUsableMs)>=StaleClearMs){s.active=false;return Change::Cleared;}
    return Change::None;
  }
  s.lastUsableMs=now;
  const double dev=r.below?target.value-actual.value:actual.value-target.value;
  s.deviation=dev;s.target=target.value;s.actual=actual.value;s.rpm=rpm.value;
  if(dev>=r.setAt){
    s.normal=0;if(s.deviating<255)s.deviating++;
    if(s.active){if(dev>s.worst)s.worst=dev;s.lastActiveMs=now;return Change::None;}
    if(s.deviating>=r.confirm){
      s.active=true;s.activeSince=now;s.lastActiveMs=now;s.worst=dev;s.episodes++;s.normal=0;
      return Change::Raised;
    }
    return Change::None;
  }
  s.deviating=0;
  if(s.active&&dev<r.clearBelow){
    if(++s.normal>=3){s.active=false;s.normal=0;return Change::Cleared;}
  } else s.normal=0;
  return Change::None;
}
}  // namespace deviation
