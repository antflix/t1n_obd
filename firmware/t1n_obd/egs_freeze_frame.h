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
// EGS environment presentations keep actual and target gear distinct:
// code 14 means freewheeling for actual gear, but shift abort for target.
inline const char* gearLabel(uint8_t raw, bool target){
  switch(raw){
    case 0:return "N"; case 1:return "1"; case 2:return "2";
    case 3:return "3"; case 4:return "4"; case 5:return "5";
    case 11:return "R"; case 12:return "R2"; case 13:return "P";
    case 14:return target?"Shift abort":"Free";
    case 15:return "Implausible"; default:return nullptr;
  }
}
inline const char* selectorLabel(uint8_t raw){
  switch(raw){
    case 0:return "N/A"; case 1:return "1"; case 2:return "2";
    case 3:return "3"; case 4:return "4"; case 5:return "D";
    case 6:return "N"; case 7:return "R"; case 8:return "P";
    case 9:return "+"; case 10:return "-"; case 11:return "N-D";
    case 12:return "R-N"; case 13:return "P-R"; case 14:return "-";
    case 15:return "Implausible"; default:return nullptr;
  }
}
// Replay-backed E82/sa0e variant pair. Match the identification family and
// message shape, not an individual ECU's full serial/configuration bytes.
inline bool matchRecordedIdentity(const uint8_t *p,size_t n){
  return p&&n==18&&p[0]==0x5a&&p[1]==0x86&&p[2]==3&&p[3]==5&&
      p[4]=='E'&&p[5]=='8'&&p[6]=='2';
}
inline bool matchRecordedVariant(const uint8_t *p,size_t n){
  return p&&n==49&&p[0]==0x70&&p[1]==1&&p[2]==1&&
      p[3]=='s'&&p[4]=='a'&&p[5]=='0'&&p[6]=='e'&&p[7]==3&&p[8]==5;
}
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
