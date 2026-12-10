#pragma once
// Fill-up calibration of the fuel estimate (fuel_economy.h). The estimate from
// injected fuel and RPM is compared with the gallons pumped at full-tank
// fill-ups. The factor is all pumped fuel over all estimated fuel for the
// fill-ups counted so far, so each one weighs by its size and one bad entry
// cannot move it far. Pure logic; the display task owns and saves it.
#include <stdint.h>
#include "fuel_economy.h"

struct P4FuelCal {
  static constexpr double MinLiters=15.0;       // about 4 gal used before a fill-up counts
  static constexpr double MaxGallons=60.0;
  static constexpr double MinRatio=0.5,MaxRatio=2.0;
  static constexpr float MinFactor=0.6f,MaxFactor=1.6f;
  enum class Result : uint8_t { Started,Calibrated,TooSoon,Rejected,Invalid };

  float factor=1.0f;
  double pumpedL=0,estimatedL=0;  // sums over counted fill-ups
  uint16_t fills=0;
  bool baseline=false;            // a full tank has been marked
  fuel_economy::Trip tank;        // uncalibrated estimate since the last fill-up

  void add(uint32_t now,bool fresh,float kmh,float rawLitersPerHour,bool running) {
    if(!fresh){tank.gap();return;}
    tank.addFlow({now,kmh,rawLitersPerHour,running},2500);
  }
  // gallons: fuel pumped to fill the tank to full. Every accepted entry also
  // marks a full tank, which starts the next measurement.
  Result fillUp(double gallons) {
    if(!(gallons>0&&gallons<=MaxGallons))return Result::Invalid;
    if(!baseline){baseline=true;tank.reset();return Result::Started;}
    const double estimated=tank.liters(),pumped=gallons*fuel_economy::litersPerUsGallon;
    tank.reset();
    if(estimated<MinLiters)return Result::TooSoon;
    const double ratio=pumped/estimated;
    if(ratio<MinRatio||ratio>MaxRatio)return Result::Rejected;
    pumpedL+=pumped;estimatedL+=estimated;fills++;
    double f=pumpedL/estimatedL;
    factor=float(f<MinFactor?MinFactor:f>MaxFactor?MaxFactor:f);
    return Result::Calibrated;
  }
  double tankGallons() const { return tank.liters()*factor/fuel_economy::litersPerUsGallon; }
  double tankMiles() const { return tank.km()/fuel_economy::kmPerMile; }
  void clear() { *this=P4FuelCal{}; }
};
