// Latest individual records from the existing recent journal. No new database,
// no per-request SD scan, no stored JSON and no growing heap cache.
#include "saved_sensor_units.h"
void savedValuesSend(){
 web.sendHeader("Cache-Control","no-store");
 String mod=web.arg("module"),page=web.arg("offset");
 if(mod.length()!=1||mod[0]<'0'||mod[0]>'5'){historyQueryError(400,"INVALID_MODULE","Choose a module from 0 to 5");return;}
 if(page.length()>3){historyQueryError(400,"INVALID_OFFSET","Invalid saved-value offset");return;}
 unsigned offset=0;
 for(unsigned i=0;i<page.length();i++){if(page[i]<'0'||page[i]>'9'||offset>160){historyQueryError(400,"INVALID_OFFSET","Invalid saved-value offset");return;}offset=offset*10+page[i]-'0';}
 if(offset>160){historyQueryError(400,"INVALID_OFFSET","Invalid saved-value offset");return;}
 if(!hReady||!storeReady()||hError.length()){historyQueryError(503,"HISTORY_UNAVAILABLE","microSD history is unavailable or reporting an error");return;}
 // Opening the journal detects a missing/unreadable backend before serving its
 // persisted-record cache. Cached readings are never an error fallback.
 File journal=store().open(historyPath(hRings[0].path),"r");
 if(!journal&&hRings[0].used){hReadErrors++;hError="Cannot read recent SD journal";historyQueryError(503,"HISTORY_READ_FAILED","Cannot open recent SD journal");return;}
 uint8_t probe=0;
 if(journal&&hRings[0].used&&journal.read(&probe,1)!=1){journal.close();hReadErrors++;hError="Cannot read recent SD journal";historyQueryError(503,"HISTORY_READ_FAILED","Cannot read recent SD journal");return;}
 if(journal)journal.close();
 const uint8_t module=mod[0]-'0';const uint32_t now=historyNow();
 unsigned found=0,sent=0;bool more=false;
 web.setContentLength(CONTENT_LENGTH_UNKNOWN);web.send(200,"application/json","");
 BoundedJson out([](const char *data,size_t length,void*){web.sendContent(data,length);});
 out.raw("{\"ok\":true,\"schemaVersion\":1,\"storage\":\"microSD\",\"source\":\"persisted-record-cache\",\"module\":");out.integer(module);
 out.raw(",\"moduleName\":");out.string(moduleName((ModuleId)module).c_str());
 out.raw(",\"clockValid\":");out.raw(now?"true":"false");out.raw(",\"now\":");out.integer(now);out.raw(",\"items\":[");
 forEachSensor([&](const char *id,const char *label,const ValueState &){
  HistorySensor *saved=nullptr;uint32_t key=historyKey(module,id);
  for(auto &candidate:hSensors)if(candidate.key==key){saved=&candidate;break;}
  if(!saved||!saved->recentSet||saved->recentSlot==UINT16_MAX)return;
  if(found++<offset)return;
  if(sent==32){more=true;return;}
  if(sent++)out.raw(",");
  const char *unit=saved->savedUnit<sizeof(hUnitNames)/sizeof(hUnitNames[0])?hUnitNames[saved->savedUnit]:savedSensorUnit(module,id);
  out.raw("{\"id\":");out.string(id);out.raw(",\"label\":");out.string(label);
  out.raw(",\"value\":");out.number(saved->lastSaved);out.raw(",\"unit\":");out.string(unit?unit:"");
  out.raw(",\"unitKnown\":");out.raw(unit?"true":"false");out.raw(",\"recordedEpoch\":");out.integer(saved->lastWrite);
  out.raw(",\"valid\":true,\"source\":\"microSD\",\"ageMs\":");
  if(now>=saved->lastWrite&&now)out.number((double)(now-saved->lastWrite)*1000.0);else out.raw("null");
  out.raw(",\"stale\":");out.raw(!now||now<saved->lastWrite||now-saved->lastWrite>24?"true":"false");
  out.raw(",\"state\":\"neutral\"}");
 },(ModuleId)module);
 out.raw("],\"count\":");out.integer(sent);out.raw(",\"nextOffset\":");if(more)out.integer(offset+sent);else out.raw("null");
 out.raw(",\"recording\":{\"minimumChangeSeconds\":10,\"heartbeatSeconds\":1800}}");out.flush();web.sendContent("");
}
