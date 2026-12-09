#pragma once
#include "session_csv.h"

namespace session_csv {
// Client owns a socket; IO::write is exactly one nonblocking send, at most 256
// bytes. At most two clients and 512 bytes per main-loop turn. No retry loop.
template<class Client,class IO,class Box> class Transfers {
 struct Slot {
  Client client;
  bool active=false,csv=false;
  uint32_t started=0;
  Snapshot snapshot{};
  char header[640]{},row[lineCapacity]{};
  const char *text=nullptr;
  size_t headerSize=0,offset=0,rowSize=0;
  unsigned index=0,phase=0;
 } slots[2];
 Box &box;
 void close(Slot &s){s.client.stop();s.active=false;}
public:
 explicit Transfers(Box &b):box(b){}
 // Request handler only admits a copy. No bytes are sent while copying it.
 bool start(Client client,int status,const char *type,const char *text,uint32_t now,const Snapshot *snapshot=nullptr){
  Slot *free=nullptr;for(auto &s:slots)if(!s.active){free=&s;break;}
  if(!free)return false;
  auto &s=*free;s.client=client;s.csv=snapshot;s.started=now;s.offset=0;s.index=0;s.phase=0;s.rowSize=0;s.text=text;
  if(snapshot)s.snapshot=*snapshot;
  const size_t bytes=s.csv?length(s.snapshot):strlen(text);
  if(!bytes){s.client.stop();return true;}
  const char *reason=status==200?"OK":status==400?"Bad Request":status==405?"Method Not Allowed":status==503?"Service Unavailable":"Gone";
  const int n=snprintf(s.header,sizeof(s.header),
   "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %lu\r\nConnection: close\r\n"
   "Cache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nX-Content-Type-Options: nosniff\r\n"
   "Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; form-action 'self'; frame-ancestors 'none'\r\n%s\r\n",
   status,reason,type,(unsigned long)bytes,s.csv?"Content-Disposition: attachment; filename=p4-session-snapshot.csv\r\n":"");
  if(n<0||(size_t)n>=sizeof(s.header)){s.client.stop();return true;}
  s.headerSize=n;s.active=true;return true;
 }
 void tick(uint32_t owner,uint32_t now){
  for(auto &s:slots){
   if(!s.active)continue;
   if(uint32_t(now-s.started)>=5000){close(s);continue;}
   if(s.csv){
    const auto access=box.read(s.snapshot.key,owner,now);
    if(access==Access::Busy)continue;
    if(access!=Access::Ready){close(s);continue;}
   }
   const char *data;size_t size;
   if(!s.phase){data=s.header;size=s.headerSize;}
   else if(!s.csv){data=s.text;size=strlen(s.text);}
   else {
    if(!s.rowSize){s.rowSize=line(s.snapshot,s.index,s.row,sizeof(s.row));if(!s.rowSize){close(s);continue;}}
    data=s.row;size=s.rowSize;
   }
   const size_t remaining=size-s.offset;
   const size_t attempt=remaining>256?256:remaining;
   const int sent=IO::write(s.client,data+s.offset,attempt);
   if(sent<0){if(!IO::wouldBlock())close(s);continue;}
   if((size_t)sent>attempt){close(s);continue;}
   s.offset+=(size_t)sent;
   if(s.offset!=size)continue;
   s.offset=0;
   if(!s.phase)s.phase=1;
   else if(!s.csv||++s.index>s.snapshot.count)close(s);
   else s.rowSize=0;
  }
 }
};
} // namespace session_csv
