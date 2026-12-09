"""Execute the production ABS exchange against a fake UART/clock, offline."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'firmware/t1n_obd/39_operator_tests.ino').read_text()
fn=s[s.index('optest::Reply operatorAbsRequest('):s.index('class OperatorIO')]
source=r'''
#include "firmware/t1n_obd/operator_runner.h"
#include <cassert>
#include <vector>
#include <deque>
#include <string>
#include <algorithm>
using namespace optest;
static uint64_t clockUs=1000000;
uint32_t millis(){return uint32_t(clockUs/1000);}uint32_t micros(){return uint32_t(clockUs);}
void delay(int n){clockUs+=n*1000;}void waitUntilUs(uint32_t t){if(int32_t(t-micros())>0)clockUs+=uint32_t(t-micros());}
enum {MOD_ENGINE,MOD_ABS};int activeModule=MOD_ABS;uint8_t activeEcuAddr=0x34;
bool diagnosticSession=true,absKm20=true,busy=false;uint32_t p3ReadyAtMs=0,lastGoodTrafficMs=0;int keepaliveMisses=2;
struct {uint8_t testerAddr=0xf3;uint32_t byteSpacingUs=100,p3MinMs=60;}cfg;
std::string lastTxHex,lastRxHex;
std::string bytesHex(const uint8_t*,size_t){return "raw";}
std::string mode="positive";
struct UART {
 std::vector<uint8_t> tx;std::deque<uint8_t> rx;int frames=0;
 void enqueue(std::vector<uint8_t> p,bool explicitLength=true,bool corrupt=false){
  std::vector<uint8_t>b=explicitLength?std::vector<uint8_t>{0x80,0xf3,0x34,uint8_t(p.size())}:std::vector<uint8_t>{uint8_t(0x80|p.size()),0xf3,0x34};
  b.insert(b.end(),p.begin(),p.end());uint8_t sum=0;for(auto x:b)sum+=x;b.push_back(sum+(corrupt?1:0));rx.insert(rx.end(),b.begin(),b.end());
 }
 void write(uint8_t b){
  tx.push_back(b);if(tx.size()<4||tx.size()!=size_t(tx[3])+5)return;frames++;
  uint8_t sum=0;for(size_t i=0;i<tx.size()-1;i++)sum+=tx[i];assert(sum==tx.back());
  auto q=tx[4];if(mode=="timeout")return;
  if(mode=="pending_positive"||mode=="pending_timeout"){
   enqueue({0x7f,q,0x78});if(mode=="pending_timeout")return;
  }
  if(mode=="negative"){enqueue({0x7f,q,0x22});return;}
  std::vector<uint8_t> p=q==0x3b?std::vector<uint8_t>{0x7b,0}:q==0x31?std::vector<uint8_t>{0x73,0x23,0}:std::vector<uint8_t>{0x6a,tx[6],0,0,0,0,0,0,0,0,0};
  if(mode=="wrong_routine")p={0x71,0x23};
  // Echo and unrelated addressed data cannot become a reply.
  rx.insert(rx.end(),tx.begin(),tx.end());
  enqueue(p,mode!="compact",mode=="bad_checksum");
 }
 void flush(){}int available(){return int(rx.size());}int read(){int b=rx.front();rx.pop_front();return b;}
}KL;
void waitP3Ready(){if(int32_t(p3ReadyAtMs-millis())>0)delay(p3ReadyAtMs-millis());}
void uartOn(){}void flushRx(){KL.rx.clear();}
'''+fn+r'''
int main(){
 uint8_t out[256];size_t n=0;
 for(auto q: {std::vector<uint8_t>(abs_off::kDownload,abs_off::kDownload+112),
              std::vector<uint8_t>(abs_pulse::kOn,abs_pulse::kOn+13),
              std::vector<uint8_t>(abs_off::kOff,abs_off::kOff+13),
              std::vector<uint8_t>(operator_abs::indicatorOn,operator_abs::indicatorOn+13),
              std::vector<uint8_t>(operator_abs::indicatorOff,operator_abs::indicatorOff+13),
              std::vector<uint8_t>(abs_off::kWheels,abs_off::kWheels+3),
              std::vector<uint8_t>(abs_off::kEngine,abs_off::kEngine+3),
              std::vector<uint8_t>(abs_off::kStatus,abs_off::kStatus+3)}){
  for(auto item:{"positive","compact","negative","pending_positive","pending_timeout","timeout","bad_checksum"}){
   mode=item;KL=UART{};auto before=millis();auto reply=operatorAbsRequest(q.data(),q.size(),out,n);
   assert(KL.frames==1&&KL.tx.size()==q.size()+5&&!busy);
   auto expected=mode=="negative"?Reply::Rejected:mode=="pending_timeout"?Reply::PendingTimeout:
    mode=="timeout"||mode=="bad_checksum"?Reply::NoResponse:Reply::Accepted;
   assert(reply==expected);assert(millis()-before<2000);
   if(mode=="pending_timeout"||mode=="timeout")assert(millis()-before>=abs_off::kReplyTimeoutMs);
  }
 }
 for(int fail=0;fail<5;fail++){
  KL=UART{};absKm20=fail!=0;diagnosticSession=fail!=1;activeModule=fail==2?MOD_ENGINE:MOD_ABS;cfg.testerAddr=fail==3?0xf1:0xf3;activeEcuAddr=fail==4?0x35:0x34;
  assert(operatorAbsRequest(abs_pulse::kOn,13,out,n)==Reply::Invalid&&KL.tx.empty());
 }
 absKm20=diagnosticSession=true;activeModule=MOD_ABS;cfg.testerAddr=0xf3;activeEcuAddr=0x34;KL=UART{};
 uint8_t arbitrary[]={0x11,1};assert(operatorAbsRequest(arbitrary,2,out,n)==Reply::Invalid&&KL.tx.empty());
 mode="wrong_routine";assert(operatorAbsRequest(abs_pulse::kOn,13,out,n)==Reply::Invalid);
 puts("Production ABS exchange: fixed frame lengths/checksum, identity/session/tester gates, positive/negative/pending-final/pending-timeout/timeout, echo, bad checksum, compact/explicit replies and no retransmit PASS");
}
'''
with tempfile.TemporaryDirectory(prefix='operator-abs-wire-') as folder:
 p=Path(folder);(p/'test.cpp').write_text(source)
 subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-Wno-misleading-indentation','-I'+str(root),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
