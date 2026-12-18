"""Exercise the actual bounded, read-only DTC API without hardware."""
import pathlib,tempfile,subprocess,json,sys
root=pathlib.Path(__file__).resolve().parents[1]
source=(root/'firmware/t1n_obd/39_fault_api.ino').read_text()
fake=r'''
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <iostream>
#include <algorithm>
#include "bounded_json.h"
#include "dtc_detail.h"
#include "fault_inbox.h"
#include "egs_freeze_frame.h"
FaultInbox faultInbox;std::string faultInboxError;
const char *faultClearBlocked(unsigned char){return "Not connected";}
class String:public std::string{public:using std::string::string;String()=default;String(const std::string &s):std::string(s){}};
std::string disk;bool mounted=true,failOpen=false,failRead=false;size_t maxRead=0;
struct File{bool valid=false;size_t cursor=0;explicit operator bool()const{return valid;}size_t size(){return disk.size();}bool seek(size_t p){cursor=p;return true;}int read(uint8_t *p,size_t n){maxRead=std::max(maxRead,n);assert(n<=2048);if(failRead)return -1;memcpy(p,disk.data()+cursor,n);return n;}void close(){}};
constexpr int FILE_READ=0,CONTENT_LENGTH_UNKNOWN=-1;
struct {bool exists(const char*){return !disk.empty();}File open(const char*,int){return File{!failOpen,0};}}SD;
bool storeReady(){return mounted;}auto &store(){return SD;}
struct MonModule{bool dtcBaseline=false;uint32_t lastDtcEpoch=0,lastDtcUptimeMs=0,acceptedDtcScan=0;uint8_t dtcCount=0;uint16_t codes[32]={};uint8_t statuses[32]={};DtcSubFault details[32];}monModules[6];
bool readEgsPublishedFrame(uint32_t scan,uint16_t code,egs_snapshot::Snapshot &out){
 using namespace egs_snapshot;
 assert(scan!=0);
 if(scan!=11||code==0x2604)return false;
 out={};
 if(code==0x2603){out.state=State::ReadFailed;return true;}
 out.state=State::Available;
 out.history=code==0x2600?History::FirstAndLast:code==0x2601?History::FirstOnly:History::Unknown;
 out.first={0,127,0,0,-8,14,14,8,uint8_t(Distance|Voltage|OutputSpeed|Temperature)};
 out.last={12024,0,982,300,0,10,13,5,uint8_t(Distance|OutputSpeed|TurbineSpeed|Temperature)};
 return true;
}
String dtcCodeString(uint16_t code){char b[8];snprintf(b,sizeof(b),"P%04X",code);return b;}
String hex2(uint8_t b){char s[3];snprintf(s,sizeof(s),"%02X",b);return s;}
String engineKnownDtcDescription(uint16_t){return "Verified engine description";}
String egsKnownDtcDescription(uint16_t){return "Verified EGS description";}
struct {std::string body;void sendHeader(const char*,const char*){}void setContentLength(int){}void send(int code,const char*,const char*){assert(code==200);body.clear();}void sendContent(const char *p,size_t n){assert(n<=256);body.append(p,n);}void sendContent(const char *p){body+=p;}}web;
'''
main=r'''
int main(){
 monModules[0].dtcBaseline=true;monModules[0].dtcCount=1;monModules[0].codes[0]=0x2017;monModules[0].statuses[0]=0xe0;monModules[0].details[0]={1,4,1,0};
 disk="1793490000,1000,0,BASELINE,2017E001040100\n1793490010,2000,0,NEW,2018E001020100\nBAD,ROW\n1793490020,3000,2,STATUS_CHANGED,26002002150100\n";
 monitorFaultsSend();std::cout<<web.body<<"\n";
 disk.clear();for(unsigned i=0;i<120;i++)disk+=std::to_string(1793490000+i)+","+std::to_string(i)+",0,NEW,2017E001040100\n";
 disk+="1793499999,1,0,NEW,20";monitorFaultsSend();std::cout<<web.body<<"\n";
 failRead=true;monitorFaultsSend();std::cout<<web.body<<"\n";
 failRead=false;mounted=false;monitorFaultsSend();std::cout<<web.body<<"\n";
 disk.clear();mounted=true;monitorFaultsSend();std::cout<<web.body<<"\n";
 auto &egs=monModules[2];egs.dtcBaseline=true;egs.dtcCount=5;egs.acceptedDtcScan=11;
 for(uint8_t i=0;i<5;i++)egs.codes[i]=0x2600+i;
 disk="1793490020,3000,2,STATUS_CHANGED,26002002150100\n";
 assert(faultInbox.add(2,0x2600,0x20,{2,21,1,0},1793490020));
 monitorFaultsSend();std::cout<<web.body<<"\n";
 egs.acceptedDtcScan=12;monitorFaultsSend();std::cout<<web.body<<"\n";
 egs.acceptedDtcScan=0;monitorFaultsSend();std::cout<<web.body<<"\n";
 assert(maxRead<=2048);
}
'''
with tempfile.TemporaryDirectory() as folder:
 p=pathlib.Path(folder);(p/'test.cpp').write_text(fake+source+main)
 subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-Wno-misleading-indentation','-I'+str(root/'firmware/t1n_obd'),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
 values=list(map(json.loads,subprocess.check_output([str(p/'test')],text=True).splitlines()))
 a,b,c,d,e,f,stale,restored=values
 assert [x['type'] for x in a['events']]==['BASELINE','NEW','STATUS_CHANGED'] and a['invalidRows']==1
 assert a['modules'][0]['baseline'] and a['modules'][0]['codes'][0]['rawCode']==0x2017
 assert a['modules'][1]['baseline'] is False
 assert a['schemaVersion']==2 and a['modules'][0]['codes'][0]['subFault']['value']==4
 assert a['events'][2]['fault']['subFault']['value']==21
 assert b['truncated'] and len(b['events'])==32 and b['events'][-1]['epoch']==1793490119
 assert not c['eventHistoryAvailable'] and c['error'] and c['events']==[]
 assert not d['eventHistoryAvailable'] and d['modules'][0]['codes']
 assert e['eventHistoryAvailable'] and e['events']==[]
 frames=[row['freezeFrame'] for row in f['modules'][1]['codes']]
 example=frames[0]
 assert example['state']=='available' and example['history']=='first-and-last'
 assert example['first']==dict(odometerKm=0,batteryV=12.7,temperatureC=-8,outputRpm=0,turbineRpm=None,actualGear='Free',targetGear='Shift abort',selector='P')
 assert example['last']==dict(odometerKm=12024,batteryV=None,temperatureC=0,outputRpm=982,turbineRpm=300,actualGear=None,targetGear='P',selector='D')
 assert frames[1]['history']=='first-only' and frames[1]['last'] is None
 assert frames[2]['history']=='unknown' and frames[2]['last'] is None
 assert frames[3]==dict(state='failed',history=None,first=None,last=None)
 assert frames[4]==dict(state='unavailable',history=None,first=None,last=None)
 assert 'freezeFrame' not in f['modules'][0]['codes'][0]
 assert 'freezeFrame' not in f['events'][0]['fault'] and 'freezeFrame' not in f['notifications'][0]['fault']
 for data in (stale,restored):
  assert all(row['freezeFrame']==frames[4] for row in data['modules'][1]['codes'])
if sys.argv[1:] == ['--browser-fixtures']:
 print(json.dumps(dict(oldPayload=a,current=f,newGenerationMissing=stale,restoredAfterRestart=restored)))
else:
 print('Production fault API: bounded tail, valid JSON, baseline/new/status, corrupted/incomplete rows, rollover, SD failure, retained snapshots and transmission freeze-frame ownership/JSON PASS')
