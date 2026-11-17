#pragma once
#include <stddef.h>
#include <new>
#include <stdint.h>
#include <string.h>

// Research collector only: fixed request plan, no arbitrary payload or pump ON.
// Included in the sketch only with T1N_ABS_OFF_QUALIFICATION explicitly defined.
namespace abs_off {
enum Step : uint8_t { Wheels, Engine, Before, Download, Off, After, Count };
enum Outcome : uint8_t { Waiting, Observed, Rejected, Unexpected, Timeout, PendingTimeout, Overflow };
static constexpr uint32_t kReplyTimeoutMs=1400;
static constexpr uint8_t kWheels[]={0x2a,1,1}, kEngine[]={0x2a,1,4}, kStatus[]={0x2a,1,3};
static constexpr uint8_t kOff[]={0x31,0x23,0,0,0x22,0,0x22,0,0,0,0x22,0,0x22};
// ABSBR901 service 8; exact DRB program at VA 0x514e68. SHA256:
// 2b1ce8c8600fa14ef32e84df188da4a0e7dbc6844e615d023219556ea80fd70f
static constexpr uint8_t kDownload[]={
  0x3b,0x00,0x00,0xbb,0x07,0x07,0x64,0x07,0x00,0xb1,0x02,0x24,0xa3,0x01,0xa2,0x20,
  0x20,0xa2,0x79,0x22,0xa2,0x21,0x1e,0x88,0x00,0x1e,0xdf,0x34,0x51,0xfe,0x1e,0x1d,
  0x78,0x23,0x1d,0xd7,0xef,0x51,0xf8,0x1f,0x1c,0x08,0x02,0x1c,0x67,0x01,0xac,0x20,
  0x1c,0xa2,0x1c,0x1c,0x38,0x1e,0x16,0xa1,0x01,0x01,0x20,0x71,0x07,0x1f,0x09,0x1f,
  0x20,0x92,0x1c,0x20,0x3a,0x22,0x03,0x94,0x21,0x20,0xb0,0x20,0x22,0xc6,0x1c,0x22,
  0xe0,0x24,0xb9,0x07,0x40,0x9a,0x40,0x00,0xdf,0x15,0xa2,0x79,0x7c,0x88,0x00,0x7c,
  0xd7,0x04,0x07,0x40,0x27,0xa3,0x6b,0x01,0xa6,0x20,0x7c,0xd9,0x02,0x07,0x40,0xf0
};
static_assert(sizeof(kDownload)==112,"ABS download changed");
inline const uint8_t* request(uint8_t step,size_t &size){
  switch(step){
    case Wheels:size=sizeof(kWheels);return kWheels;
    case Engine:size=sizeof(kEngine);return kEngine;
    case Before:case After:size=sizeof(kStatus);return kStatus;
    case Download:size=sizeof(kDownload);return kDownload;
    case Off:size=sizeof(kOff);return kOff;
    default:size=0;return nullptr;
  }
}
inline size_t frame(uint8_t step,uint8_t*out,size_t capacity){
  size_t size=0;const uint8_t*p=request(step,size);
  if(!p||!out||capacity<size+5)return 0;
  out[0]=0x80;out[1]=0x34;out[2]=0xf3;out[3]=(uint8_t)size;
  memcpy(out+4,p,size);uint8_t sum=0;
  for(size_t i=0;i<size+4;i++)sum=(uint8_t)(sum+out[i]);
  out[size+4]=sum;return size+5;
}
struct Record {
  uint8_t raw[192]={},payload[64]={};
  uint16_t length=0,scan=0;
  uint8_t size=0,pending=0,nrc=0;
  uint32_t elapsedMs=0;
  bool attempted=false;
  Outcome outcome=Waiting;
};
// Accept compact or explicit-length replies, ignore TX echo/other group data,
// and retain all bytes. Pending replies never cause another transmission.
inline bool scan(Record&r,uint8_t step){
  size_t requestSize=0;const uint8_t*q=request(step,requestSize);
  if(!q){r.outcome=Unexpected;return true;}
  while(r.scan+4<=r.length){
    const uint8_t*b=r.raw+r.scan;
    if((b[0]&0xc0)!=0x80||b[1]!=0xf3||b[2]!=0x34){r.scan++;continue;}
    size_t n=b[0]&0x3f,header=3;
    if(!n){n=b[3];header=4;}
    if(!n||n>sizeof(r.payload)){r.scan++;continue;}
    size_t total=header+n+1;
    if(r.scan+total>r.length)return false;
    uint8_t sum=0;for(size_t i=0;i<total-1;i++)sum=(uint8_t)(sum+b[i]);
    if(sum!=b[total-1]){r.scan++;continue;}
    r.scan+=(uint16_t)total;
    const uint8_t*p=b+header;
    if(n>=2&&p[0]==0x7f&&p[1]==q[0]){
      if(n==3&&p[2]==0x78){if(r.pending<255)r.pending++;continue;}
      memcpy(r.payload,p,n);r.size=(uint8_t)n;
      r.nrc=n>=3?p[2]:0;r.outcome=n==3?Rejected:Unexpected;return true;
    }
    bool match=step==Download?n>=2&&p[0]==0x7b&&p[1]==0:
      step==Off?n>=2&&p[1]==0x23&&(p[0]==0x71||p[0]==0x73):
      n>=3&&p[0]==0x6a&&p[1]==q[2]&&p[2]==0;
    if(match){memcpy(r.payload,p,n);r.size=(uint8_t)n;r.outcome=Observed;return true;}
    // Preserve an unrecognized routine reply as evidence, not as success.
    if(step==Off&&n>=2&&p[1]==0x23&&p[0]>=0x70&&p[0]<0x7f){
      memcpy(r.payload,p,n);r.size=(uint8_t)n;r.outcome=Unexpected;return true;
    }
  }
  return false;
}
inline bool append(Record&r,uint8_t step,uint8_t value){
  if(r.length==sizeof(r.raw)){r.outcome=Overflow;return true;}
  r.raw[r.length++]=value;return scan(r,step);
}
inline void expire(Record&r){if(r.outcome==Waiting)r.outcome=r.pending?PendingTimeout:Timeout;}
inline bool stationary(const Record&r){
  if(r.outcome!=Observed||r.size<11)return false;
  for(size_t i=3;i<=9;i+=2)if(((uint16_t)r.payload[i]|((uint16_t)r.payload[i+1]<<8))>38)return false;
  return true; // CBF wheel-speed zero deadband, with explicit operator confirmation.
}
inline bool engineStopped(const Record&r){return r.outcome==Observed&&r.size>=5&&!r.payload[3]&&!r.payload[4];}
inline int feedback(const Record&r){
  if(r.outcome!=Observed||r.size<7)return -1;
  return r.payload[6]==0?0:r.payload[6]==255?1:-1;
}
inline const char*stepName(uint8_t step){
  static const char*names[]={"wheel speeds","engine speed","initial feedback","routine download","pump OFF","final feedback"};
  return step<Count?names[step]:"connection";
}
inline const char*outcomeName(Outcome outcome){
  switch(outcome){case Observed:return"reply observed";case Rejected:return"negative reply";
    case Unexpected:return"unexpected reply";case Timeout:return"no matching reply";
    case PendingTimeout:return"pending reply timed out";case Overflow:return"capture overflow";
    default:return"not collected";}
}
} // namespace abs_off
