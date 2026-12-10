"""Execute the production B0 framing, compensated path and C1 gate, offline."""
from pathlib import Path
import re,subprocess,tempfile
R=Path(__file__).resolve().parents[1]
t=(R/'firmware/t1n_obd/10_transport.ino').read_text();m=(R/'firmware/t1n_obd/30_modules.ino').read_text()
def fn(s,signature):
 a=s.index(signature);i=s.index('{',a);j=i+1;depth=1
 while depth:depth+=(s[j]=='{')-(s[j]=='}');j+=1
 return s[a:j]+'\n'
pre=r'''
#include "firmware/t1n_obd/operator_runner.h"
#include <cassert>
#include <string>
#include <vector>
#include <algorithm>
struct String:std::string {using std::string::string;String(const std::string&s):std::string(s){}String(int x):std::string(std::to_string(x)){}String(unsigned long x):std::string(std::to_string(x)){} };
String operator+(const String&a,const String&b){return String(static_cast<const std::string&>(a)+static_cast<const std::string&>(b));}
String operator+(const char*a,const String&b){return String(a)+b;}
String operator+(const String&a,const char*b){return a+String(b);}
enum ModuleId {MOD_ENGINE,MOD_ABS,MOD_EGS,MOD_HZR,MOD_EWM,MOD_KI,MOD_HBM};
ModuleId activeModule=MOD_HBM,requestedModule=MOD_HBM;
uint8_t activeEcuAddr=0xb0;bool busy=false,diagnosticSession=false,cr2Connected=false,livePolling=false,absKm20=false;
unsigned long ticks=0;uint32_t p3ReadyAtMs=0,lastGoodTrafficMs=0,nextPollMs=0;int keepaliveMisses=0,consecutiveRequestFailures=0;
int RX_PIN=30,TX_PIN=28;String lastTxHex,lastRxHex,lastError,absPartId;
struct {uint8_t testerAddr=0xf3;uint32_t baud=10400,byteSpacingUs=5952,p3MinMs=60,preIdleMs=300,rxFirstTimeoutMs=900;}cfg;
uint32_t millis(){return ticks;}uint32_t micros(){return ticks*1000;}
void delay(unsigned n){ticks+=n;}void delayMicroseconds(unsigned n){ticks+=n/1000;}
int digitalRead(int){return 1;}void digitalWrite(int,int){}void pinMode(int,int){}
constexpr int HIGH=1,OUTPUT=1;int gpioForKLow(){return 0;}int gpioForKHigh(){return 1;}
void activity(const String&){}void logx(const String&){}void setStatus(const String&){}void releaseKL(){}void waitUntilUs(uint32_t){}
bool useP4Pin15Uart(ModuleId){return false;}uint8_t moduleObdPin(ModuleId m){return m==MOD_HBM?15:7;}
String moduleName(ModuleId){return "HBM";}uint8_t moduleAddr(ModuleId m){return m==MOD_HBM?0xb0:0x12;}
String hex2(uint8_t){return "B0";}String bytesHex(const uint8_t*,size_t){return "frame";}
void readEgsIdentification(){}
std::vector<std::vector<uint8_t>> writes;std::string mode="ok";unsigned uartWrites=0;uint32_t latency=0;
void uartOn(){}void flushRx(){}void sendSpacedBytes(const uint8_t*,size_t){uartWrites++;}
void sendPin15CompensatedFrame(const uint8_t*b,size_t n,int fall=11,int rise=75){assert(fall==11&&rise==75);writes.emplace_back(b,b+n);}
'''
pre+=fn(t,'uint8_t checksum8(')+fn(t,'size_t buildKwpFrame(')+fn(t,'bool validChecksum(')+fn(t,'bool extractEcuFrame(')+fn(t,'bool responsePayload(')
pre+=r'''
size_t readPin15CompensatedResponse(uint8_t *raw,size_t,uint8_t *frame,size_t &fn,size_t maxFrame,uint32_t timeout){
 ticks+=latency;fn=0;assert(timeout<=1200);if(mode=="timeout")return 0;
 const auto &q=writes.back();std::vector<uint8_t> p;
 if(q[3]==0x81)p={0xc1,0xea,0x8f};else if(mode=="negative")p={0x7f,q[3],0x22};else if(mode=="pending")p={0x7f,q[3],0x78};
 else if(q[3]==0x20)p={0x60};else p={uint8_t(q[3]+0x40),q[4]};
 std::vector<uint8_t>b={uint8_t(0x80|p.size()),0xf3,0xb0};b.insert(b.end(),p.begin(),p.end());b.push_back(checksum8(b.data(),b.size()));
 if(mode=="wrong_address")b[2]=0x50;
 if(mode=="wrong_tester")b[1]=0xf1;
 if(mode=="bad_service")b[3]=0x71;
 if(mode=="truncated")b.pop_back();else b.back()=checksum8(b.data(),b.size()-1)+(mode=="bad_checksum");
 std::copy(b.begin(),b.end(),raw);extractEcuFrame(raw,b.size(),frame,fn,maxFrame);return b.size();
}
size_t readUntilEcuFrame(uint8_t*,size_t,uint8_t*,size_t&,size_t,uint32_t){assert(false);return 0;}
void waitP3Ready(){}
// Touchscreen session admission is engine-only (engine_session.h).
uint32_t engineLastContactMs=0;bool engineContacted=false;unsigned admissions=0;
inline bool engineSessionContinues(uint32_t,uint32_t,bool){return false;}
void sessionCsvNewConnection(){admissions++;}
'''
pre+=fn(t,'bool sendKwpPayload(')+fn(m,'bool connectFastModule(')
pre+=r'''
int main(){uint8_t b[256];size_t n;
 for(auto fault:{"ok","timeout","wrong_address","wrong_tester","bad_service","truncated","bad_checksum"}){
  mode=fault;writes.clear();diagnosticSession=false;latency=0;
  bool ok=connectFastModule(MOD_HBM);assert(ok==(mode=="ok"));
  assert(writes.size()==1&&(writes[0]==std::vector<uint8_t>{0x81,0xb0,0xf3,0x81,0xa5}));
  assert(!uartWrites&&!livePolling&&!busy);if(!ok)assert(!diagnosticSession);
 }
 mode="ok";assert(connectFastModule(MOD_HBM));assert(!admissions);  // other modules never start a touchscreen session
 for(auto q:{operator_hbm::enter,operator_hbm::fan,operator_hbm::zero,operator_hbm::exit}){
  for(auto fault:{"ok","timeout","wrong_address","wrong_tester","truncated","bad_checksum","negative","pending"}){
   mode=fault;auto count=writes.size();n=0;
   bool ok=sendKwpPayload(q,7,b,n,1200);assert(ok==(mode=="ok"||mode=="negative"||mode=="pending"));assert(writes.size()==count+1);
   const auto &tx=writes.back();assert(tx.size()==11&&tx[0]==0x87&&tx[1]==0xb0&&tx[2]==0xf3&&validChecksum(tx.data(),tx.size()));
   assert(!memcmp(tx.data()+3,q,7));if(ok){const uint8_t*p=nullptr;size_t pn=0;assert(responsePayload(b,n,p,pn));auto r=optest::classify(q,7,p,pn);assert(r==(mode=="ok"?optest::Reply::Accepted:mode=="negative"?optest::Reply::Rejected:optest::Reply::Rejected));}
  }
 }
 assert(!uartWrites);puts("Production B0/F3 addressed C1/fast init, pin15 compensated TX/RX, exact source frames, checksum/address/tester/service/truncation/no-response/pending/rejection and no retransmission PASS");
}
'''
with tempfile.TemporaryDirectory(prefix='hbm-offline-') as d:
 p=Path(d);(p/'test.cpp').write_text(pre)
 subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-Wno-misleading-indentation','-I'+str(R),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
