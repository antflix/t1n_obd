#include <cassert>
#include <cstdio>
#include "dtc_detail.h"
#include "monitor_dtc_diff.h"
int main(){
  // Service payloads from the original checksum-validated EGS Autel capture.
  const uint8_t egs[]={0x57,1,0x26,0,0x20,0x15,1,0x83,0xd2,0x1f,0,6,0x15,0x2a,4,0x53,0x78,0x55,0x5a,0xdd,0,0,0,8,0,3,0x2e,3,0x2e,3,0x2e,0,0,0x53,0x78,0x50,0,0xff,0,0,0,8,0,3,0x2e,3,0x2e,3,0x2e,1};
  static_assert(sizeof(egs)==50,"captured EGS payload length");
  auto d=decodeDtcSubFault(2,0x2600,egs,sizeof(egs));
  assert(d.state==DTC_DETAIL_OK&&d.kind==DTC_EGS_SYMPTOM&&d.value==21);
  assert(decodeDtcSubFault(2,0x2315,egs,sizeof(egs)).state==DTC_DETAIL_FAILED);
  assert(decodeDtcSubFault(2,0x2600,egs,49).state==DTC_DETAIL_FAILED);
  // Definition-derived CR2 fixture, explicitly not a captured vehicle response.
  uint8_t cr2[34]={0x57,1,0x14,0x81,0x20};cr2[11]=5;
  d=decodeDtcSubFault(0,0x1481,cr2,sizeof(cr2));
  assert(d.kind==DTC_CR2_MASK&&d.value==5&&d.state==DTC_DETAIL_OK);
  assert(d.value!=cr2[4]); // Raw status 0x20 cannot become a failure mask.
  assert(decodeDtcSubFault(0,0x1481,cr2,12).state==DTC_DETAIL_FAILED);
  assert(decodeDtcSubFault(0,0x1482,cr2,34).state==DTC_DETAIL_FAILED);
  assert(decodeDtcSubFault(1,0x1481,cr2,34).state==DTC_DETAIL_FAILED);
  cr2[0]=0x58;assert(decodeDtcSubFault(0,0x1481,cr2,34).state==DTC_DETAIL_FAILED);
  const uint8_t unsupported[]={0x7f,0x17,0x12},pending[]={0x7f,0x17,0x78};
  d=decodeDtcSubFault(0,0x1481,unsupported,3);assert(d.kind==0&&d.nrc==0x12&&d.state==DTC_DETAIL_UNSUPPORTED);
  assert(decodeDtcSubFault(0,0x1481,pending,3).state==DTC_DETAIL_FAILED);
  assert(decodeDtcSubFault(0,0x1481,nullptr,0).state==DTC_DETAIL_FAILED);
  MonitorDtcItem before[]={{0x1481,0x20,{1,1,1,0}}},after[]={{0x1481,0x20,{1,5,1,0}}};
  MonitorDtcChange events[2];
  assert(monitorDiffDtc(before,1,true,after,1,events,2)==1);
  assert(events[0].kind==MON_DTC_SUBFAULT_CHANGED&&events[0].detail.value==5);
  after[0].detail={0,0,2,0};assert(monitorDiffDtc(before,1,true,after,1,events,2)==0);
  assert(monitorDiffDtc(nullptr,0,false,before,1,events,2)==1&&events[0].kind==MON_DTC_BASELINE&&events[0].detail.value==1);
  std::puts("Sub-faults: captured EGS, definition-derived CR2, short/wrong/negative replies, raw-status separation, baseline and subtype changes PASS");
}
