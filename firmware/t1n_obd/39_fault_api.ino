// Read-only view of the existing persisted DTC snapshots and bounded CSV tail.
// No diagnostic requests, file writes, dynamic response body or full-file scans.
#include <ctype.h>
#include "egs_freeze_frame.h"
struct FaultEventView {uint32_t epoch,uptime,offset;uint16_t code;uint8_t module,status;char kind[16];DtcSubFault detail;};
static char faultTail[2049];
static FaultEventView faultEvents[32];
void faultHttpSink(const char *data,size_t length,void*){web.sendContent(data,length);}
static void faultFreezeValue(BoundedJson &out,const char *name,bool valid,double value){
 out.raw(",");out.string(name);out.raw(":");
 if(valid)out.number(value);else out.raw("null");
}
static void faultFreezeLabel(BoundedJson &out,const char *name,const char *label){
 out.raw(",");out.string(name);out.raw(":");
 if(label)out.string(label);else out.raw("null");
}
static void faultFreezeFrameWrite(BoundedJson &out,const egs_snapshot::Frame &f){
 using namespace egs_snapshot;
 out.raw("{\"odometerKm\":");if(f.defined&Distance)out.integer(f.odometerKm);else out.raw("null");
 faultFreezeValue(out,"batteryV",f.defined&Voltage,f.batteryDecivolts/10.0);
 faultFreezeValue(out,"temperatureC",f.defined&Temperature,f.temperatureC);
 faultFreezeValue(out,"outputRpm",f.defined&OutputSpeed,f.outputRpm);
 faultFreezeValue(out,"turbineRpm",f.defined&TurbineSpeed,f.turbineRpm);
 faultFreezeLabel(out,"actualGear",gearLabel(f.actualGear,false));
 faultFreezeLabel(out,"targetGear",gearLabel(f.targetGear,true));
 faultFreezeLabel(out,"selector",selectorLabel(f.selector));
 out.raw("}");
}
static void faultFreezeWrite(BoundedJson &out,uint32_t acceptedScan,uint16_t code){
 using namespace egs_snapshot;
 Snapshot f{};
 const bool found=acceptedScan&&readEgsPublishedFrame(acceptedScan,code,f);
 const bool available=found&&f.state==State::Available;
 out.raw(",\"freezeFrame\":{\"state\":");
 out.string(available?"available":found&&f.state==State::ReadFailed?"failed":"unavailable");
 out.raw(",\"history\":");
 if(available)out.string(f.history==History::FirstAndLast?"first-and-last":f.history==History::FirstOnly?"first-only":"unknown");
 else out.raw("null");
 out.raw(",\"first\":");if(available)faultFreezeFrameWrite(out,f.first);else out.raw("null");
 out.raw(",\"last\":");if(available&&f.history==History::FirstAndLast)faultFreezeFrameWrite(out,f.last);else out.raw("null");
 out.raw("}");
}
void faultCodeWrite(BoundedJson &out,uint8_t module,uint16_t code,uint8_t status,const DtcSubFault &sub,bool current,uint32_t acceptedScan){

 out.raw("{\"rawCode\":");out.integer(code);out.raw(",\"code\":");out.string(dtcCodeString(code).c_str());
 out.raw(",\"notificationId\":");out.integer(faultInbox.find(module,code));
 out.raw(",\"rawStatus\":");out.string(hex2(status).c_str());
 out.raw(",\"subFault\":{\"kind\":");
 out.string(sub.kind==DTC_CR2_MASK?"cr2-mask":sub.kind==DTC_EGS_SYMPTOM?"egs-symptom":"unknown");
 out.raw(",\"state\":");out.string(sub.state==DTC_DETAIL_OK?"known":sub.state==DTC_DETAIL_FAILED?"failed":sub.state==DTC_DETAIL_UNSUPPORTED?"unsupported":"unknown");
 out.raw(",\"value\":");if(sub.state==DTC_DETAIL_OK)out.integer(sub.value);else out.raw("null");
 out.raw(",\"nrc\":");if(sub.nrc)out.integer(sub.nrc);else out.raw("null");out.raw("}");
 if(current&&module==2)faultFreezeWrite(out,acceptedScan,code);
 out.raw("}");
}
void monitorFaultsSend(){
 uint8_t count=0,next=0;bool available=storeReady(),truncated=false,readOkay=true;size_t invalid=0;
 if(available){
  const char *path="/t1nlogs/dtc_events.csv";
  if(store().exists(path)){
   File file=store().open(path,FILE_READ);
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
     unsigned long epoch=0,uptime=0;unsigned module=0,raw=0;char kind[16]={},hex[15]={};int consumed=0;
     bool valid=sscanf(line,"%lu,%lu,%u,%15[^,],%14[0-9a-fA-F]%n",&epoch,&uptime,&module,kind,hex,&consumed)==5
       &&strlen(hex)==14&&(module==0||module==2)
       &&(!line[consumed]||(line[consumed]=='\r'&&!line[consumed+1]))
       &&(!strcmp(kind,"BASELINE")||!strcmp(kind,"NEW")||!strcmp(kind,"STATUS_CHANGED")||!strcmp(kind,"NOT_REPORTED")||!strcmp(kind,"SUBFAULT_CHANGED"));
     if(valid){
      uint8_t detailFields[4];for(uint8_t j=0;j<4;j++){char part[3]={hex[6+j*2],hex[7+j*2],0};detailFields[j]=(uint8_t)strtoul(part,nullptr,16);}
      if(detailFields[0]>2||detailFields[2]>3||(detailFields[2]==1&&detailFields[0]!=(module==0?1:2))){invalid++;line=end+1;continue;}
      hex[6]=0;raw=strtoul(hex,nullptr,16);FaultEventView &event=faultEvents[next];
      event.epoch=epoch;event.uptime=uptime;event.module=module;event.code=raw>>8;event.status=raw&255;
      event.detail={detailFields[0],detailFields[1],detailFields[2],detailFields[3]};
      event.offset=offset+(line-faultTail);strncpy(event.kind,kind,sizeof(event.kind));
      next=(next+1)%32;if(count<32)count++;else truncated=true;
     }else invalid++;
     line=end+1;
    }
   }
  }
 }
 web.sendHeader("Cache-Control","no-store");web.setContentLength(CONTENT_LENGTH_UNKNOWN);web.send(200,"application/json","");
 BoundedJson out(faultHttpSink);out.raw("{\"schemaVersion\":2,\"eventHistoryAvailable\":");out.raw(available&&readOkay?"true":"false");
 out.raw(",\"error\":");out.string(!available?"SD unavailable":!readOkay?"DTC event history read failed":"");
 out.raw(",\"truncated\":");out.raw(truncated?"true":"false");out.raw(",\"invalidRows\":");out.integer(invalid);
 out.raw(",\"notificationError\":");out.string(faultInboxError.c_str());
 out.raw(",\"notifications\":[");
 for(uint32_t i=0;i<faultInbox.count;i++){
  if(i)out.raw(",");const auto &notice=faultInbox.items[i];
  out.raw("{\"id\":");out.integer(notice.id);out.raw(",\"module\":");out.integer(notice.module);
  out.raw(",\"epoch\":");out.integer(notice.epoch);out.raw(",\"fault\":");faultCodeWrite(out,notice.module,notice.code,notice.status,notice.detail,false,0);out.raw("}");
 }
 {
  // "clear" keeps the engine's fields for older pages; "modules" lists each.
  const char *engine=faultClearBlocked(0),*transmission=faultClearBlocked(2);
  out.raw("],\"clear\":{\"module\":0,\"available\":");out.raw(engine[0]?"false":"true");
  out.raw(",\"reason\":");out.string(engine);
  out.raw(",\"modules\":[{\"module\":0,\"available\":");out.raw(engine[0]?"false":"true");out.raw(",\"reason\":");out.string(engine);
  out.raw("},{\"module\":2,\"available\":");out.raw(transmission[0]?"false":"true");out.raw(",\"reason\":");out.string(transmission);
  out.raw("}]}");
 }
 out.raw(",\"modules\":[");bool first=true;
 for(uint8_t module:{0,2}){
  if(!first)out.raw(",");first=false;const MonModule &snapshot=monModules[module];
  out.raw("{\"module\":");out.integer(module);out.raw(",\"baseline\":");out.raw(snapshot.dtcBaseline?"true":"false");
  out.raw(",\"lastScanEpoch\":");out.integer(snapshot.lastDtcEpoch);out.raw(",\"lastScanUptimeMs\":");out.integer(snapshot.lastDtcUptimeMs);
  out.raw(",\"codes\":[");for(uint8_t i=0;i<snapshot.dtcCount;i++){if(i)out.raw(",");faultCodeWrite(out,module,snapshot.codes[i],snapshot.statuses[i],snapshot.details[i],true,snapshot.acceptedDtcScan);}out.raw("]}");
 }
 out.raw("],\"events\":[");
 for(uint8_t i=0;i<count;i++){
  if(i)out.raw(",");const FaultEventView &event=faultEvents[(next+32-count+i)%32];
  out.raw("{\"id\":");out.integer(event.offset);out.raw(",\"module\":");out.integer(event.module);
  out.raw(",\"epoch\":");out.integer(event.epoch);out.raw(",\"uptimeMs\":");out.integer(event.uptime);
  out.raw(",\"type\":");out.string(event.kind);out.raw(",\"fault\":");faultCodeWrite(out,event.module,event.code,event.status,event.detail,false,0);out.raw("}");
 }
 out.raw("]}");out.flush();web.sendContent("");
}
