// Actual firmware HTTP handlers, no MCU, speaker, networking or diagnostic I/O.
#include <cassert>
#include <cstdio>
#include <iostream>
#include <string>
#include <utility>
#include <vector>
#include "../firmware/t1n_obd/audible_bridge.h"
#include "../firmware/t1n_obd/bounded_json.h"

class String : public std::string {
 public:
  using std::string::string;
  String(const std::string &s):std::string(s){}
  size_t length() const {return size();}
};

using Form=std::vector<std::pair<String,String>>;
static struct Web {
  Form form;
  std::string type, body, cache;
  int status=0;
  int args() const {return form.size();}
  String argName(int i) const {return form.at(i).first;}
  String arg(int i) const {return form.at(i).second;}
  String arg(const char *key) const {
    for(const auto &p:form)if(p.first==key)return p.second;
    return "";
  }
  void sendHeader(const char *key,const char *v) {
    if(std::string(key)=="Cache-Control")cache=v;
  }
  void setContentLength(size_t){}
  void send(int n,const char *m,const String &b){status=n;type=m;body=b;}
  void sendContent(const char *d,size_t n){body.append(d,n);}
  void sendContent(const char *d){body.append(d);}
} web;

static audible::View state;
static audible::Request queued;
static unsigned calls=0;
static bool accept=true;
static audible::View audibleRead(){return state;}
static bool audibleEnqueue(const audible::Request &r){++calls;if(!accept)return false;queued=r;return true;}
static const char *FIRMWARE_VERSION="offline-audible-test";
constexpr size_t CONTENT_LENGTH_UNKNOWN=SIZE_MAX;
#define CONFIG_IDF_TARGET_ESP32P4 1
#include "../firmware/t1n_obd/39_speaker_api.ino"

static Form browserSave(){
  Form f={{"action","save"},{"revision","23"},{"enabled","1"},{"customMute","0"},{"volume","100"},{"tone","2"}};
  for(unsigned i=0;i<4;i++){
    const auto stem="r"+std::to_string(i);
    f.emplace_back(stem+"Enabled","1");f.emplace_back(stem+"Sensor","0");
    f.emplace_back(stem+"Direction","0");f.emplace_back(stem+"Threshold","230");
    f.emplace_back(stem+"Hysteresis","5.4");f.emplace_back(stem+"Debounce","2000");
  }
  return f;
}
static void action(Form data,int code,unsigned before,unsigned added=0){
  assert(calls==before);web.form=std::move(data);audibleAction();
  if(web.status!=code)std::fprintf(stderr,"expected %d, got %d: %s\n",code,web.status,web.body.c_str());
  assert(web.status==code&&calls==before+added&&web.type=="application/json");
}

int main(int argc,char **argv){
  {
    // Distinct default rules; old identical unused slots are upgraded, edited or enabled ones kept.
    audible::Settings s;
    assert(s.rules[0].threshold==225&&s.rules[1].sensor==audible::Sensor::Oil&&s.rules[3].sensor==audible::Sensor::Rpm&&!s.rules[3].enabled);
    for(const auto &r:s.rules)assert(audible::validRule(r));
    for(auto &r:s.rules)r=audible::CustomRule{};
    s.rules[2].enabled=true;s.rules[3].threshold=231;
    assert(audible::upgradeUnusedRules(s)&&s.rules[0].threshold==225&&s.rules[1].sensor==audible::Sensor::Oil);
    assert(s.rules[2].enabled&&s.rules[2].threshold==230&&s.rules[3].threshold==231&&!audible::upgradeUnusedRules(s));
  }
  state.revision=23;state.hardware=audible::HardwareStatus::Ready;
  state.savedRevision=23;
  // Offline browser tests consume the real GET schema and submit their exact
  // URL-encoded forms to this handler. No server, sockets, MCU or audio output.
  if(argc==2&&std::string(argv[1])=="--status"){
    audibleStatus();std::cout<<web.body;return 0;
  }
  if(argc==2&&std::string(argv[1])=="--form"){
    std::string raw;std::getline(std::cin,raw);
    auto decode=[](const std::string &text){
      std::string out;
      for(size_t i=0;i<text.size();++i){
        if(text[i]=='+')out+=' ';
        else if(text[i]=='%'&&i+2<text.size()){
          unsigned n=0;assert(std::sscanf(text.substr(i+1,2).c_str(),"%x",&n)==1);out+=char(n);i+=2;
        }else out+=text[i];
      }
      return out;
    };
    for(size_t start=0;start<raw.size();){
      const auto end=raw.find('&',start),eq=raw.find('=',start);
      assert(eq!=std::string::npos&&(end==std::string::npos||eq<end));
      web.form.emplace_back(decode(raw.substr(start,eq-start)),decode(raw.substr(eq+1,end==std::string::npos?end:end-eq-1)));
      if(end==std::string::npos)break;
      start=end+1;
    }
    audibleAction();std::cout<<web.status<<'\t'<<web.body;return 0;
  }
  audibleStatus();assert(web.status==200&&web.cache=="no-store"&&calls==0);
  assert(web.body.find("\"revision\":23")!=std::string::npos);
  assert(web.body.find("\"id\":\"custom4\"")!=std::string::npos);
  assert(web.body.find("\"soundMeasured\":false")!=std::string::npos);
  assert(web.body.find("\"value\":0")==std::string::npos);
  auto form=browserSave();
  action(form,202,0,1);
  assert(queued.command==audible::Command::Save&&queued.revision==23&&queued.settings.volume==100);
  assert(queued.settings.rules[3].enabled&&queued.settings.rules[3].threshold==230);
  auto wrong=form;wrong[1].second="22";action(wrong,409,1);
  wrong=form;wrong[4].second="0";action(wrong,202,1,1);
  assert(queued.settings.volume==0);
  wrong=form;wrong[4].second="101";action(wrong,400,2);
  wrong=form;wrong.pop_back();action(wrong,400,2);
  wrong=form;wrong.back().first="unknown";action(wrong,400,2);
  wrong=form;wrong.back().first=wrong.front().first;action(wrong,400,2);
  wrong=form;for(unsigned i=0;i<4;i++)wrong.emplace_back(std::to_string(i),"unexpected");
  action(wrong,400,2);
  action({{"action","preview"},{"volume","100"}},400,2);
  action({{"action","preview"}},202,2,1);assert(queued.command==audible::Command::Preview);
  assert(queued.tone==audible::Tone::Count);
  action({{"action","preview"},{"tone","3"}},202,3,1);assert(queued.command==audible::Command::Preview&&queued.tone==audible::Tone::Rising);
  action({{"action","preview"},{"tone","4"}},400,4);
  action({{"action","preview"},{"sound","1"}},400,4);
  state.hardware=audible::HardwareStatus::Failed;
  action({{"action","preview"}},501,4);
  action({{"action","ack"},{"id","custom4"},{"generation","41"}},202,4,1);
  assert(queued.command==audible::Command::Acknowledge&&queued.rule==3&&queued.generation==41);
  action({{"action","ack"},{"id","wrong"},{"generation","41"}},400,5);
  accept=false;action(form,409,5,1);
  assert(web.body.find("queued")==std::string::npos);
  std::puts("Audio HTTP: browser save form, volume boundaries, malformed and stale forms, preview and acknowledgement PASS");
}
