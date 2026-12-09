#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// EGS52 factory valve test: distinct from the incline/learning procedure.
namespace operator_tcm {
static constexpr int id=54;
static constexpr uint8_t request[4][2]={{0x21,0x31},{0x21,0x30},{0x21,0x30},{0x21,0x31}};
static constexpr uint8_t pulse[]={0x30,0x10,0x07,0x00,0x02};
inline bool allowed(const uint8_t *q,size_t n){
 if(n==sizeof(pulse))return !memcmp(q,pulse,n);
 return n==2&&q[0]==0x21&&(q[1]==0x30||q[1]==0x31);
}
inline bool precheck(uint8_t i,const uint8_t *b,size_t n){
 if(i>=4||n<2||b[0]!=0x61||b[1]!=request[i][1])return false;
 if(i==0)return n>=10&&b[8]==0&&b[9]==0;
 if(i==1)return n>=10&&(b[9]&15)==5;
 if(i==2)return n>=24&&!(b[23]&1);
 return n>=20&&b[18]==0&&b[19]==0;
}
}
