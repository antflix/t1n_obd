#pragma once
#include "egs_freeze_frame.h"

namespace egs_snapshot {
struct Owner {
  uint32_t session=0, scan=0;
  uint8_t module=0;
  bool equals(Owner b) const { return session==b.session&&scan==b.scan&&module==b.module; }
};
enum class Lookup : uint8_t { NotCollected, Pending, Collected };
// Scheduler-owned, RAM-only. Consumers pass the owner of the fault list they
// actually rendered. This object does not issue reads and is not a mutex.
class Store {
  struct Record {uint16_t code=0;bool received=false;Snapshot view{};};
  static constexpr size_t cap=32;
  Record records[cap]{};
  Owner owner{};
  uint8_t count=0;
  bool open=false, completed=false;
public:
  void reset(){owner={};count=0;open=false;completed=false;}
  bool begin(Owner key,bool matchedEgs52,const uint16_t* codes,size_t size){
    reset();
    if(key.module!=2||!key.session||!key.scan||!matchedEgs52||size>cap||(!codes&&size))return false;
    for(size_t i=0;i<size;i++){
      for(size_t j=0;j<i;j++)if(codes[i]==codes[j])return false;
      records[i]={codes[i],false,{}};
    }
    count=static_cast<uint8_t>(size);owner=key;open=true;return true;
  }
  bool reply(Owner key,uint16_t requestedCode,const uint8_t* bytes,size_t size){
    if(!open||!owner.equals(key))return false;
    for(uint8_t i=0;i<count;i++)if(records[i].code==requestedCode){
      if(records[i].received)return false;
      records[i].view=decode(true,requestedCode,bytes,size);
      records[i].received=true;
      return true;
    }
    return false;
  }
  bool finish(Owner key){
    if(!open||!owner.equals(key))return false;
    open=false;completed=true;return true;
  }
  Lookup read(Owner key,uint16_t selectedCode,Snapshot& out) const{
    out={};
    if(!(open||completed)||!owner.equals(key))return Lookup::NotCollected;
    for(uint8_t i=0;i<count;i++)if(records[i].code==selectedCode){
      if(open)return Lookup::Pending;
      if(!records[i].received)return Lookup::NotCollected;
      out=records[i].view;return Lookup::Collected;
    }
    return Lookup::NotCollected;
  }
};
}
