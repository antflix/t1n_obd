#pragma once
#include <stddef.h>
#include <stdint.h>

enum DtcDetailKind : uint8_t { DTC_DETAIL_NONE=0, DTC_CR2_MASK=1, DTC_EGS_SYMPTOM=2 };
enum DtcDetailState : uint8_t { DTC_DETAIL_UNKNOWN=0, DTC_DETAIL_OK=1, DTC_DETAIL_FAILED=2, DTC_DETAIL_UNSUPPORTED=3 };
struct DtcSubFault {
  uint8_t kind=0,value=0,state=0,nrc=0;
};
inline bool dtcDetailEqual(const DtcSubFault &a,const DtcSubFault &b){
  return a.kind==b.kind&&a.value==b.value&&a.state==b.state&&a.nrc==b.nrc;
}
// Offsets are relative to the diagnostic payload, not the KWP frame header.
// CR2: CBF ENV_Fehlerart_entprellt, bit 88, in all four NFZ variants.
// EGS52: CBF ENV_SYMPTOM_ID, bit 40, confirmed in original Autel captures.
// Never interpret service-18 raw status as a sub-fault.
inline DtcSubFault decodeDtcSubFault(uint8_t module,uint16_t code,const uint8_t *p,size_t n){
  DtcSubFault out;out.state=DTC_DETAIL_FAILED;
  if(!p)return out;
  if(n>=3&&p[0]==0x7f&&p[1]==0x17){
    out.nrc=p[2];
    if(out.nrc==0x11||out.nrc==0x12||out.nrc==0x31)out.state=DTC_DETAIL_UNSUPPORTED;
    return out;
  }
  if(n<5||p[0]!=0x57||p[1]!=1||p[2]!=(code>>8)||p[3]!=(code&255))return out;
  if(module==0&&n>=34&&n<=64){out.kind=DTC_CR2_MASK;out.value=p[11];}
  else if(module==2&&n==50){out.kind=DTC_EGS_SYMPTOM;out.value=p[5];}
  else return out;
  out.state=DTC_DETAIL_OK;return out;
}
