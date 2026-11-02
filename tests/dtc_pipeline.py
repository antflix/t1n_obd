"""Production detail queue, persisted snapshots and event comparison; no hardware."""
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
monitor=(root/'firmware/t1n_obd/38_autonomous_monitor.ino').read_text()
reader=(root/'firmware/t1n_obd/20_engine_dtc.ino').read_text()
def function(text,signature):
    start=text.index(signature);a=text.index('{',start);depth=1;b=a+1
    while depth:
        depth+=(text[b]=='{')-(text[b]=='}');b+=1
    return text[start:b]+'\n'
a=monitor.index('struct MonModule');b=monitor.index('\n};',a)+3
support=r'''
#include <cassert>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include "FS.h"
#include "monitor_dtc_diff.h"
#include "fault_inbox.h"
FaultInbox faultInbox;String faultInboxError;bool faultInboxDirty=false;
bool faultInboxSave(){faultInboxDirty=false;return true;}
uint32_t ticks=0,epoch=0;uint32_t millis(){return ticks;}uint32_t historyNow(){return epoch;}
bool busy=false,diagnosticSession=true,eventsWritable=true;uint8_t activeModule=0;
uint32_t nextPollMs=0;struct {uint32_t pollIntervalMs=1000;}cfg;String dtcText;
std::map<std::string,String> saved;std::map<std::string,uint32_t> times;unsigned writes=0;
struct Preferences{
 bool begin(const char*,bool){return true;}void end(){}
 String getString(const char *k,const char *d){return saved.count(k)?saved[k]:String(d);}
 uint32_t getUInt(const char *k,uint32_t d){return times.count(k)?times[k]:d;}
 void putString(const char *k,const String& value){assert(value.length()<=450);saved[k]=value;writes++;}
 void putUInt(const char *k,uint32_t v){times[k]=v;}
};
std::vector<std::string> changes;
bool monitorDtcEvent(uint8_t,uint16_t,uint8_t,const char *kind,const DtcSubFault&){if(!eventsWritable)return false;changes.push_back(kind);return true;}
String dtcCodeString(uint16_t v){char b[8];snprintf(b,sizeof(b),"P%04X",v);return b;}
String hex2(uint8_t v){char b[3];snprintf(b,sizeof(b),"%02X",v);return b;}
String decodeEgsEnvironment(const uint8_t*,size_t){return "captured environment";}
unsigned requests=0;bool detailFails=false;
bool sendKwpPayload(const uint8_t *req,size_t size,uint8_t *frame,size_t &n,uint32_t){
 assert(busy&&size==3&&req[0]==0x17);requests++;ticks+=100;
 if(detailFails){n=3;frame[0]=0x7f;frame[1]=0x17;frame[2]=0x12;return true;}
 n=34;memset(frame,0,n);frame[0]=0x57;frame[1]=1;frame[2]=req[1];frame[3]=req[2];frame[4]=0x20;frame[11]=5;return true;
}
bool responsePayload(const uint8_t *r,size_t n,const uint8_t *&p,size_t &pn){p=r;pn=n;return true;}
'''
program=support+monitor[a:b]+'\nMonModule monModules[6];\n'
for signature in ['String monitorEncodeDtc(', 'void monitorLoadDtcSnapshots(', 'void monitorSaveDtcSnapshot(', 'void monitorDtcSnapshot(']:
    program+=function(monitor,signature)
a=reader.index('static bool dtcTextTruncated=',reader.index('// One optional detail'))
b=reader.index('bool readDTCs()',a)
program+=reader[a:b]
program+=r'''
int main(){
 epoch=1793490000;dtcScan.pending=true;dtcScan.module=0;dtcScan.count=2;dtcScan.index=0;
 dtcScan.codes[0]=0x1481;dtcScan.codes[1]=0x1482;dtcScan.statuses[0]=dtcScan.statuses[1]=0x20;
 dtcScan.due=nextPollMs=1000;
 ticks=999;dtcDetailTick();assert(requests==0&&!monModules[0].dtcBaseline);
 ticks=1000;busy=true;dtcDetailTick();assert(requests==0);busy=false;dtcDetailTick();
 assert(requests==1&&dtcScan.pending&&!monModules[0].dtcBaseline);
 ticks=nextPollMs;dtcDetailTick();assert(requests==1); // live-data slot is left free
 ticks=dtcScan.due;detailFails=true;dtcDetailTick();assert(requests==2&&!dtcScan.pending);
 assert(monModules[0].dtcCount==2&&monModules[0].details[0].value==5&&monModules[0].details[1].state==DTC_DETAIL_UNSUPPORTED);
 assert(changes.size()==2&&changes[0]=="BASELINE"&&writes==1);
 auto before=monModules[0];monModules[0]=MonModule{};monitorLoadDtcSnapshots();
 assert(monModules[0].dtcCount==2&&monModules[0].dtcBaseline&&monModules[0].details[0].value==5&&monModules[0].lastDtcEpoch==epoch);
 unsigned prior=writes;monitorDtcSnapshot(0,before.codes,before.statuses,2,before.details);assert(writes==prior);
 before.details[0].value=4;monitorDtcSnapshot(0,before.codes,before.statuses,2,before.details);
 assert(changes.back()=="SUBFAULT_CHANGED"&&monModules[0].details[0].value==4);
 before.details[0].value=1;eventsWritable=false;monitorDtcSnapshot(0,before.codes,before.statuses,2,before.details);
 assert(monModules[0].details[0].value==4);eventsWritable=true;
 dtcScan.pending=true;dtcScan.module=0;dtcScan.count=2;dtcScan.index=0;activeModule=2;
 prior=requests;dtcDetailTick();assert(!dtcScan.pending&&requests==prior&&monModules[0].dtcCount==2);
 // A versioned snapshot never interprets the old code/status bytes as a subtype.
 saved["cr2"]="148120";monModules[0]=MonModule{};monitorLoadDtcSnapshots();assert(!monModules[0].dtcBaseline);
 saved["cr2"]="2:1481200104010Z";monitorLoadDtcSnapshots();assert(!monModules[0].dtcBaseline);
 saved["cr2"]="2:";times["cr2time"]=0;monitorLoadDtcSnapshots();assert(monModules[0].dtcBaseline&&monModules[0].dtcCount==0&&monModules[0].lastDtcEpoch==0);
 // New-code notices survive later status changes and disappearance until acknowledged.
 monitorDtcSnapshot(0,before.codes,before.statuses,1,before.details);
 auto notice=faultInbox.find(0,before.codes[0]);assert(notice&&faultInbox.count==1);
 before.statuses[0]^=0x20;monitorDtcSnapshot(0,before.codes,before.statuses,1,before.details);
 assert(faultInbox.find(0,before.codes[0])==notice);
 monitorDtcSnapshot(0,before.codes,before.statuses,0,before.details);assert(faultInbox.count==1);
 std::cout<<"Production DTC pipeline: spaced single-owner reads, unavailable details, versioned reboot persistence, unchanged scans, subtype events, failed SD event, module switch, malformed snapshots and unknown time PASS\n";
}
'''
with tempfile.TemporaryDirectory() as folder:
    path=Path(folder);(path/'test.cpp').write_text(program)
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-I'+str(root/'tests/fakes'),'-I'+str(root/'firmware/t1n_obd'),str(path/'test.cpp'),'-o',str(path/'test')],check=True)
    subprocess.run([str(path/'test')],check=True)
