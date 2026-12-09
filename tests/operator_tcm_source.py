"""Validate the recovered source table against the compiled fixed EGS52 recipe, no I/O."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
ref = Path(os.environ.get("EGS54_SOURCE", root / ".workbench/rebuild-evidence/egs54-reference/factory-table.json"))
data = json.loads(ref.read_text())["records"]
assert [r["row"] for r in data] == [13, 14, 15, 16, 18, 19]
assert [r["servicePayloadOffset"] for r in data[:4]] == [8, 9, 23, 18]
def arr(i):
    return "{" + ",".join(str(b) for b in bytes.fromhex(data[i]["request"])) + "}"
queries = "{" + ",".join(arr(i) for i in range(4)) + "}"
code = r"""
#include "firmware/t1n_obd/operator_runner.h"
#include <cassert>
struct TestIo : optest::IO {
 unsigned frames=0, releases=0;
 bool session=true, noReply=false;
 bool available() override { return true; }
 bool connect(int) override { return session; }
 bool tcmOutputSessionCurrent() override { return session; }
 void release() override { ++releases; }
 void keepalive() override { assert(false); }
 bool persist(int) override { return true; }
 optest::Reply request(const uint8_t *q,size_t n,uint8_t *out,size_t &len) override {
  unsigned i=frames++;
  if(i<4){
   assert(n==2&&!memcmp(q,operator_tcm::request[i],n));
   memset(out,0,24);out[0]=0x61;out[1]=q[1];if(i==1)out[9]=5;len=24;
  } else {
   assert(i==4&&n==5&&!memcmp(q,operator_tcm::pulse,n));
   if(noReply){len=0;return optest::Reply::NoResponse;}
   out[0]=0x70;out[1]=0x10;len=2;
  }
  return optest::classify(q,n,out,len);
 }
};
int main(){
 const uint8_t reads[4][2]=READS, pulse[]=PULSE, incline[]=INCLINE;
 assert(!memcmp(reads,operator_tcm::request,sizeof(reads)));
 assert(!memcmp(pulse,operator_tcm::pulse,sizeof(pulse)));
 assert(operator_tcm::allowed(pulse,sizeof(pulse))&&!operator_tcm::allowed(incline,sizeof(incline)));
 const uint8_t unsupported[]={0x21,0x32}, release[]={0x30,0x10,0x00};
 assert(!operator_tcm::allowed(unsupported,sizeof(unsupported))&&!operator_tcm::allowed(release,sizeof(release)));
 const size_t min[]={10,10,24,20};
 const size_t offset[]={8,9,23,18};
 for(uint8_t i=0;i<4;++i){
  uint8_t b[24]={0x61,reads[i][1]};
  if(i==1)b[9]=5;
  assert(optest::classify(reads[i],2,b,sizeof(b))==optest::Reply::Accepted);
  assert(operator_tcm::precheck(i,b,min[i]));
  for(size_t n=0;n<min[i];++n)assert(!operator_tcm::precheck(i,b,n));
  b[1]^=1;assert(!operator_tcm::precheck(i,b,sizeof(b)));
  assert(optest::classify(reads[i],2,b,sizeof(b))==optest::Reply::Invalid);
  b[1]^=1;
  b[offset[i]]^=1;assert(!operator_tcm::precheck(i,b,sizeof(b)));
 }
 const uint8_t wrongAck[]={0x70,0x11}, ack[]={0x70,0x10,0x07}, nack[]={0x7f,0x30,0x22};
 assert(optest::classify(pulse,5,wrongAck,sizeof(wrongAck))==optest::Reply::Invalid);
 assert(optest::classify(pulse,5,ack,sizeof(ack))==optest::Reply::Accepted);
 assert(optest::classify(pulse,5,nack,sizeof(nack))==optest::Reply::Rejected);
 // Initialize the runner past its catalog check only in this offline fixture.
 for(int scenario=0;scenario<5;scenario++){
  TestIo io;optest::Runner r(io);r.id=54;r.owned=true;r.phase=1;r.deadline=30000;
  r.state=optest::State::Starting;
  for(unsigned t=1;t<=1501;t+=500)r.tick(t);
  assert(io.frames==4);
  io.noReply=scenario==1;if(scenario==2)io.session=false;
  if(scenario==4){r.job=1;assert(r.stop(r.job));}
  r.tick(scenario==3?3001:2001);r.tick(3002);
  assert(io.frames==(scenario<2?5u:4u)&&!r.owns()&&io.releases==1);
  if(scenario==0)assert(r.state==optest::State::Stopped&&r.commandSent);
  if(scenario==1)assert(r.state==optest::State::NoResponse&&r.commandSent);
  if(scenario>=2)assert(!r.commandSent);
 }
 {TestIo io;optest::Runner r(io);r.restore(54);assert(r.stop(r.job));r.tick(1);
  assert(io.frames==0&&r.state==optest::State::StopUnconfirmed);}

}
""".replace("READS", queries).replace("PULSE",arr(4)).replace("INCLINE",arr(5))
with tempfile.TemporaryDirectory(prefix="egs54-source-") as d:
    src = Path(d)/"test.cpp"
    src.write_text(code)
    executable = Path(d)/"test"
    subprocess.run(["g++","-std=c++17","-Wall","-Wextra","-Werror","-fsanitize=undefined",
                    "-fno-sanitize-recover=all","-I",str(root),str(src),"-o",str(executable)],check=True)
    subprocess.run([str(executable)],check=True)
print("EGS52 source and reply boundary contract passed offline")
