#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// OM612 / selector 3 paths only: ECM 220/221, 225/226 and common row 191.
// The second value is a commanded position, not release.
namespace operator_engine_output {
constexpr int egrId=56, boostId=57;
constexpr uint8_t egr[2][5]={{0x30,0x11,0x07,0x01,0xf4},{0x30,0x11,0x07,0x25,0x1c}};
constexpr uint8_t boost[2][5]={{0x30,0x12,0x07,0x01,0xf4},{0x30,0x12,0x07,0x25,0x1c}};
constexpr uint8_t release[]={0x30,0x54,0x00};
constexpr uint32_t windowMs=5000,positionMs=1000;
inline bool guide(int id){return id==egrId||id==boostId;}
inline const uint8_t *position(int id,unsigned index){return id==egrId?egr[index]:boost[index];}
inline bool allows(int id,const uint8_t *cmd,size_t n){
 return guide(id)&&((n==sizeof(release)&&!memcmp(cmd,release,n))||
  (n==sizeof(egr[0])&&(!memcmp(cmd,position(id,0),n)||!memcmp(cmd,position(id,1),n))));
}
}
