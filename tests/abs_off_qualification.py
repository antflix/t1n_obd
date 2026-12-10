"""Exercise the real OFF-only collector with a recording, timed UART fixture."""
from pathlib import Path
import json
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[1]
source=(ROOT/'firmware/t1n_obd/41_abs_off_qualification.ino').read_text()
program=r'''
#define T1N_ABS_OFF_QUALIFICATION
#include <cassert>
#include <functional>
#include <iostream>
#include <deque>
#include "FS.h"
#include "bounded_json.h"
#include "abs_off_qualification.h"
constexpr int HTTP_GET=0,HTTP_POST=1,CONTENT_LENGTH_UNKNOWN=-1;
const char* FIRMWARE_VERSION="off-only-fixture";
struct Middleware {using Callback=std::function<bool()>;};
struct FakeWeb {
 std::function<bool(FakeWeb&,Middleware::Callback)> middleware;
 String requestPath;
 String uri(){return requestPath;}
 void addMiddleware(std::function<bool(FakeWeb&,Middleware::Callback)>fn){middleware=fn;}
 std::map<std::pair<std::string,int>,std::function<void()>> handlers;
 std::map<std::string,String> args;int status=0;std::string body;size_t largestChunk=0;
 String arg(const char*key){return args[key];}
 void on(const char*path,int method,std::function<void()>fn){handlers[{path,method}]=fn;}
 void sendHeader(const char*,const char*){}void setContentLength(int){}
 void send(int code,const char*,const String&text){status=code;body=text;}
 void send_P(int code,const char*type,const char*text){send(code,type,text);}
 void sendContent(const char*data,size_t n){body.append(data,n);largestChunk=max(largestChunk,n);}
 void sendContent(const char*data){sendContent(data,strlen(data));}
}web;
using WebServer=FakeWeb;
enum ModuleId {MOD_ENGINE,MOD_ABS};
ModuleId activeModule=MOD_ENGINE,monTarget=MOD_ENGINE;
bool busy=false,diagnosticSession=true,cr2Connected=true,livePolling=true,hzrFanOverrideActive=false;
void auxStop(const char*){}  // second K-line (21_kline_context.ino)
bool absKm20=true,monOwnSession=true,goodVariant=true,connectOkay=true;
struct {bool pending=false;}dtcScan;
struct {uint32_t baud=10400,p3MinMs=60,byteSpacingUs=5952;uint8_t testerAddr=0xf3;}cfg;
uint32_t ticks=1000,monRetryMs=0,lastGoodTrafficMs=0,p3ReadyAtMs=0;
unsigned connects=0,releases=0;int keepaliveMisses=0;
String absPartId="00 04 46 64 89",lastTxHex,lastRxHex;
uint32_t micros(){return ticks*1000;}
void waitUntilUs(uint32_t target){int32_t wait=(int32_t)(target-micros());if(wait>0)ticks+=(wait+999)/1000;}
void fixtureFrame(const uint8_t*,size_t);
uint32_t millis(){return ticks;}void delay(uint32_t n){ticks+=n;}
void activity(const String&){}void logx(const String&){}void setStatus(const String&){}
void releaseKL(){releases++;}void allRelaysOff(){}void uartOn(){}
void waitP3Ready(){if((int32_t)(p3ReadyAtMs-ticks)>0)ticks=p3ReadyAtMs;}
bool connectModule(ModuleId m){assert(m==MOD_ABS);connects++;activeModule=m;
 diagnosticSession=livePolling=connectOkay;cr2Connected=false;absKm20=goodVariant;return connectOkay;}
String bytesHex(const uint8_t*,size_t){return "fixture";}
enum Fault {Normal,NegativeOff,PendingOff,PendingThenFinal,MissingDownload,BadDownloadCrc,
 Moving,Running,InitialOn,FinalOn,UnknownFinal,MissingFinal,OverflowBefore};
Fault fault=Normal;
struct Byte {uint32_t due;uint8_t value;};
struct FakeUart {
 std::deque<Byte> bytes;std::vector<uint8_t> tx;
 void write(uint8_t b){tx.push_back(b);if(tx.size()>=4&&tx.size()==size_t(tx[3])+5){fixtureFrame(tx.data(),tx.size());tx.clear();}}
 void flush(){}
 int available(){return !bytes.empty()&&(int32_t)(ticks-bytes.front().due)>=0;}
 int read(){assert(available());auto v=bytes.front().value;bytes.pop_front();return v;}
}KL;
void flushRx(){KL.bytes.clear();}
std::vector<std::vector<uint8_t>> transmitted;
std::vector<uint8_t> rxFrame(const std::vector<uint8_t>&p,bool extended=false){
 std::vector<uint8_t>f={uint8_t(extended?0x80:(0x80|p.size())),0xf3,0x34};
 if(extended)f.push_back(p.size());f.insert(f.end(),p.begin(),p.end());
 uint8_t sum=0;for(auto b:f)sum+=b;f.push_back(sum);return f;
}
void enqueue(const std::vector<uint8_t>&bytes,uint32_t after=0){for(auto b:bytes)KL.bytes.push_back({ticks+after,b});}
void fixtureFrame(const uint8_t*frame,size_t length){
 assert(length>=6&&frame[0]==0x80&&frame[1]==0x34&&frame[2]==0xf3&&length==size_t(frame[3])+5);
 uint8_t sum=0;for(size_t i=0;i<length-1;i++)sum+=frame[i];assert(sum==frame[length-1]);
 std::vector<uint8_t>q(frame+4,frame+length-1);uint8_t step=abs_off::Count;
 for(uint8_t i=0;i<abs_off::Count;i++){size_t n;auto p=abs_off::request(i,n);if(n==q.size()&&!memcmp(p,q.data(),n)){step=i;break;}}
 assert(step<abs_off::Count); // No arbitrary payload and no ON request exists.
 transmitted.push_back(q);enqueue({frame,frame+length});
 std::vector<uint8_t>reply;
 if(q==std::vector<uint8_t>(abs_off::kStatus,abs_off::kStatus+3)){
  bool final=std::any_of(transmitted.begin(),transmitted.end(),[](const auto&p){return p[0]==0x31;});
  if(!final&&fault==OverflowBefore){enqueue(std::vector<uint8_t>(200,0x55));return;}
  if(final&&fault==MissingFinal)return;
  reply={0x6a,3,0,0,0xff,0,uint8_t((final&&fault==FinalOn)||(!final&&fault==InitialOn)?255:final&&fault==UnknownFinal?1:0)};
 }else if(step==abs_off::Wheels){reply={0x6a,1,0,0x17,0,0x17,0,0x17,0,0x17,0};if(fault==Moving)reply[4]=1;}
 else if(step==abs_off::Engine){reply={0x6a,4,0,uint8_t(fault==Running?1:0),0};}
 else if(step==abs_off::Download){
  if(fault==MissingDownload)return;reply={0x7b,0};
  if(fault==BadDownloadCrc){auto r=rxFrame(reply);r.back()^=1;enqueue(r);return;}
 }else if(step==abs_off::Off){
  if(fault==NegativeOff)reply={0x7f,0x31,0};
  else if(fault==PendingOff||fault==PendingThenFinal){
   enqueue(rxFrame({0x7f,0x31,0x78}));if(fault==PendingThenFinal)enqueue(rxFrame({0x73,0x23,0}),200);return;
  }else reply={0x73,0x23,0};
 }
 // Prove unrelated periodic group data cannot satisfy a new request.
 enqueue(rxFrame({0x6a,0x83,0}));enqueue(rxFrame(reply,step==abs_off::Engine));
}
'''+source+r'''
void reset(Fault f=Normal,uint32_t start=1000){
 fault=f;ticks=start;transmitted.clear();KL.bytes.clear();connects=releases=0;
 cfg=decltype(cfg){};dtcScan.pending=false;busy=hzrFanOverrideActive=false;
 goodVariant=connectOkay=absKm20=true;diagnosticSession=cr2Connected=livePolling=monOwnSession=true;
 activeModule=monTarget=MOD_ENGINE;monRetryMs=p3ReadyAtMs=0;
 *absQualification=AbsQualification{};web.args.clear();web.largestChunk=0;
}
void start(){web.args["confirm"]="parked-key-on-engine-off";absQualificationStart();assert(web.status==202&&absQualificationOwnsUart());}
void run(){for(unsigned i=0;i<10&&absQualification->state==AQ_RUNNING;i++)absQualificationTick();assert(absQualification->state!=AQ_RUNNING);}
size_t offCount(){return std::count_if(transmitted.begin(),transmitted.end(),[](const auto&p){return p[0]==0x31;});}
bool downloaded(){return std::any_of(transmitted.begin(),transmitted.end(),[](const auto&p){return p[0]==0x3b;});}
int main(){
 static_assert(sizeof(abs_off::Record)<=280,"Unbounded capture state");
 absQualificationRoutes();assert(absQualification);reset();
 auto* saved=absQualification;absQualification=nullptr;
 assert(!absQualificationOwnsUart());absQualificationTick();absQualificationStatus();assert(web.status==503);
 absQualificationStart();assert(web.status==503&&transmitted.empty()&&monOwnSession);
 absQualification=saved;
 web.handlers[{"/api/abs/off-qualification",HTTP_GET}]();assert(connects==0&&transmitted.empty()&&diagnosticSession&&monOwnSession);
 absQualificationStart();assert(web.status==400&&transmitted.empty()&&monOwnSession);
 for(int reason=0;reason<3;reason++){
  reset();web.args["confirm"]="parked-key-on-engine-off";
  if(reason==0)busy=true;if(reason==1)dtcScan.pending=true;if(reason==2)hzrFanOverrideActive=true;
  absQualificationStart();assert(web.status==409&&transmitted.empty()&&monOwnSession);
 }
 reset();cfg.baud=9600;web.args["confirm"]="parked-key-on-engine-off";absQualificationStart();assert(web.status==409);
 for(uint32_t now:{1000U,0xffffff00U}){
  reset(PendingThenFinal,now);start();run();assert(absQualification->state==AQ_DONE&&!absQualificationOwnsUart());
  assert(connects==1&&transmitted.size()==6&&offCount()==1&&downloaded());
  assert(transmitted[3].size()==112&&transmitted[4]==std::vector<uint8_t>(abs_off::kOff,abs_off::kOff+13));
  assert(absQualification->records[abs_off::Off].pending==1&&!diagnosticSession&&monTarget==MOD_ENGINE&&monRetryMs==ticks);
  absQualificationStatus();assert(web.largestChunk<=256); // Streamed, even for raw evidence.
 }
 const std::string normalJson=web.body;
 reset(NegativeOff);start();run();assert(absQualification->state==AQ_FAILED&&!absQualificationOwnsUart()&&offCount()==1);
 assert(absQualification->records[abs_off::Off].outcome==abs_off::Rejected&&absQualification->records[abs_off::Off].nrc==0);
 absQualificationStatus();const std::string negativeJson=web.body;
 for(Fault f:{MissingDownload,BadDownloadCrc,Moving,Running,InitialOn,OverflowBefore}){
  reset(f);start();run();assert(absQualification->state==AQ_FAILED&&offCount()==0&&!absQualificationOwnsUart());
  if(f==Moving||f==Running||f==InitialOn||f==OverflowBefore)assert(!downloaded());
 }
 reset();goodVariant=false;start();run();assert(transmitted.empty()&&!absQualificationOwnsUart());
 reset();connectOkay=false;start();run();assert(transmitted.empty()&&!absQualificationOwnsUart());
 for(Fault f:{PendingOff,FinalOn,UnknownFinal,MissingFinal}){
  reset(f);start();run();assert(absQualification->state==AQ_ATTENTION&&absQualificationOwnsUart()&&offCount()==1);
  if(f==PendingOff)assert(!absQualification->records[abs_off::After].attempted);
  web.handlers[{"/api/abs/off-qualification/cancel",HTTP_POST}]();assert(web.status==409&&absQualificationOwnsUart());
  web.handlers[{"/api/abs/off-qualification/release",HTTP_POST}]();assert(web.status==409&&absQualificationOwnsUart());
  web.args["confirm"]="ignition-off-pump-stopped";
  web.handlers[{"/api/abs/off-qualification/release",HTTP_POST}]();assert(web.status==200&&!absQualificationOwnsUart()&&!diagnosticSession);
 }
 reset();start();for(unsigned i=0;i<4;i++)absQualificationTick();assert(downloaded()&&offCount()==0);
 absQualification->cancel=true;absQualificationTick();assert(offCount()==0&&!absQualificationOwnsUart());
 reset();start();for(unsigned i=0;i<5;i++)absQualificationTick();assert(offCount()==1);
 absQualification->cancel=true;absQualificationTick();assert(absQualification->records[abs_off::After].attempted&&!absQualificationOwnsUart());
 reset();start();for(unsigned i=0;i<4;i++)absQualificationTick();ticks+=4000;absQualificationTick();
 assert(offCount()==0&&absQualification->state==AQ_FAILED);
 reset();start();for(unsigned i=0;i<5;i++)absQualificationTick();
 absQualification->records[abs_off::Off].length=0; // A lost reply must not erase the fact it was transmitted.
 ticks=absQualification->startedMs+20001;absQualificationTick();assert(absQualification->state==AQ_ATTENTION);
 std::cout<<normalJson<<"\n"<<negativeJson<<"\n";
}
'''
def check_off():
    with tempfile.TemporaryDirectory(prefix='t1n-abs-off-') as folder:
        cpp=Path(folder)/'qualification.cpp';binary=Path(folder)/'qualification';cpp.write_text(program)
        subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-Wno-misleading-indentation',
                        '-I'+str(ROOT/'tests/fakes'),'-I'+str(ROOT/'firmware/t1n_obd'),str(cpp),'-o',str(binary)],check=True)
        result=subprocess.run([str(binary)],capture_output=True,text=True,check=True)
        normal,negative=[json.loads(line) for line in result.stdout.splitlines()]
        assert normal['state']=='captured' and normal['hasOnCommand'] is False
        assert normal['records'][4]['payload']=='73 23 00'
        assert negative['state']=='failed' and negative['records'][4]['nrc']==0
        assert all(row['attempted'] for row in normal['records'])
        assert not normal['ownsUart'] and not negative['ownsUart']
        print('OFF-only production collector: fixed request plan, real parser, pending/no resend, malformed/lost replies, safety gates, ownership, cancel, wrap, explicit unconfirmed stop and bounded JSON PASS')

if __name__=='__main__':check_off()
