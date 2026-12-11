#include <FS.h>
#include <cstdlib>
#include <cctype>
#include <cassert>
#include <iostream>
#include "history_record.h"
bool hReady=true,busy=false;uint32_t hReadErrors=0;String hError;
struct Ring {const char *path;uint16_t used;uint32_t serial;}hRings[]={{"/hist_now.dat",69,70},{"/hist_15m.dat",0,1},{"/hist_day.dat",0,1}};
fs::FS SD;fs::FS &store(){return SD;}HistoryRecord hQueryBlock[16];
String historyPath(const char *name){return String("/t1nlogs")+name;}
struct Socket {bool stopped=false;void stop(){stopped=true;}};
struct Web {
 std::map<String,String>args,headers;int code=0;size_t length=0,maxChunk=0;std::string body;Socket socket;
 String arg(const char *key){return args[key];}
 void sendHeader(const char *key,const String &value){headers[key]=value;}
 void setContentLength(size_t value){length=value;}
 void send(int status,const char*,const char *text){code=status;body=text;}
 void sendContent(const char *data,size_t size){assert(size<=512);maxChunk=max(size,maxChunk);body.append(data,size);}
 Socket &client(){return socket;}
}web;
void historyQueryError(int code,const char*,const char *message){web.send(code,"application/json",message);}
// Arduino min accepts mixed unsigned integer types; the native fake uses std::min.
inline uint32_t min(unsigned long a,uint32_t b){return std::min((uint32_t)a,b);}
#include "36_history_export.ino"
void request(const char*tier,const char*offset){web=Web();web.args["tier"]=tier;web.args["offset"]=offset;historyExportSend();}
int main(){
 auto &bytes=SD.files["/t1nlogs/hist_now.dat"];
 for(unsigned n=0;n<69;n++){
  HistoryRecord r={n+1,1793800000+n,123,500,510,505,1,0};r.checksum=historyChecksum(r);
  const auto*p=(const uint8_t*)&r;bytes.insert(bytes.end(),p,p+sizeof(r));
 }
 auto original=SD.files;
 request("recent","0");assert(web.code==200&&web.body.size()==2048&&web.length==2048&&web.maxChunk<=512);assert(web.headers["X-History-Records"]=="69");assert(!memcmp(web.body.data(),bytes.data(),2048));
 request("recent","64");assert(web.code==200&&web.body.size()==160&&!memcmp(web.body.data(),bytes.data()+2048,160));
 request("recent","69");assert(web.code==200&&web.body.empty());request("15m","0");assert(web.code==200&&web.body.empty());
 for(const char *offset:{"-1","1x","","70","4294967296","999999999999999"}){request("recent",offset);assert(web.code==400);}
 request("../../other","0");assert(web.code==400);busy=true;request("recent","0");assert(web.code==503);busy=false;
 hReady=false;request("recent","0");assert(web.code==503);hReady=true;
 SD.failOpen=true;request("recent","0");assert(web.code==503);SD.failOpen=false;
 SD.failRead=true;request("recent","0");assert(web.socket.stopped&&hReadErrors==1&&web.body.empty());SD.failRead=false;
 assert(SD.files==original&&SD.maxReadBytes<=512);
 // Export preserves exact bytes, including a corrupt record, for independent
 // checksum validation rather than silently repairing or discarding evidence.
 bytes[12]^=1;request("recent","0");assert(!memcmp(web.body.data(),bytes.data(),2048));
 puts("Production journal export: read-only bytes, 64-record pages, 512-byte chunks, tail/empty, invalid offsets, busy/storage failures and corruption preservation PASS");
}
