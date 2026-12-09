#pragma once
#include "abs_off_qualification.h"
#include "abs_pump_pulse.h"

// Fixed KM20 recipes, shared with the existing qualification profile. These
// selectors are separate outputs; never substitute the ESP pump routine.
namespace operator_abs {
static constexpr uint8_t indicatorOn[]={0x31,0x23,0,0xff,2,0xff,2,0,0,0xff,2,0xff,2};
static constexpr uint8_t indicatorOff[]={0x31,0x23,0,0,2,0,2,0,0,0,2,0,2};
inline bool guide(int id){return id==52||id==53;}
inline bool allows(int id,const uint8_t *q,size_t n){
 if(!guide(id)||!q)return false;
 if(n==sizeof(indicatorOn))return id==52?(!memcmp(q,indicatorOn,n)||!memcmp(q,indicatorOff,n)):
   (!memcmp(q,abs_pulse::kOn,n)||!memcmp(q,abs_off::kOff,n));
 for(uint8_t s=0;s<abs_off::Count;s++){
  if(s==abs_off::Off)continue;
  size_t size=0;const auto *p=abs_off::request(s,size);
  if(p&&n==size&&!memcmp(q,p,n))return true;
 }
 return false;
}
inline uint8_t step(const uint8_t *q,size_t n){
 for(uint8_t s=0;s<abs_off::Count;s++){
  size_t size=0;const auto *p=abs_off::request(s,size);
  if(size==n&&!memcmp(q,p,n))return s;
 }
 if(n==sizeof(abs_pulse::kOn)&&(!memcmp(q,abs_pulse::kOn,n)||
    !memcmp(q,indicatorOn,n)||!memcmp(q,indicatorOff,n)))return abs_off::Off;
 return abs_off::Count;
}
inline size_t frame(const uint8_t *q,size_t n,uint8_t *out,size_t capacity){
 const uint8_t s=step(q,n);if(s==abs_off::Count)return 0;
 const size_t size=abs_off::frame(s,out,capacity);if(size!=n+5)return 0;
 memcpy(out+4,q,n);uint8_t sum=0;for(size_t i=0;i<size-1;i++)sum+=out[i];out[size-1]=sum;
 return size;
}
}
