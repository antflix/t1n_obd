#pragma once
#include <stdint.h>
#include "dtc_detail.h"

// Bounded unread notifications, separate from the current ECU snapshot.
// A disappearing code stays unread until explicitly opened on a display.
struct FaultNotice {uint32_t id=0,epoch=0;uint16_t code=0;uint8_t module=0,status=0;DtcSubFault detail={};};
struct FaultInbox {
 uint32_t version=1,nextId=1,count=0;
 FaultNotice items[64];
 uint32_t find(uint8_t module,uint16_t code)const{
  for(uint32_t i=0;i<count;i++)if(items[i].module==module&&items[i].code==code)return items[i].id;
  return 0;
 }
 bool add(uint8_t module,uint16_t code,uint8_t status,const DtcSubFault &detail,uint32_t epoch){
  if(find(module,code))return true;
  if(count>=64||!nextId||nextId==UINT32_MAX)return false;
  items[count++]={nextId++,epoch,code,module,status,detail};return true;
 }
 bool remove(uint32_t id){
  for(uint32_t i=0;i<count;i++)if(items[i].id==id){for(uint32_t j=i+1;j<count;j++)items[j-1]=items[j];items[--count]={};return true;}
  return false;
 }
 bool valid()const{
  if(version!=1||count>64||!nextId)return false;
  for(uint32_t i=0;i<count;i++){
   const auto &n=items[i];if((n.module!=0&&n.module!=2)||!n.id||n.id>=nextId)return false;
   for(uint32_t j=0;j<i;j++)if(items[j].id==n.id||(items[j].module==n.module&&items[j].code==n.code))return false;
  }
  return true;
 }
};
