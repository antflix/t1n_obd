#pragma once
#include "dtc_detail.h"

namespace egs_snapshot {
enum class History : uint8_t { FirstOnly, FirstAndLast, Unknown };
enum class State : uint8_t { UnsupportedLayout, ReadFailed, Available };
enum Fields : uint8_t { Distance=1, Voltage=2, Temperature=4, OutputSpeed=8, TurbineSpeed=16 };
struct Frame {
  uint32_t odometerKm=0;
  uint16_t batteryDecivolts=0, outputRpm=0, turbineRpm=0;
  int16_t temperatureC=0;
  uint8_t actualGear=0, targetGear=0, selector=0, defined=0;
};
struct Snapshot {
  State state=State::UnsupportedLayout;
  History history=History::Unknown;
  Frame first{}, last{};
};
inline uint16_t word(const uint8_t* p){return uint16_t(uint16_t(p[0])<<8)|p[1];}
// Input starts at the recorded odometer, two bytes after time since reset.
// Expose neither reset-relative time as the fault time nor extra opaque bytes.
inline Frame frame(const uint8_t* p){
  Frame f{};
  if(word(p)!=0xffff){f.odometerKm=uint32_t(word(p))*2;f.defined|=Distance;}
  if(p[2]!=0xff){f.batteryDecivolts=p[2];f.defined|=Voltage;}
  if(p[3]!=0xff){f.temperatureC=int16_t(p[3])-50;f.defined|=Temperature;}
  f.actualGear=p[4]&15; f.targetGear=p[4]>>4;
  if(word(p+5)!=0xffff){f.outputRpm=word(p+5);f.defined|=OutputSpeed;}
  if(p[7]!=0xff){f.turbineRpm=uint16_t(p[7])*30;f.defined|=TurbineSpeed;}
  f.selector=p[8];
  return f;
}
// The existing transmission text view already permits this exact response.
// This decoder shares its layout checks; it does NOT identify the controller.
inline Snapshot decodeLegacyResponse(uint16_t selectedCode,const uint8_t* payload,size_t size){
  Snapshot s{};
  s.state=State::ReadFailed;
  const auto detail=decodeDtcSubFault(2,selectedCode,payload,size);
  if(detail.state!=DTC_DETAIL_OK||detail.kind!=DTC_EGS_SYMPTOM)return s;
  s.state=State::Available;
  s.first=frame(payload+15);
  if(payload[49]==0)s.history=History::FirstOnly;
  if(payload[49]==1){s.history=History::FirstAndLast;s.last=frame(payload+33);}
  return s;
}
inline Snapshot decode(bool matchedEgs52,uint16_t selectedCode,const uint8_t* payload,size_t size){
  return matchedEgs52?decodeLegacyResponse(selectedCode,payload,size):Snapshot{};
}
}
