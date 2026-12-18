"""Production fault acknowledgment persistence and clear guards; no vehicle commands."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
monitor=(root/'firmware/t1n_obd/38_autonomous_monitor.ino').read_text()
reader=(root/'firmware/t1n_obd/20_engine_dtc.ino').read_text()
def function(source,signature):
 a=source.index(signature);i=source.index('{',a);depth=1;j=i+1
 while depth:
  depth+=(source[j]=='{')-(source[j]=='}');j+=1
 return source[a:j]+'\n'
support=r'''
#include <cassert>
#include <string>
#include <vector>
#include <cstring>
#include <cstdio>
#include <iostream>
#include "fault_inbox.h"
class String:public std::string{public:using std::string::string;String(const std::string&s):std::string(s){}};
FaultInbox faultInbox;String faultInboxError;bool faultInboxDirty=false,failSave=false;
std::vector<uint8_t> blob;
struct Preferences{
 bool begin(const char*,bool){return true;}void end(){}
 size_t putBytes(const char*,const void*p,size_t n){if(failSave)return 0;const auto*b=(const uint8_t*)p;blob.assign(b,b+n);return n;}
 size_t getBytesLength(const char*){return blob.size();}
 size_t getBytes(const char*,void*p,size_t n){memcpy(p,blob.data(),n);return n;}
};
bool operatorOwned=false;bool operatorOwns(){return operatorOwned;}
constexpr int MOD_ENGINE=0,MOD_EGS=2;using ModuleId=int;int activeModule=0;bool diagnosticSession=true,busy=false;
bool auxOn=false,auxOk=true;unsigned auxClears=0;
bool auxActive(){return auxOn;}int auxModule(){return MOD_EGS;}bool auxSupported(int){return auxOn;}bool auxEnsure(int){return auxOn;}
bool auxClearFaults(String&e){auxClears++;if(!auxOk)e="module refused";return auxOk;}
struct{bool pending=false;}dtcScan;
uint32_t ticks=1000,lastDtcScanMs=0;uint32_t millis(){return ticks;}
struct ValueState{double value=0;bool valid=true;uint32_t updatedMs=1000;}engRpm,engSpeed;
bool stale(const ValueState&v){return !v.valid||ticks-v.updatedMs>24000;}
#include <map>
struct{int status=0;std::string body;std::map<std::string,std::string> args;String arg(const char*k){return args.count(k)?String(args[k]):String("");}void send(int c,const char*,const String& b){status=c;body=b;}}web;
unsigned sent=0,reads=0;bool transportOk=true,positive=true,readbackOk=true;
bool sendKwpPayload(const uint8_t*p,size_t n,uint8_t*r,size_t&rn,uint32_t timeout){assert(busy&&n==3&&p[0]==0x14&&p[1]==0&&p[2]==0&&timeout==900);sent++;r[0]=positive?0x54:0x7f;rn=1;return transportOk;}
bool responsePayload(const uint8_t*r,size_t n,const uint8_t*&p,size_t&pn){p=r;pn=n;return true;}
void activity(const char*){}
bool readDTCs(){reads++;return readbackOk;}
'''
program=support
for sig in ['bool faultInboxSave(', 'void faultInboxLoad(', 'bool faultAcknowledge(']:program+=function(monitor,sig)
for sig in ['static bool faultVehicleMoving(', 'const char *faultClearBlocked(', 'int faultClearModule(', 'void faultClearRequest(']:program+=function(reader,sig)
program+=r'''
int main(){
 DtcSubFault d{};
 assert(faultInbox.add(0,0x1481,0x20,d,0));auto first=faultInbox.find(0,0x1481);
 assert(first&&faultInbox.add(0,0x1481,0x20,d,0)&&faultInbox.count==1);
 assert(faultInbox.add(2,0x1481,0x20,d,0)&&faultInbox.count==2&&faultInbox.valid());
 assert(faultInboxSave());faultInbox=FaultInbox{};faultInboxLoad();assert(faultInbox.count==2);
 failSave=true;assert(!faultAcknowledge(first));assert(faultInbox.count==2&&faultInbox.find(0,0x1481)==first);
 failSave=false;assert(faultAcknowledge(first)&&!faultInbox.find(0,0x1481));
 faultInbox=FaultInbox{};faultInboxLoad();assert(faultInbox.count==1&&faultAcknowledge(first));
 assert(faultInbox.add(0,0x1481,0x20,d,0)&&faultInbox.find(0,0x1481)!=first);
 faultInbox=FaultInbox{};for(unsigned i=0;i<64;i++)assert(faultInbox.add(0,i,0,d,0));
 assert(faultInbox.valid()&&!faultInbox.add(0,100,0,d,0));
 faultClearRequest();assert(web.status==400&&sent==0);
 web.args["confirm"]="stationary";
 operatorOwned=true;faultClearRequest();assert(web.status==409&&sent==0);operatorOwned=false;
 // Not moving is the only vehicle condition: engine running and stale speed are fine.
 engSpeed.value=1;assert(!faultClearBlocked(0)[0]);
 engSpeed.value=30;faultClearRequest();assert(web.status==409&&sent==0&&web.body.find("Stop the van")!=std::string::npos);
 ticks=7000;assert(!faultClearBlocked(0)[0]);ticks=1000;engSpeed.value=0;
 engRpm.value=700;assert(!faultClearBlocked(0)[0]);engRpm.value=0;
 engSpeed.valid=false;assert(!faultClearBlocked(0)[0]);engSpeed.valid=true;
 web.args["module"]="5";faultClearRequest();assert(web.status==400&&sent==0);
 // Transmission: its own session; never the engine's 14 00 00.
 web.args["module"]="2";faultClearRequest();assert(web.status==409&&auxClears==0);
 auxOn=true;faultClearRequest();assert(web.status==200&&auxClears==1&&sent==0);
 auxOk=false;faultClearRequest();assert(web.status==502&&auxClears==2&&web.body.find("module refused")!=std::string::npos);auxOk=true;auxOn=false;
 web.args.erase("module");
 web.args["confirm"]="parked-engine-off";faultClearRequest();assert(web.status==200&&sent==1);sent=0;reads=0;
 web.args["confirm"]="stationary";
 dtcScan.pending=true;faultClearRequest();assert(web.status==409&&sent==0);dtcScan.pending=false;
 activeModule=2;faultClearRequest();assert(web.status==409&&sent==0);activeModule=0;
 diagnosticSession=false;faultClearRequest();assert(web.status==409&&sent==0);diagnosticSession=true;
 faultClearRequest();assert(web.status==200&&sent==1&&reads==1&&!busy);
 positive=false;faultClearRequest();assert(web.status==502&&reads==1);positive=true;
 transportOk=false;faultClearRequest();assert(web.status==502&&reads==1);transportOk=true;
 readbackOk=false;faultClearRequest();assert(web.status==200&&reads==2&&web.body.find("readback failed")!=std::string::npos);
 std::cout<<"Production fault actions: durable acknowledgment, not-moving as the only vehicle condition, transmission clear on its own session, session/busy guards, fixed clear payload, ECU rejection and readback failure PASS\n";
}
'''
with tempfile.TemporaryDirectory() as folder:
 p=Path(folder);(p/'test.cpp').write_text(program)
 subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-Ifirmware/t1n_obd',str(p/'test.cpp'),'-o',str(p/'test')],cwd=root,check=True)
 subprocess.run([str(p/'test')],check=True)
