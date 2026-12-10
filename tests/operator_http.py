"""Run the actual Tests HTTP action handler against a fake server and transport."""
from pathlib import Path
import tempfile,subprocess
root=Path(__file__).resolve().parents[1]
s=(root/'firmware/t1n_obd/39_operator_tests.ino').read_text()
def function(signature):
 a=s.index(signature);i=s.index('{',a);depth=1;j=i+1
 while depth:
  depth+=(s[j]=='{')-(s[j]=='}');j+=1
 return s[a:j]+'\n'
# Reuse the same transport fixture. Its main is renamed, never contacts hardware.
pre=r'''
#define main fixture_main
#include "tests/operator_runner.cpp"
#undef main
#include <map>
#include <functional>
class String:public std::string {public:using std::string::string;String(const std::string&s):std::string(s){}long toInt()const{try{return std::stol(*this);}catch(...){return 0;}}void remove(size_t i){erase(i);}};
constexpr int HTTP_GET=0,HTTP_POST=1;
Fake operatorIO;Runner operatorRun(operatorIO);uint32_t ticks=0;uint32_t millis(){return ticks;}
bool operatorOwns(){return operatorRun.owns();}
void auxStop(const char*){}  // second K-line (21_kline_context.ino)
String jsonEscape(const String&s){return s;}
String operatorStatusJson(){return "{\"state\":\"fixture\"}";}
struct Web {std::map<std::string,std::function<void()>> routes;std::map<std::string,String> args;String body;int code=0;
 String arg(const char *s){return args[s];}void sendHeader(const char*,const char*){}
 void on(const char *path,int method,std::function<void()> fn){routes[std::to_string(method)+path]=fn;}
 void send(int status,const char*,const String&s){code=status;body=s;}
}web;
void operatorSendStatus(int code=200){web.send(code,"application/json",operatorStatusJson());}
'''
main=r'''
int main(){operatorRoutes();assert(web.routes.size()==2);auto get=web.routes.at("0/api/tests/status"),post=web.routes.at("1/api/tests/action");
 get();assert(operatorIO.writes.empty());
 for(const auto &g:OP_GUIDES)if(!g.enabled){web.args={{"action","start"},{"id",std::to_string(g.id)},{"confirmed","yes"}};post();assert(web.code==409&&web.body.find(g.reason)!=std::string::npos);assert(operatorIO.writes.empty());}
 web.args={{"action","start"},{"id","1"}};post();assert(web.code==409&&operatorIO.writes.empty());
 web.args["confirmed"]="yes";post();assert(web.code==200);auto job=operatorRun.job;
 post();assert(web.code==409);operatorRun.tick(0);operatorRun.tick(1);assert(operatorIO.writes.size()==1);
 web.args={{"action","raw"},{"payload","31 23 01"}};post();assert(web.code==409&&operatorIO.writes.size()==1);
 web.args={{"action","stop"},{"job",std::to_string(job+1)}};post();assert(web.code==409);
 web.args["job"]=std::to_string(job);post();assert(web.code==200);cleanup(operatorRun);assert(!operatorRun.owns());
 get();assert(operatorIO.writes.size()==3);
 web.args={{"action","start"},{"id","8"},{"confirmed","yes"}};post();assert(web.code==200);
 operatorRun.tick(30);operatorRun.tick(31);
 assert(operatorIO.writes.back()=="31 01");
 operatorRun.tick(1031);
 assert(operatorIO.writes.back()=="21 01");
 operatorRun.tick(90031);cleanup(operatorRun,90032);
 assert(operatorIO.writes.back()=="32 01"&&!operatorRun.owns());
 for(int id:{56,57}){
  web.args={{"action","start"},{"id",std::to_string(id)},{"confirmed","yes"}};
  post();assert(web.code==200);
  operatorRun.tick(0);operatorRun.tick(1);
  assert(operatorIO.writes.back()==(id==56?"30 11 07 01 F4":"30 12 07 01 F4"));
  operatorRun.tick(5001);cleanup(operatorRun,5002);
  assert(operatorIO.writes.back()=="30 54 00"&&!operatorRun.owns());
 }
 web.args={{"action","start"},{"id","55"},{"confirmed","yes"}};
 post();assert(web.code==200);
 for(uint32_t t=0;t<4;t++)operatorRun.tick(t);
 assert(operatorRun.state==State::Running&&operatorIO.writes.back()=="31 02 00 7D 00 00 00");
 operatorRun.tick(10002);cleanup(operatorRun,10003);
 assert(operatorIO.writes.back()=="20 FF FF FF FF FF FF"&&!operatorRun.owns());
 for(int id:{52,53}){
  web.args={{"action","start"},{"id",std::to_string(id)},{"confirmed","yes"}};
  post();assert(web.code==200);
  for(uint32_t t=0;t<=5;t++)operatorRun.tick(t);
  assert(operatorRun.state==State::Running&&operatorIO.saved==id);
  operatorRun.tick(2005);cleanup(operatorRun,2006);
  assert(operatorRun.state==State::Stopped&&!operatorRun.owns());
 }
 std::cout<<"Production Tests HTTP: GET read-only, exact scope/reasons, setup, busy/job conflicts, no raw API, Stop and cleanup PASS\n";
}
'''
with tempfile.TemporaryDirectory(prefix='operator-http-') as folder:
 p=Path(folder);(p/'test.cpp').write_text(pre+function('bool operatorAction(').replace('int observation){','int observation=0){')+s[s.index('void operatorRoutes('):s.index('void operatorTick(')]+main)
 subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-Wno-return-type','-I'+str(root),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
