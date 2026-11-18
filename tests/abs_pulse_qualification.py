"""Offline execution of the real pulse controller; never contacts hardware."""
from pathlib import Path
import importlib.util
import json
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('off_fixture',ROOT/'tests/abs_off_qualification.py')
off=importlib.util.module_from_spec(spec);spec.loader.exec_module(off)
prefix=off.program[:off.program.index('int main(){')]
prefix=prefix.replace('web.args["confirm"]="parked-key-on-engine-off"','web.args["confirm"]="parked-key-on-engine-off-one-pump-pulse"')
prefix=prefix.replace('Fault fault=Normal;','Fault fault=Normal;\nbool missingOn=false,negativeOn=false,pendingOn=false,missingDuring=false,pulseActive=false;\nstd::function<void()> onTransmit;')
prefix=prefix.replace('uint32_t millis(){return ticks;}','bool pulseActive;\nuint32_t millis(){return ticks;}')
prefix=prefix.replace('String bytesHex(const uint8_t*,size_t){return "fixture";}','String bytesHex(const uint8_t*,size_t){assert(!pulseActive);return "fixture";}')
prefix=prefix.replace('bool missingOn=false,negativeOn=false,pendingOn=false,missingDuring=false,pulseActive=false;','bool missingOn=false,negativeOn=false,pendingOn=false,missingDuring=false,missingOff=false;')
prefix=prefix.replace('assert(step<abs_off::Count); // No arbitrary payload and no ON request exists.', 'assert(step<abs_off::Count);') # Existing comment differs; insert before actual assert.
prefix=prefix.replace('assert(step<abs_off::Count);', 'if(q==std::vector<uint8_t>(abs_pulse::kOn,abs_pulse::kOn+13))step=abs_pulse::On;\n assert(step<abs_pulse::Count);')
prefix=prefix.replace('std::vector<uint8_t>reply;','''std::vector<uint8_t>reply;
 if(step==abs_pulse::On){
  pulseActive=true;if(onTransmit)onTransmit();
  if(missingOn)return;
  enqueue(rxFrame(negativeOn?std::vector<uint8_t>{0x7f,0x31,0}:pendingOn?std::vector<uint8_t>{0x7f,0x31,0x78}:std::vector<uint8_t>{0x73,0x23,0}));return;
 }
 if(step==abs_off::Off){pulseActive=false;if(missingOff)return;}
''')
prefix=prefix.replace('[](const auto&p){return p[0]==0x31;});\n  if(!final', '[](const auto&p){return p[0]==0x31&&p[3]==0;});\n  if(pulseActive){if(missingDuring)return;enqueue(rxFrame({0x6a,3,0,0,0xff,0,0xff}));return;}\n  if(!final')
prefix=prefix.replace('i<10&&absQualification->state==AQ_RUNNING;i++)absQualificationTick();','i<4000&&absQualification->state==AQ_RUNNING;i++){absQualificationTick();delay(1);}')
prefix='#define T1N_ABS_PULSE_QUALIFICATION\n#include "abs_pump_pulse.h"\n'+prefix
program=prefix+r'''
void pulseReset(Fault f=Normal,uint32_t now=1000){reset(f,now);missingOn=negativeOn=pendingOn=missingDuring=missingOff=pulseActive=false;onTransmit={};}
size_t onCount(){return std::count_if(transmitted.begin(),transmitted.end(),[](const auto&p){return p[0]==0x31&&p[3]==255;});}
size_t actualOffCount(){return std::count_if(transmitted.begin(),transmitted.end(),[](const auto&p){return p[0]==0x31&&p[3]==0;});}
void beginHolding(){start();for(unsigned i=0;i<5;i++)absQualificationTick();assert(absQualificationHolding()&&onCount()==1&&actualOffCount()==0);}
void stop(){web.handlers[{"/api/abs/pulse-qualification/stop",HTTP_POST}]();absQualificationTick();}
int main(){
 absQualificationRoutes();pulseReset();
 web.handlers[{"/api/abs/pulse-qualification",HTTP_GET}]();assert(transmitted.empty());
 web.args["confirm"]="parked-key-on-engine-off";absQualificationStart();assert(web.status==400&&transmitted.empty());
 for(Fault f:{Normal,Moving,Running,InitialOn,OverflowBefore}){
  pulseReset(f);web.args["mode"]="read-only";web.args["confirm"]="parked-key-on-engine-off-read-only";
  absQualificationStart();assert(web.status==202);run();
  assert(!absQualificationOwnsUart()&&absQualification->readOnly&&onCount()==0&&actualOffCount()==0);
  for(const auto&q:transmitted)assert(q[0]==0x2a);
  assert(!absQualification->records[abs_off::Download].attempted);
 }
 for(uint32_t now:{1000U,0xffffff00U}){
  pulseReset(Normal,now);beginHolding();auto sent=transmitted.size();
  for(unsigned i=0;i<60;i++){ticks+=1000;absQualificationTick();}
  assert(absQualificationHolding()&&absQualificationOwnsUart()&&transmitted.size()==sent&&actualOffCount()==0);
  web.requestPath="/abs-pulse-qualification";bool opened=false;web.middleware(web,[&]{opened=true;return true;});assert(opened);
  web.requestPath="/api/history/data";bool entered=false;web.middleware(web,[&]{entered=true;return true;});assert(!entered&&web.status==409);
  stop();assert(onCount()==1&&actualOffCount()==1&&!absQualificationOwnsUart()&&absQualification->state==AQ_DONE);
  assert(absQualification->offTxAtMs-absQualification->onTxAtMs>=60000);
 }
 absQualificationStatus();const std::string pulseJson=web.body;
 pulseReset();stop();assert(web.status==200&&transmitted.empty());
 pulseReset();start();absQualificationTick();stop();assert(onCount()==0&&!absQualificationOwnsUart());
 for(Fault f:{MissingDownload,BadDownloadCrc,Moving,Running,InitialOn,OverflowBefore}){
  pulseReset(f);start();run();assert(onCount()==0&&actualOffCount()==0&&!absQualificationOwnsUart());
 }
 for(int mode=0;mode<3;mode++){
  pulseReset();missingOn=mode==0;negativeOn=mode==1;pendingOn=mode==2;start();run();
  assert(onCount()==1&&actualOffCount()==1&&absQualification->state==AQ_FAILED&&!absQualificationOwnsUart());
 }
 for(Fault f:{PendingOff,FinalOn,UnknownFinal,MissingFinal}){
  pulseReset(f);beginHolding();stop();assert(absQualification->state==AQ_ATTENTION&&absQualificationOwnsUart());
  assert(absQualificationRejectUpdate()&&web.status==409);
 }
 pulseReset(FinalOn);beginHolding();stop();fault=Normal;stop();assert(onCount()==1&&actualOffCount()==2&&!absQualificationOwnsUart());
 pulseReset();missingOff=true;beginHolding();stop();assert(absQualification->state==AQ_FAILED&&!absQualificationOwnsUart());
 std::cout<<pulseJson<<"\nPAGE\n";absQualificationPage();std::cout<<web.body;
}
'''
with tempfile.TemporaryDirectory(prefix='t1n-abs-pulse-') as folder:
    cpp=Path(folder)/'pulse.cpp';binary=Path(folder)/'pulse';cpp.write_text(program)
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-Wno-misleading-indentation',
                    '-I'+str(ROOT/'tests/fakes'),'-I'+str(ROOT/'firmware/t1n_obd'),str(cpp),'-o',str(binary)],check=True)
    result=subprocess.run([str(binary)],capture_output=True,text=True,check=True)
    payload,page=result.stdout.split('\nPAGE\n',1)
    data=json.loads(payload)
    page_file=Path(folder)/'pulse.html';page_file.write_text(page)
    subprocess.run(['node','-e',r'''
const vm=require('vm'),fs=require('fs'),assert=require('assert');
const html=fs.readFileSync(process.argv[1],'utf8'),js=html.match(/<script>([\s\S]*?)<\/script>/)[1];
assert(html.includes('>Start</button>')||html.includes(' Start</button>'));assert(html.includes('Stop</button>'));
const calls=[],elements={};
const context={document:{getElementById:id=>elements[id]??={checked:false,textContent:''}},
 fetch:async(path,opts={})=>{calls.push({path,opts});return {ok:true,json:async()=>({state:'idle',message:'',ownsUart:false})};},
 setTimeout:()=>{},setInterval:()=>{}};
vm.runInNewContext(js,context);
(async()=>{await new Promise(setImmediate);assert.equal(calls.length,1);assert.equal(calls[0].path,'/api/abs/pulse-qualification');assert(!calls[0].opts.method);
 elements.start.onclick();assert.equal(calls.length,1);elements.parked.checked=true;elements.start.onclick();await new Promise(setImmediate);
 assert.equal(calls.length,2);assert.equal(calls[1].opts.method,'POST');assert.equal(calls[1].opts.body,'confirm=parked-key-on-engine-off-one-pump-pulse');
 assert(!elements.parked.checked);elements.cancel.onclick();await new Promise(setImmediate);assert.equal(calls[2].path,'/api/abs/pulse-qualification/stop');
})().catch(e=>{console.error(e);process.exitCode=1;});
''',str(page_file)],check=True)
    assert data['hasOnCommand'] is True and len(data['records'])==7
    assert data['records'][6]['payload']=='73 23 00'
    print('Manual Start/Stop controller: no timed OFF or extra ECU requests during a 60-second wait; Stop verified;  no ON without prerequisites; one ON; explicit Stop; no TX/RX debug allocation; lost/negative/pending ON still sends OFF;  final-stop lease; cancellation; clock wrap PASS')
