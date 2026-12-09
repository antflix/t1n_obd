#include "../firmware/t1n_obd/operator_runner.h"
#include <cassert>
#include <string>
#include <vector>
#include <sstream>
#include <iostream>
#include <iomanip>
#include <algorithm>
#include <string_view>
using namespace optest;
struct Fake final:IO {
 std::string mode="normal";std::vector<std::string> writes;int saved=0,releases=0,teardowns=0;bool usable=true,sameEngineSession=true;uint32_t replyDelay=0;
 bool available()override{return usable;}
 bool engineOutputSessionCurrent(int id)override{return sameEngineSession&&operator_engine_output::guide(id);}
 int fixtureId=0;
 bool connect(int id)override{fixtureId=id;return mode!="disconnected"&&mode!="cleanup_disconnected";}
 bool persist(int n)override{if(mode=="persist_failed"||(mode=="clear_failed"&&!n))return false;saved=n;return true;}
 uint32_t afterRequest(uint32_t now)override{return now+replyDelay;}
 void teardown()override{teardowns++;sameEngineSession=false;}void release()override{releases++;}void keepalive()override{}
 Reply request(const uint8_t *q,size_t n,uint8_t *out,size_t &size)override{
  std::ostringstream s;for(size_t i=0;i<n;i++){if(i)s<<' ';s<<std::hex<<std::uppercase<<std::setfill('0')<<std::setw(2)<<int(q[i]);}writes.push_back(s.str());auto p=s.str();size=0;
  if(operator_abs::guide(fixtureId)){
   assert(operator_abs::allows(fixtureId,q,n));
   const bool before=n==3&&!memcmp(q,abs_off::kStatus,n);
   if(n==112){assert(saved==fixtureId);if(mode=="download_missing")return Reply::PendingTimeout;out[0]=0x7b;out[1]=0;size=2;return Reply::Accepted;}
   if(n==13){
    assert(saved==fixtureId);
    const bool start=!memcmp(q,abs_pulse::kOn,n)||!memcmp(q,operator_abs::indicatorOn,n);
    if(start&&mode=="start_missing")return Reply::NoResponse;
    if(!start&&mode=="stop_missing")return Reply::NoResponse;
    out[0]=0x73;out[1]=0x23;out[2]=0;size=3;return Reply::Accepted;
   }
   memset(out,0,11);out[0]=0x6a;out[1]=q[2];size=11;
   if((q[2]==1&&mode=="moving")||(q[2]==4&&mode=="engine_running"))out[3]=39;
   if(before&&(mode=="pump_running"||mode=="post_running"))out[6]=0xff;
   return Reply::Accepted;
  }
  if(n==7&&operator_hbm::allowed(q,n)){
   assert(saved==55);
   const bool fan=!memcmp(q,operator_hbm::fan,7);
   if(mode=="all_missing"||(fan&&mode=="start_missing")||(fan&&mode=="second_missing"&&writes.size()==3)||
    (fan&&mode=="pending_start")||(q[0]==0x10&&mode=="entry_missing")||
    (!memcmp(q,operator_hbm::zero,7)&&mode=="stop_missing")||(q[0]==0x20&&mode=="release_missing"))return Reply::NoResponse;
   if(fan&&mode=="rejected"){out[0]=0x7f;out[1]=q[0];out[2]=0x22;size=3;return classify(q,n,out,size);}
   out[0]=uint8_t(q[0]+0x40);out[1]=q[1];size=q[0]==0x20?1:2;return classify(q,n,out,size);
  }
  bool on=(p.rfind("30 10 07 FF ",0)==0&&p!="30 10 07 FF 00")||p=="31 23 01 00 00 00 00 00"||p=="31 23 02"||p=="31 23 06"||p=="31 23 03 00"||p=="31 23 03 01"||p=="2F 00 04 01"||p=="31 01"||(n==5&&operator_engine_output::allows(saved,q,n));
  if(mode=="start_missing"&&on)return Reply::NoResponse;
  if(mode=="stop_missing"&&(p=="32 23 01"||p=="30 10 07 FF 00"||p=="2F 00 04 00"||p=="32 01"))return Reply::NoResponse;
  if(mode=="release_missing"&&(p=="30 10 00"||p=="30 54 00"))return Reply::NoResponse;
  if(mode=="stale"&&(p=="2A 01 01"||p=="21 01"))return Reply::NoResponse;
  if(mode=="rejected"&&on){out[0]=0x7F;out[1]=q[0];out[2]=0x22;size=3;return classify(q,n,out,size);}
  if(n==2&&operator_tempmatik::allows(q,n)){
   assert(saved==8);
   out[0]=uint8_t(q[0]+0x40);out[1]=mode=="wrong_local_id"?2:1;size=2;
  }
  else if(q[0]==0x31){out[0]=q[2]==2?0x73:0x71;out[1]=0x23;size=2;}
  else if(q[0]==0x32){out[0]=0x72;out[1]=0x23;size=2;}
  else if(q[0]==0x30){out[0]=0x70;size=1;}
  else if(q[0]==0x2F){out[0]=0x6F;out[1]=0;out[2]=4;size=3;}
  else {const uint8_t b[]={0x6A,1,0xFF,180,0x2C,0};memcpy(out,b,6);size=6;}
  return classify(q,n,out,size);
 }
};
static void initial(Runner &r,int id,uint32_t t=0){assert(r.start(id,true,t));r.tick(t);r.tick(t+1);}
static void cleanup(Runner &r,uint32_t t=20){r.tick(t);r.tick(t+1);r.tick(t+2);}
static void unit(){
 int enabled=0;for(const auto &g:OP_GUIDES){Fake f;Runner r(f);assert(!r.start(g.id,false,0));assert(f.writes.empty());if(!g.enabled){assert(!r.start(g.id,true,0));assert(strlen(g.reason)>50);continue;}enabled++;
  initial(r,g.id);assert(r.observation==0);assert(!r.start(g.id,true,1));assert(!r.stop(r.job+1));
  if(operator_abs::guide(g.id)){
   for(uint32_t t=2;t<=5;t++)r.tick(t);
   assert(r.state==State::Running);r.tick(2005);cleanup(r,2006);
   assert(!r.owns()&&f.writes.size()==size_t(g.id==52?6:7));continue;
  }
  if(g.id==55){
   r.tick(2);r.tick(3);assert(r.state==State::Running);
   r.tick(10002);cleanup(r,10003);assert(!r.owns()&&f.writes.size()==5);
   continue;
  }
  if(g.id==28){assert(f.writes[0]=="2A 01 01");assert(r.next(r.job,2));r.tick(2);assert(f.writes[1]=="2F 00 04 01");}
  if(g.id==12){assert(r.next(r.job,2));r.tick(2);assert(f.writes[1]=="31 23 03 01");}
  assert(r.stop(r.job));cleanup(r);assert(r.state==State::Stopped);assert(!r.owns());assert(!f.saved);assert(r.observe(r.job,2));assert(r.observation==2);
  if(Runner::hvacGuide(g.id)){assert(f.writes[f.writes.size()-2]=="30 10 07 FF 00");assert(f.writes.back()=="30 10 00");}
  if(g.id==29)assert(f.writes.size()==1);
 }assert(enabled==18);
 const char *starts[]={"30 10 07 FF 02","30 10 07 FF 04","30 10 07 FF 08","30 10 07 FF 10","30 10 07 FF 20","30 10 07 FF 40"};
 for(int id=1;id<=6;++id){
  Fake f;f.replyDelay=800;Runner r(f);initial(r,id);
  assert(f.saved==id && f.writes.size()==1 && f.writes[0]==starts[id-1]);
  const uint32_t deadline=(id==6?5801:id==3?20001:2001);
  r.tick(deadline-1);assert(f.writes.size()==1 && r.state==State::Running);
  r.tick(deadline);assert(r.state==State::Stopping);cleanup(r,deadline+1);
  assert((f.writes==std::vector<std::string>{starts[id-1],"30 10 07 FF 00","30 10 00"})&&!r.owns());
 }
 {Fake f;Runner r(f);initial(r,9);assert(f.writes.size()==1&&f.writes[0]=="31 23 01 00 00 00 00 00");
  r.tick(20001);cleanup(r,20002);assert(f.writes.size()==2&&f.writes[1]=="32 23 01"&&!r.owns());}
 for(const char *mode:{"start_missing","rejected"}){Fake f;f.mode=mode;Runner r(f);initial(r,1);assert(r.state==State::Stopping);cleanup(r);assert(r.state==State::Stopped);assert(f.writes.size()==3);assert(r.command!=Reply::Accepted);}
 {Fake f;f.mode="stop_missing";Runner r(f);initial(r,10);assert(r.command==Reply::Accepted);r.stop(r.job);cleanup(r);assert(r.state==State::StopUnconfirmed);assert(!r.start(1,true,0));auto n=f.writes.size();r.tick(100000);assert(f.writes.size()==n);assert(!r.recover(r.job,false));assert(r.recover(r.job,true));assert(r.state==State::Recovered);assert(r.cleanup==Reply::NoResponse);}
 {Fake f;f.mode="stop_missing";Runner r(f);initial(r,1);r.stop(r.job);cleanup(r);assert(r.state==State::StopUnconfirmed&&r.cleanup==Reply::NoResponse&&r.offReply==Reply::NoResponse&&r.releaseReply==Reply::Accepted);}
 {Fake f;f.mode="release_missing";Runner r(f);initial(r,3);r.stop(r.job);cleanup(r);assert(r.state==State::StopUnconfirmed);assert(f.writes.size()==3);f.mode="normal";r.stop(r.job);cleanup(r,30);assert(!r.owns());}
 {Fake f;Runner r(f);initial(r,1,0xFFFFFF00);r.tick(0x00000700);cleanup(r,0x00000710);assert(!r.owns());assert(f.writes.size()==3);}
 {Fake f;Runner r(f);initial(r,29);assert(r.fresh&&r.sample[0]==255);f.mode="stale";r.tick(1001);assert(!r.fresh&&r.hasSample&&r.sample[0]==255);r.stop(r.job);assert(f.writes.size()==2);}
 {Fake f;Runner r(f);initial(r,28);assert(!r.next(r.job,4000));r.stop(r.job);assert(!r.owns());assert(f.writes.size()==1);}
 for(const char *mode:{"disconnected","persist_failed"}){Fake f;f.mode=mode;Runner r(f);initial(r,1);assert(!r.owns());assert(f.writes.empty());}
 {Fake f;f.mode="clear_failed";Runner r(f);initial(r,10);r.stop(r.job);cleanup(r);assert(r.state==State::StopUnconfirmed);assert(f.saved==10);}
 {Fake f;Runner r(f);r.restore(10);assert(r.owns());r.tick(100);assert(f.writes.empty());r.stop(r.job);cleanup(r);assert(!r.owns());assert(f.writes.size()==1&&f.writes[0]=="32 23 01");}
 {uint8_t q[]={0x31,0x23,2},p[]={0x73,0x23};assert(classify(q,3,p,2)==Reply::Accepted);q[0]=0x32;assert(classify(q,3,p,2)==Reply::Invalid);q[0]=0x31;q[2]=6;assert(classify(q,3,p,2)==Reply::Invalid);}
 {Fake f;f.replyDelay=800;Runner r(f);initial(r,8);
  assert(r.deadline==90801&&r.pollAt==1801&&f.saved==8);
  r.tick(1800);assert(f.writes.size()==1);
  r.tick(1801);assert(r.state==State::Running&&!r.hasSample&&f.writes.back()=="21 01");
  r.tick(90801);assert(r.state==State::Stopping);
  cleanup(r,90802);
  assert((f.writes==std::vector<std::string>{"31 01","21 01","32 01"}));
  assert(!r.owns()&&f.saved==0&&f.teardowns==1&&f.releases==1);
 }
 for(const char *failed:{"start_missing","rejected","wrong_local_id"}){
  Fake f;f.mode=failed;Runner r(f);initial(r,8);assert(r.state==State::Stopping);
  f.mode="normal";cleanup(r);assert(!r.owns());
  assert((f.writes==std::vector<std::string>{"31 01","32 01"}));
 }
 {Fake f;Runner r(f);initial(r,8);f.mode="stale";r.tick(1001);cleanup(r,1010);
  assert(r.state==State::NoResponse&&!r.owns()&&f.teardowns==1);}
 for(const char *failed:{"stop_missing","cleanup_disconnected"}){
  Fake f;Runner r(f);initial(r,8);f.mode=failed;r.stop(r.job);cleanup(r);
  assert(r.state==State::StopUnconfirmed&&f.saved==8&&f.teardowns==1&&r.owns());
  assert(!r.recover(r.job,false));f.mode="normal";r.stop(r.job);cleanup(r,30);
  assert(!r.owns()&&f.writes.back()=="32 01");
 }
 {Fake f;f.saved=8;Runner r(f);r.restore(8);r.tick(1);assert(f.writes.empty());
  r.stop(r.job);cleanup(r);assert((f.writes==std::vector<std::string>{"32 01"})&&!r.owns());}
 {Fake f;Runner r(f);initial(r,8,0xfffffff0);r.tick(0x3d9);
  assert(r.state==State::Running&&f.writes.size()==2&&f.writes[1]=="21 01");}
 for(int id:{56,57}){
  const std::string prefix=id==56?"30 11 07":"30 12 07",first=prefix+" 01 F4",second=prefix+" 25 1C";
  {Fake f;f.replyDelay=90;Runner r(f);initial(r,id);
   assert(r.state==State::Running&&r.deadline==5091&&f.saved==id);
   assert((f.writes==std::vector<std::string>{first}));
   r.tick(1090);assert(f.writes.size()==1);
   for(auto t:{1091,2181,3271,4361})r.tick(t);
   r.tick(5090);assert(r.state==State::Running);
   r.tick(5091);assert(r.state==State::Stopping);
   cleanup(r,5092);
   assert((f.writes==std::vector<std::string>{first,first,second,first,second,second,"30 54 00"}));
   assert(!r.owns()&&f.saved==0&&f.teardowns==1&&f.releases==1);
  }
  for(const char *failure:{"start_missing","rejected"}){
   Fake f;f.mode=failure;Runner r(f);initial(r,id);
   assert(r.state==State::Stopping);
   f.mode="normal";cleanup(r);
   assert((f.writes==std::vector<std::string>{first,"30 54 00"})&&!r.owns());
  }
  {Fake f;Runner r(f);initial(r,id);f.sameEngineSession=false;
   assert(r.stop(r.job));cleanup(r);assert((f.writes==std::vector<std::string>{first,"30 54 00"})&&!r.owns());
  }
  {Fake f;Runner r(f);initial(r,id);f.mode="release_missing";r.stop(r.job);cleanup(r);
   assert(r.state==State::StopUnconfirmed&&f.saved==id&&f.teardowns==1);
   f.mode="normal";r.stop(r.job);cleanup(r,100);
   assert((f.writes==std::vector<std::string>{first,second,"30 54 00","30 54 00"})&&!r.owns());
  }
  {Fake f;Runner r(f);r.restore(id);f.saved=id;
   r.tick(0);assert(f.writes.empty());r.stop(r.job);cleanup(r);
   assert((f.writes==std::vector<std::string>{"30 54 00"})&&!r.owns());
  }
 }
 const std::vector<std::string> heater={"10 01 FF FF FF FF FF","31 02 00 7D 00 00 00","31 02 00 7D 00 00 00","31 02 00 00 00 00 00","20 FF FF FF FF FF FF"};
 for(const char *mode:{"normal","start_missing","second_missing","entry_missing","rejected","all_missing","stop_missing","release_missing","clear_failed"}){
  Fake f;f.mode=mode;Runner r(f);initial(r,55);r.tick(2);r.tick(3);
  if(r.state==State::Running){r.tick(10001);assert(r.state==State::Running);r.tick(10002);}
  cleanup(r,10003);
  assert(r.observation==0&&f.saved==(r.owns()?55:0)&&f.teardowns==1);
  assert(f.writes.back()==heater[4]&&f.writes[f.writes.size()-2]==heater[3]);
  if(f.mode=="normal")assert(f.writes==heater&&r.state==State::Stopped);
  if(f.mode=="entry_missing"||f.mode=="all_missing")assert(f.writes.size()==3&&!r.commandSent);
  if(f.mode=="start_missing"||f.mode=="rejected")assert(f.writes.size()==4);
  if(r.owns()){
   assert(r.state==State::StopUnconfirmed);auto n=f.writes.size();
   r.tick(100000);assert(f.writes.size()==n);
   f.mode="normal";assert(r.stop(r.job));cleanup(r,100002);assert(!r.owns()&&f.writes.size()==n+2);
  }
 }
 for(int phase:{0,1,2,3}){
  Fake f;Runner r(f);assert(r.start(55,true,0));
  for(int i=0;i<phase;i++)r.tick(i);
  r.stop(r.job);cleanup(r,10);assert(!r.owns());
  if(phase<2)assert(f.writes.empty());else assert(f.writes.back()==heater[4]);
 }
 {Fake f;Runner r(f);f.saved=55;r.restore(55);r.tick(1);assert(f.writes.empty());
  r.stop(r.job);cleanup(r);assert((f.writes==std::vector<std::string>{heater[3],heater[4]})&&!r.owns());}
 {Fake f;Runner r(f);initial(r,55,0xfffffff0u);r.tick(0xfffffff2u);r.tick(0xfffffff3u);
  r.tick(0x2701u);assert(r.state==State::Running);
  r.tick(0x2702u);cleanup(r,0x2703u);assert(!r.owns()&&f.writes==heater);}
 for(int id:{52,53}){
  for(const char* mode:{"moving","engine_running","pump_running","persist_failed","download_missing","start_missing","stop_missing","normal"}){
   Fake f;f.mode=mode;Runner r(f);initial(r,id);
   for(uint32_t t=2;t<=5;t++)r.tick(t);
   if(r.state==State::Running){
    r.tick(2004);assert(r.state==State::Running);
    r.tick(2005);assert(r.state==State::Stopping);
   }
   cleanup(r,2010);
   std::string status(mode);
   auto count=[&](std::string_view prefix){
    return std::count_if(f.writes.begin(),f.writes.end(),[&](const auto &v){return v.rfind(prefix,0)==0;});
   };
   if(status=="moving"||status=="engine_running"||status=="pump_running"||status=="persist_failed")assert(!r.owns()&&!count("3B")&&!count("31"));
   if(status=="normal")assert(r.state==State::Stopped&&!r.owns()&&count("3B")==1&&count("31")==2);
   if(status=="download_missing")assert(!r.owns()&&!r.commandSent&&count("31")==1);
   if(status=="start_missing")assert(!r.owns()&&r.state==State::NoResponse&&count("31")==2);
   if(status=="stop_missing"){assert(r.state==State::StopUnconfirmed&&r.owns());f.mode="normal";r.stop(r.job);cleanup(r,2110);assert(!r.owns()&&count("31")==3);}
  }
  {Fake f;Runner r(f);initial(r,id);r.tick(2);r.tick(3);r.tick(7004);assert(!r.owns()&&f.writes.size()==3);}
  {Fake f;Runner r(f);initial(r,id);r.tick(2);r.tick(3);r.tick(4);r.tick(4000);cleanup(r,4010);assert(!r.commandSent&&f.writes.size()==size_t(id==52?5:6));}
  {Fake f;Runner r(f);f.saved=id;r.restore(id);r.tick(0);assert(f.writes.empty());r.stop(r.job);cleanup(r);assert(!r.owns()&&f.writes.size()==size_t(id==52?1:2));}
 }
 {Fake f;Runner r(f);initial(r,53);for(uint32_t t=2;t<=5;t++)r.tick(t);r.tick(2005);f.mode="post_running";cleanup(r,2006);assert(r.owns()&&r.state==State::StopUnconfirmed);}
 std::cout<<"30 catalog cases; 18 recipes; fixed KM20 gates and cleanup; dedicated Tempmatik, OM612 and heater fan outputs; cleanup/lost reply/rejection/stale/cancel/reboot/persist failure/job isolation/wraparound PASS\n";
}
static void status(const Runner &r,const Fake &f,bool ok){
 std::cout<<"{\"ok\":"<<(ok?"true":"false")<<",\"id\":"<<r.id<<",\"job\":"<<r.job<<",\"state\":"<<std::quoted(name(r.state))<<",\"pending\":"<<(r.owns()?"true":"false")<<",\"active\":"<<(r.active()?"true":"false")<<",\"message\":"<<std::quoted(r.message)<<",\"command\":"<<std::quoted(r.commandSent?name(r.command):"not sent")<<",\"cleanup\":"<<std::quoted(r.stopAttempted?name(r.cleanup):"not attempted")<<",\"startReply\":"<<std::quoted(r.startRaw)<<",\"stopReply\":"<<std::quoted(r.stopRaw)<<",\"observation\":"<<r.observation<<",\"fresh\":"<<(r.fresh?"true":"false")<<",\"hasSample\":"<<(r.hasSample?"true":"false")<<",\"sample\":{\"selectorRaw\":"<<int(r.sample[0])<<",\"supplyV\":"<<r.sample[1]*.0692<<",\"actualLamp\":false,\"guidedLampCommand\":true,\"plus\":true,\"minus\":true},\"writes\":[";
 for(size_t i=0;i<f.writes.size();i++){if(i)std::cout<<',';std::cout<<std::quoted(f.writes[i]);}std::cout<<"]}"<<std::endl;
}
int main(int argc,char**){if(argc==1){unit();return 0;}Fake f;Runner r(f);std::string line;
 while(std::getline(std::cin,line)){std::istringstream in(line);std::string cmd;in>>cmd;bool ok=true;uint32_t job,t;int id,x;
 if(cmd=="start"){in>>id>>x>>t;ok=r.start(id,x,t);}else if(cmd=="tick"){in>>t;r.tick(t);}else if(cmd=="next"){in>>job>>t;ok=r.next(job,t);}else if(cmd=="stop"||cmd=="cancel"){in>>job;ok=r.stop(job);}else if(cmd=="recover"){in>>job>>x;ok=r.recover(job,x);}else if(cmd=="observe"){in>>job>>x;ok=r.observe(job,x);}else if(cmd=="mode")in>>f.mode;else if(cmd=="reset"){r.~Runner();new(&r)Runner(f);f.writes.clear();f.mode="normal";}
 status(r,f,ok);}
}
