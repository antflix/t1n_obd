#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Dedicated factory module-13 function routine. Timing is a scanner bound,
// not an ECU cutoff or proof that internal HVAC steps have finished.
namespace operator_tempmatik {
constexpr int id=8;
constexpr uint8_t start[]={0x31,0x01},status[]={0x21,0x01},cancel[]={0x32,0x01};
constexpr uint32_t windowMs=90000,pollMs=1000;
inline bool allows(const uint8_t *p,size_t n){
 return n==2&&(!memcmp(p,start,2)||!memcmp(p,status,2)||!memcmp(p,cancel,2));
}
}
