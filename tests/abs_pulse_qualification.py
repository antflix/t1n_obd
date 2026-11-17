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
void assertBounded(){
 assert(onCount()==1&&actualOffCount()==1);
 assert(absQualification->records[abs_pulse::On].attempted&&absQualification->records[abs_off::Off].attempted);
 assert(absQualification->offTxAtMs-absQualification->onTxAtMs<=2001);
}
int main(){
 absQualificationRoutes();pulseReset();
 assert(web.handlers.count({"/api/abs/pulse-qualification",HTTP_POST}));
 assert(!web.handlers.count({"/api/abs/off-qualification",HTTP_POST}));
 web.handlers[{"/api/abs/pulse-qualification",HTTP_GET}]();assert(transmitted.empty());
 web.args["confirm"]="parked-key-on-engine-off";absQualificationStart();assert(web.status==400&&transmitted.empty());
 for(uint32_t now:{1000U,0xffffff00U}){
  pulseReset(Normal,now);start();run();assertBounded();assert(absQualification->state==AQ_DONE&&!absQualificationOwnsUart());
  assert(abs_off::feedback(absQualification->records[abs_pulse::During])==1);
 }
 absQualificationStatus();const std::string pulseJson=web.body;
 pulseReset();web.handlers[{"/api/abs/pulse-qualification/stop",HTTP_POST}]();assert(web.status==200&&transmitted.empty());
 pulseReset();start();for(unsigned i=0;i<5;i++)absQualificationTick();assert(absQualificationHolding());
 web.requestPath="/api/history/data";bool nextCalled=false;web.middleware(web,[&]{nextCalled=true;return true;});assert(!nextCalled&&web.status==409);
 web.handlers[{"/api/abs/pulse-qualification/stop",HTTP_POST}]();assert(web.status==202);
 absQualificationTick();assertBounded();assert(absQualification->offTxAtMs-absQualification->onTxAtMs<2000&&!absQualificationOwnsUart());
 pulseReset();start();absQualificationTick();web.handlers[{"/api/abs/pulse-qualification/stop",HTTP_POST}]();absQualificationTick();assert(onCount()==0&&!absQualificationOwnsUart());
 pulseReset();start();for(unsigned i=0;i<5;i++)absQualificationTick();ticks=absQualification->onTxAtMs+2000;
 web.requestPath="/api/history/data";nextCalled=false;web.middleware(web,[&]{nextCalled=true;return true;});assert(nextCalled&&!absQualificationOwnsUart());assertBounded();
 for(Fault f:{MissingDownload,BadDownloadCrc,Moving,Running,InitialOn,OverflowBefore}){
  pulseReset(f);start();run();assert(onCount()==0&&actualOffCount()==0&&!absQualificationOwnsUart());
 }
 for(int mode=0;mode<3;mode++){
  pulseReset();missingOn=mode==0;negativeOn=mode==1;pendingOn=mode==2;start();run();assertBounded();
  assert(absQualification->state==AQ_FAILED&&!absQualificationOwnsUart());
  assert(!absQualification->records[abs_pulse::During].attempted);
 }
 pulseReset();missingDuring=true;start();run();assertBounded();assert(absQualification->state==AQ_DONE);
 pulseReset();missingOff=true;start();run();assertBounded();assert(absQualification->state==AQ_FAILED&&!absQualificationOwnsUart());
 pulseReset(FinalOn);missingOff=true;start();run();assertBounded();assert(absQualification->state==AQ_ATTENTION&&absQualificationOwnsUart());
 // Worst allowed P3/byte timing skips optional feedback rather than delaying OFF.
 pulseReset();cfg.p3MinMs=250;cfg.byteSpacingUs=10000;start();run();assertBounded();
 assert(!absQualification->records[abs_pulse::During].attempted);
 for(Fault f:{PendingOff,FinalOn,UnknownFinal,MissingFinal}){
  pulseReset(f);start();run();assertBounded();assert(absQualification->state==AQ_ATTENTION&&absQualificationOwnsUart());
  web.handlers[{"/api/abs/pulse-qualification/cancel",HTTP_POST}]();assert(web.status==409&&absQualificationOwnsUart());
  assert(absQualificationRejectUpdate()&&web.status==409&&absQualificationOwnsUart());
 }
 pulseReset(FinalOn);start();run();assert(absQualificationOwnsUart());fault=Normal;
 web.handlers[{"/api/abs/pulse-qualification/stop",HTTP_POST}]();absQualificationTick();
 assert(onCount()==1&&actualOffCount()==2&&!absQualificationOwnsUart());
 pulseReset();start();for(unsigned i=0;i<4;i++)absQualificationTick();
 absQualification->cancel=true;absQualificationTick();assert(onCount()==0&&!absQualificationOwnsUart());
 pulseReset();onTransmit=[]{absQualification->cancel=true;};start();run();assertBounded();assert(!absQualificationOwnsUart());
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
    assert data['hasOnCommand'] is True and len(data['records'])==8
    assert data['records'][6]['payload']=='73 23 00'
    assert data['records'][7]['payload']=='6A 03 00 00 FF 00 FF'
    print('Actual Start/Stop controller: no ON without prerequisites; one ON; OFF <=2 s; no TX/RX debug allocation; lost/negative/pending ON still sends OFF; optional feedback deadline; final-stop lease; cancellation; clock wrap PASS')
