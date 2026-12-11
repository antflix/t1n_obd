#include <cassert>
#include <cstdio>
#include <cstring>
#include "egs_freeze_frame.h"
using namespace egs_snapshot;
int main(){
  uint8_t id[18]={0x5a,0x86,3,5,'E','8','2'};
  uint8_t variant[49]={0x70,1,1,'s','a','0','e',3,5};
  assert(matchRecordedIdentity(id,sizeof id)&&matchRecordedVariant(variant,sizeof variant));
  for(size_t n=0;n<18;n++)assert(!matchRecordedIdentity(id,n));
  for(size_t n=0;n<49;n++)assert(!matchRecordedVariant(variant,n));
  for(size_t j=0;j<7;j++){id[j]^=1;assert(!matchRecordedIdentity(id,sizeof id));id[j]^=1;}
  for(size_t j=0;j<9;j++){variant[j]^=1;assert(!matchRecordedVariant(variant,sizeof variant));variant[j]^=1;}
  assert(!matchRecordedIdentity(nullptr,18)&&!matchRecordedVariant(nullptr,49));
  // Existing checksum-validated Autel capture, not a synthetic live test.
  const uint8_t egs[]={0x57,1,0x26,0,0x20,0x15,1,0x83,0xd2,0x1f,0,6,0x15,0x2a,4,0x53,0x78,0x55,0x5a,0xdd,0,0,0,8,0,3,0x2e,3,0x2e,3,0x2e,0,0,0x53,0x78,0x50,0,0xff,0,0,0,8,0,3,0x2e,3,0x2e,3,0x2e,1};
  auto s=decode(true,0x2600,egs,sizeof(egs));
  assert(s.state==State::Available&&s.history==History::FirstAndLast);
  assert(s.first.odometerKm==42736&&s.first.batteryDecivolts==85&&s.first.temperatureC==40);
  assert(s.first.outputRpm==0&&s.first.turbineRpm==0&&s.first.defined==31);
  assert(s.first.actualGear==13&&s.first.targetGear==13&&s.first.selector==8);
  assert(s.last.batteryDecivolts==80&&s.last.temperatureC==-50);
  assert(std::strcmp(gearLabel(s.first.actualGear,false),"P")==0);
  assert(std::strcmp(gearLabel(s.first.targetGear,true),"P")==0);
  assert(std::strcmp(selectorLabel(s.first.selector),"P")==0);
  const char *const expected[]={ "N","1","2","3","4","5",nullptr,
    nullptr,nullptr,nullptr,nullptr,"R","R2","P","Free","Implausible" };
  const char *const selectors[]={ "N/A","1","2","3","4","D","N","R",
    "P","+","-","N-D","R-N","P-R","-","Implausible" };
  for(uint8_t code=0;code<16;code++){
    const char *actual=gearLabel(code,false),*target=gearLabel(code,true);
    if(expected[code]){
      assert(actual&&std::strcmp(actual,expected[code])==0);
      assert(target&&std::strcmp(target,code==14?"Shift abort":expected[code])==0);
    }else assert(!actual&&!target);
    assert(std::strcmp(selectorLabel(code),selectors[code])==0);
  }
  assert(!selectorLabel(0xff)&&!gearLabel(0xff,false));

  uint8_t modified[51]{};
  std::memcpy(modified,egs,50);
  modified[49]=0;s=decode(true,0x2600,modified,50);
  assert(s.history==History::FirstOnly&&s.last.defined==0);
  modified[49]=2;s=decode(true,0x2600,modified,50);
  assert(s.history==History::Unknown&&s.last.defined==0&&s.state==State::Available);
  modified[15]=modified[16]=modified[17]=modified[18]=0xff;
  modified[20]=modified[21]=modified[22]=0xff;
  s=decode(true,0x2600,modified,50);
  assert(s.state==State::Available&&s.first.defined==0);
  assert(decode(true,0x2600,modified,51).state==State::ReadFailed);
  for(size_t n=0;n<50;n++)assert(decode(true,0x2600,egs,n).state==State::ReadFailed);
  const uint8_t negative[]={0x7f,0x17,0x31};
  assert(decode(true,0x2600,negative,3).state==State::ReadFailed);
  assert(decode(true,0x2600,nullptr,0).state==State::ReadFailed);
  assert(decode(true,0x2601,egs,50).state==State::ReadFailed);
  assert(decode(false,0x2600,egs,50).state==State::UnsupportedLayout);
  std::puts("EGS replay: first/last, unknown history, invalid values, exact length, wrong fault and unsupported variant PASS");
}
