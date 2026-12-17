#if defined(CONFIG_IDF_TARGET_ESP32P4)
#include "audible_form.h"
#include "release_profile.h"
static void audibleStatus(){
 const auto v=audibleRead();
 web.sendHeader("Cache-Control","no-store");web.setContentLength(CONTENT_LENGTH_UNKNOWN);web.send(200,"application/json","");
 BoundedJson out([](const char*d,size_t n,void*){web.sendContent(d,n);});
 out.raw("{\"schemaVersion\":1,\"firmware\":");out.string(FIRMWARE_VERSION);
 out.raw(",\"profile\":");out.string(T1N_RELEASE_PROFILE);
 out.raw(",\"hardware\":");out.string(audible::hardwareText(v.hardware));
 out.raw(",\"ready\":");out.raw(v.hardware==audible::HardwareStatus::Ready?"true":"false");
 out.raw(",\"soundMeasured\":false,\"revision\":");out.integer(v.revision);
 out.raw(",\"response\":");out.integer(v.response);
 out.raw(",\"savedRevision\":");out.integer(v.savedRevision);
 out.raw(",\"saving\":");out.raw(v.saving?"true":"false");
 out.raw(",\"saveFailed\":");out.raw(v.saveFailed?"true":"false");
 out.raw(",\"message\":");out.string(v.message);
 out.raw(",\"enabled\":");out.integer(v.settings.enabled);
 out.raw(",\"customMute\":");out.integer(v.settings.customMute);
 out.raw(",\"volume\":");out.integer(v.settings.volume);
 out.raw(",\"tone\":");out.integer((uint8_t)v.settings.tone);
 out.raw(",\"sensors\":[");
 for(uint8_t i=0;i<(uint8_t)audible::Sensor::Count;i++){
  const auto&s=audible::Sensors[i];if(i)out.character(',');out.raw("{\"label\":");out.string(s.label);
  out.raw(",\"unit\":");out.string(s.unit);out.raw(",\"min\":");out.number(s.min);out.raw(",\"max\":");out.number(s.max);out.character('}');
 }
 out.raw("],\"rules\":[");
 for(uint8_t i=0;i<audible::CustomCount;i++){
  const auto&r=v.settings.rules[i];const auto&s=v.custom[i];if(i)out.character(',');
  out.raw("{\"id\":");out.string(audible::CustomIds[i]);
  out.raw(",\"enabled\":");out.integer(r.enabled);out.raw(",\"sensor\":");out.integer((uint8_t)r.sensor);
  out.raw(",\"direction\":");out.integer((uint8_t)r.direction);out.raw(",\"threshold\":");out.number(r.threshold);
  out.raw(",\"hysteresis\":");out.number(r.hysteresis);out.raw(",\"debounce\":");out.integer(r.debounceMs);
  out.raw(",\"active\":");out.raw(s.active?"true":"false");out.raw(",\"acknowledged\":");out.raw(s.acknowledged?"true":"false");
  out.raw(",\"fresh\":");out.raw(s.fresh?"true":"false");out.raw(",\"generation\":");out.integer(s.generation);
  out.raw(",\"value\":");if(s.sampleMs)out.number(s.value);else out.raw("null");out.character('}');
 }
 out.raw("]}");out.flush();web.sendContent("");
}
static void audibleAction(){
 // Fixed form protocol. No JSON heap parser, implicit coercion or raw commands.
 auto reject=[](int status,const char *error){web.send(status,"application/json",String("{\"error\":\"")+error+"\"}");};
 if(web.args()>audible::SaveFormFields){reject(400,"Too many fields");return;}
 size_t total=0;
 for(int i=0;i<web.args();i++){
  if(web.argName(i).length()>23||web.arg(i).length()>20){reject(400,"Field too long");return;}
  total+=web.argName(i).length()+web.arg(i).length();
  for(int j=0;j<i;j++)if(web.argName(i)==web.argName(j)){reject(400,"Duplicate field");return;}
 }
 if(total>1024){reject(400,"Form too large");return;}
 const String action=web.arg("action");audible::Request r;
 if(action=="save"){
  if(web.args()!=audible::SaveFormFields){reject(400,"Complete settings required");return;}
  // Keep returned c_str valid for each parse call; no pointer survives get().
  String field;
  if(!audible::parseForm([&](const char*key){field=web.arg(key);return field.c_str();},r)){reject(400,"Invalid settings");return;}
  if(r.revision!=audibleRead().revision){reject(409,"Settings changed; refresh");return;}
 }else if(action=="preview"){
  // Optional tone: preview one before choosing it.
  uint32_t tone=uint32_t(audible::Tone::Count);
  if(web.args()>2||(web.args()==2&&(!web.arg("tone").length()||!audible::unsignedField(web.arg("tone").c_str(),tone)||tone>=uint32_t(audible::Tone::Count)))){reject(400,"Unexpected preview fields");return;}
  if(audibleRead().hardware!=audible::HardwareStatus::Ready){reject(501,"Unsupported: speaker driver unavailable");return;}
  r.command=audible::Command::Preview;r.tone=audible::Tone(tone);
 }else if(action=="ack"){
  if(web.args()!=3||!audible::unsignedField(web.arg("generation").c_str(),r.generation)||!r.generation){reject(400,"Invalid episode");return;}
  bool found=false;for(uint8_t i=0;i<audible::CustomCount;++i)if(web.arg("id")==audible::CustomIds[i]){r.rule=i;found=true;break;}
  if(!found){reject(400,"Invalid alert id");return;}r.command=audible::Command::Acknowledge;
 }else{reject(400,"Unknown action");return;}
 if(!audibleEnqueue(r)){reject(409,"Controls busy; retry");return;}
 web.send(202,"application/json","{\"queued\":true}");
}
#endif
