// Read-only view of the existing persisted DTC snapshots and bounded CSV tail.
// No diagnostic requests, file writes, dynamic response body or full-file scans.
#include <ctype.h>
struct FaultEventView {uint32_t epoch,uptime,offset;uint16_t code;uint8_t module,status;char kind[16];};
static char faultTail[2049];
static FaultEventView faultEvents[32];
void faultHttpSink(const char *data,size_t length,void*){web.sendContent(data,length);}
void faultCodeWrite(BoundedJson &out,uint8_t module,uint16_t code,uint8_t status){
 out.raw("{\"rawCode\":");out.integer(code);out.raw(",\"code\":");out.string(dtcCodeString(code).c_str());
 out.raw(",\"rawStatus\":");out.string(hex2(status).c_str());out.raw(",\"description\":");
 String description=module==0?engineKnownDtcDescription(code):egsKnownDtcDescription(code);
 out.string(description.c_str());out.raw("}");
}
void monitorFaultsSend(){
 uint8_t count=0,next=0;bool available=sdCardReady(),truncated=false,readOkay=true;size_t invalid=0;
 if(available){
  const char *path="/t1nlogs/dtc_events.csv";
  if(SD.exists(path)){
   File file=SD.open(path,FILE_READ);
   if(!file)readOkay=false;
   else{
    size_t size=file.size(),offset=size>2048?size-2048:0;truncated=offset>0;
    size_t length=0;
    if(!file.seek(offset))readOkay=false;
    else{int got=file.read((uint8_t*)faultTail,size-offset);if(got<0){readOkay=false;length=0;}else{length=(size_t)got;if(length!=size-offset)readOkay=false;}}
    file.close();faultTail[length]=0;
    char *line=faultTail;
    if(offset){char *end=strchr(line,'\n');line=end?end+1:nullptr;}
    while(line&&*line){
     char *end=strchr(line,'\n');if(!end)break;*end=0;
     unsigned long epoch=0,uptime=0;unsigned module=0,raw=0;char kind[16]={},hex[7]={};int consumed=0;
     bool valid=sscanf(line,"%lu,%lu,%u,%15[^,],%6[0-9a-fA-F]%n",&epoch,&uptime,&module,kind,hex,&consumed)==5
       &&strlen(hex)==6&&(module==0||module==2)
       &&(!line[consumed]||(line[consumed]=='\r'&&!line[consumed+1]))
       &&(!strcmp(kind,"BASELINE")||!strcmp(kind,"NEW")||!strcmp(kind,"STATUS_CHANGED")||!strcmp(kind,"NOT_REPORTED"));
     if(valid){
      raw=strtoul(hex,nullptr,16);FaultEventView &event=faultEvents[next];
      event.epoch=epoch;event.uptime=uptime;event.module=module;event.code=raw>>8;event.status=raw&255;
      event.offset=offset+(line-faultTail);strncpy(event.kind,kind,sizeof(event.kind));
      next=(next+1)%32;if(count<32)count++;else truncated=true;
     }else invalid++;
     line=end+1;
    }
   }
  }
 }
 web.sendHeader("Cache-Control","no-store");web.setContentLength(CONTENT_LENGTH_UNKNOWN);web.send(200,"application/json","");
 BoundedJson out(faultHttpSink);out.raw("{\"eventHistoryAvailable\":");out.raw(available&&readOkay?"true":"false");
 out.raw(",\"error\":");out.string(!available?"SD unavailable":!readOkay?"DTC event history read failed":"");
 out.raw(",\"truncated\":");out.raw(truncated?"true":"false");out.raw(",\"invalidRows\":");out.integer(invalid);
 out.raw(",\"modules\":[");bool first=true;
 for(uint8_t module:{0,2}){
  if(!first)out.raw(",");first=false;const MonModule &snapshot=monModules[module];
  out.raw("{\"module\":");out.integer(module);out.raw(",\"baseline\":");out.raw(snapshot.dtcBaseline?"true":"false");
  out.raw(",\"lastScanEpoch\":");out.integer(snapshot.lastDtcEpoch);out.raw(",\"lastScanUptimeMs\":");out.integer(snapshot.lastDtcUptimeMs);
  out.raw(",\"codes\":[");for(uint8_t i=0;i<snapshot.dtcCount;i++){if(i)out.raw(",");faultCodeWrite(out,module,snapshot.codes[i],snapshot.statuses[i]);}out.raw("]}");
 }
 out.raw("],\"events\":[");
 for(uint8_t i=0;i<count;i++){
  if(i)out.raw(",");const FaultEventView &event=faultEvents[(next+32-count+i)%32];
  out.raw("{\"id\":");out.integer(event.offset);out.raw(",\"module\":");out.integer(event.module);
  out.raw(",\"epoch\":");out.integer(event.epoch);out.raw(",\"uptimeMs\":");out.integer(event.uptime);
  out.raw(",\"type\":");out.string(event.kind);out.raw(",\"fault\":");faultCodeWrite(out,event.module,event.code,event.status);out.raw("}");
 }
 out.raw("]}");out.flush();web.sendContent("");
}
