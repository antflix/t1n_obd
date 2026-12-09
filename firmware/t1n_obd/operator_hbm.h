#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// Factory module 16 dedicated combustion-fan test. No fuel or glow control.
namespace operator_hbm {
constexpr int id=55;
constexpr uint8_t address=0xb0,tester=0xf3,obd=15;
constexpr uint32_t baud=10400,observationMs=10000;
constexpr uint8_t enter[]={0x10,0x01,0xff,0xff,0xff,0xff,0xff};
constexpr uint8_t fan[]={0x31,0x02,0x00,0x7d,0x00,0x00,0x00};
constexpr uint8_t zero[]={0x31,0x02,0x00,0x00,0x00,0x00,0x00};
constexpr uint8_t exit[]={0x20,0xff,0xff,0xff,0xff,0xff,0xff};
inline bool allowed(const uint8_t *p,size_t n){
 return p&&n==7&&(!memcmp(p,enter,7)||!memcmp(p,fan,7)||!memcmp(p,zero,7)||!memcmp(p,exit,7));
}
}
