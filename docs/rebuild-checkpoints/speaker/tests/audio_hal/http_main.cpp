
static void complete(){
 web.fields={{"action","save"},{"revision",std::to_string(audibleRevision)},{"enabled","1"},{"customMute","0"},{"volume","15"},{"tone","1"}};
 for(int i=0;i<4;i++)for(auto p:std::vector<std::pair<String,String>>{{"Enabled","0"},{"Sensor","0"},{"Direction","0"},{"Threshold","230"},{"Hysteresis","5.4"},{"Debounce","2000"}})
  web.fields.push_back({"r"+std::to_string(i)+p.first,p.second});
}
static void set(const char *key,const char *value){for(auto &p:web.fields)if(p.first==key){p.second=value;return;}assert(false);}
int main(){
 fake::reset();audibleBegin();audibleWorkerInitialize();audibleTick();audibleStatus();
 assert(web.code==200&&web.body.find("rewired-abs23-touch-polled-audio-i2c1")!=std::string::npos);
 assert(web.body.find("\"ready\":true")!=std::string::npos&&web.body.find("\"soundMeasured\":false")!=std::string::npos);
 assert(!audibleRequestPending&&nvs.empty()&&!fake::amp&&!fake::writes);
 web.fields={{"action","preview"}};audibleAction();assert(web.code==202&&audibleRequestPending);audibleTick();audibleWorkerStep();
 assert(audibleScheduler.voice.priority==audible::Priority::Preview&&!audibleSettings.enabled);
 now+=180;audibleTick();audibleWorkerStep();assert(!fake::amp&&!fake::channels);
 complete();audibleAction();assert(web.code==202);audibleAction();assert(web.code==409);audibleTick();
 assert(audibleRead().settings.enabled&&audibleRead().settings.volume==15);persist();
 audible::Settings decoded;assert(audible::decode(nvs.data(),nvs.size(),decoded)&&decoded.enabled&&decoded.volume==15);
 audible::Request native;native.revision=audibleRevision;native.settings=audibleRead().settings;native.settings.volume=23;
 assert(audibleEnqueue(native));audibleTick();persist();audibleStatus();assert(web.body.find("\"volume\":23")!=std::string::npos);
 for(const char *bad:{"NaN","inf","1e2"," 230","230tail","999999999999999999999","-999","302.001"}){complete();set("r0Threshold",bad);audibleAction();assert(web.code==400&&!audibleRequestPending);}
 for(const char *bad:{"-1","41","1.5","999999999999999999999"}){complete();set("volume",bad);audibleAction();assert(web.code==400&&!audibleRequestPending);}
 complete();web.fields.push_back({"volume","1"});audibleAction();assert(web.code==400);
 complete();web.fields[0]={"unknown","save"};audibleAction();assert(web.code==400);
 complete();web.fields.pop_back();audibleAction();assert(web.code==400);
 complete();set("revision","1");audibleAction();assert(web.code==409);
 web.fields={{"action","preview"},{"extra","1"}};audibleAction();assert(web.code==400);
 // A codec/playback failure returns the existing honest unsupported response.
 now+=2000;web.fields={{"action","preview"}};audibleAction();assert(web.code==202);audibleTick();
 fake::failOn["pcm-write"]=fake::calls["pcm-write"]+1;audibleWorkerStep();audibleTick();audibleStatus();
 assert(web.body.find("\"ready\":false")!=std::string::npos&&web.body.find("\"soundMeasured\":false")!=std::string::npos);
 audibleAction();assert(web.code==501&&!audibleRequestPending&&!fake::amp);audibleOutput.shutdown();fake::clean();
 puts("rewired production HTTP: Ready/soundMeasured false, explicit preview, shared native/Web/NVS settings, complete/malformed/duplicate/stale fields, failure unavailable PASS");
}
