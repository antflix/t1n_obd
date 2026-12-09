"""Exercise the actual Tempmatik transport adapter with no serial/network I/O."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = (root / "firmware/t1n_obd/39_operator_tests.ino").read_text()
adapter = src[src.index("class OperatorIO"):src.index("static OperatorIO operatorIO;")]
pre = r'''
#include <cassert>
#include <array>
#include "firmware/t1n_obd/operator_runner.h"
enum ModuleId {MOD_HZR,MOD_KI,MOD_EWM,MOD_ENGINE,MOD_HBM,MOD_ABS};
ModuleId activeModule=MOD_ENGINE,requestedModule=MOD_ENGINE;
bool absKm20=true;
bool diagnosticSession=true,cr2Connected=true,livePolling=true,busy=false,hzrFanOverrideActive=false;
struct {bool pending=false;} dtcScan;
uint8_t activeEcuAddr=0x12;
uint8_t moduleAddr(ModuleId m){return m==MOD_HZR?0x50:m==MOD_ENGINE?0x12:m==MOD_HBM?0xb0:m==MOD_ABS?0x34:0x20;}
unsigned frames=0,ends=0,resumes=0,wireDrops=0;
struct {uint8_t testerAddr=0xf1;uint32_t baud=9600;}cfg;
int moduleObdPin(ModuleId m){return m==MOD_HBM?15:7;}
void releaseKL(){++wireDrops;}void allRelaysOff(){}
void disconnectCurrentModule(){assert(diagnosticSession);diagnosticSession=false;cr2Connected=false;ends++;}
bool connectModule(ModuleId m){activeModule=m;activeEcuAddr=moduleAddr(m);cr2Connected=m==MOD_ENGINE;return diagnosticSession=true;}
bool sendKwpPayload(const uint8_t *q,size_t n,uint8_t *out,size_t &len,unsigned){
 assert(diagnosticSession&&busy);
 if(activeModule==MOD_HZR)assert(activeEcuAddr==0x50&&n==2);
 else if(activeModule==MOD_HBM)assert(activeEcuAddr==0xb0&&cfg.baud==10400&&cfg.testerAddr==0xf3&&n==7);
 else assert(activeModule==MOD_ENGINE&&cr2Connected&&activeEcuAddr==0x12&&q[0]==0x30);
 ++frames;out[0]=q[0]+0x40;out[1]=q[1];len=2;return true;
}
bool responsePayload(const uint8_t *frame,size_t n,const uint8_t *&p,size_t &pn){p=frame;pn=n;return true;}
void monitorStart(ModuleId m){assert(m==MOD_ENGINE&&!diagnosticSession);++resumes;}
void testerPresent(){}
uint32_t millis(){return 1;}
optest::Reply operatorAbsRequest(const uint8_t *q,size_t n,uint8_t *,size_t &){
 assert(diagnosticSession&&activeModule==MOD_ABS&&activeEcuAddr==0x34&&cfg.testerAddr==0xf3&&n==13&&q[0]==0x31);
 ++frames;return optest::Reply::Accepted;
}
struct Preferences{
 bool begin(const char*,bool){return true;} void end(){}
 int putUChar(const char*,int){return 1;} bool getBool(const char*,bool){return false;}
 int putBool(const char*,bool){return 1;}
};
'''
main = r'''
int main(){
 OperatorIO io;const auto &start=operator_tempmatik::start;
 uint8_t out[256];size_t len=8;
 assert(io.connect(8)&&!livePolling&&activeModule==MOD_HZR&&ends==1);
 assert(io.request(start,sizeof(start),out,len)==optest::Reply::Accepted&&frames==1);
 const uint8_t unrelated[]={0x30,0x10,0x07,0xFF,0x04};
 assert(io.request(unrelated,sizeof(unrelated),out,len)==optest::Reply::Invalid&&len==0&&frames==1);
 activeModule=MOD_KI;
 assert(io.request(start,sizeof(start),out,len)==optest::Reply::Invalid&&frames==1);
 activeModule=MOD_HZR;activeEcuAddr=0x51;
 assert(!io.connect(8));
 assert(io.request(start,sizeof(start),out,len)==optest::Reply::Invalid&&frames==1);
 activeEcuAddr=0x50;
 io.teardown();assert(ends==2&&!diagnosticSession);
 assert(io.request(start,sizeof(start),out,len)==optest::Reply::Invalid&&frames==1);
 io.release();assert(ends==2&&resumes==1);
 const auto &egr=operator_engine_output::egr;
 const auto &boost=operator_engine_output::boost;
 const auto &restore=operator_engine_output::release;
 assert(io.connect(56)&&io.engineOutputSessionCurrent(56));
 assert(!io.engineOutputSessionCurrent(57));
 assert(io.request(boost[0],sizeof(boost[0]),out,len)==optest::Reply::Invalid&&frames==1);
 assert(io.request(egr[0],sizeof(egr[0]),out,len)==optest::Reply::Accepted&&frames==2);
 cr2Connected=false;
 assert(io.request(egr[1],sizeof(egr[1]),out,len)==optest::Reply::Invalid&&frames==2);
 assert(io.connect(56)&&ends==3&&io.engineOutputSessionCurrent(56));
 assert(io.request(restore,sizeof(restore),out,len)==optest::Reply::Accepted&&frames==3);
 io.teardown();io.release();assert(ends==4&&resumes==2);
 assert(io.connect(57)&&io.engineOutputSessionCurrent(57));
 assert(io.request(egr[1],sizeof(egr[1]),out,len)==optest::Reply::Invalid&&frames==3);
 assert(io.request(boost[1],sizeof(boost[1]),out,len)==optest::Reply::Accepted&&frames==4);
 io.teardown();io.release();assert(ends==5&&resumes==3);
 const auto &fan=operator_hbm::fan;
 assert(io.connect(55)&&activeModule==MOD_HBM&&io.hbmCurrent());
 auto rejected=std::array<uint8_t,7>{0x31,0x02,1,0x7d,0,0,0};
 assert(io.request(rejected.data(),7,out,len)==optest::Reply::Invalid&&frames==4);
 assert(io.request(fan,7,out,len)==optest::Reply::Accepted&&frames==5);
 activeModule=MOD_HZR;
 assert(io.request(fan,7,out,len)==optest::Reply::Invalid&&frames==5);
 activeModule=MOD_HBM;activeEcuAddr=0xb1;
 assert(io.request(fan,7,out,len)==optest::Reply::Invalid&&frames==5);
 io.teardown();assert(!diagnosticSession&&wireDrops==1&&cfg.baud==9600&&cfg.testerAddr==0xf1&&activeModule==MOD_ENGINE);
 io.release();assert(ends==5&&resumes==4);
 assert(!io.connect(52));io.release();assert(frames==5);
 cfg.testerAddr=0xf3;
 assert(io.connect(52)&&activeModule==MOD_ABS);
 assert(io.request(abs_pulse::kOn,13,out,len)==optest::Reply::Invalid&&frames==5);
 assert(io.request(operator_abs::indicatorOn,13,out,len)==optest::Reply::Accepted&&frames==6);
 io.teardown();assert(!diagnosticSession&&activeModule==MOD_ENGINE);
 assert(io.connect(53)&&activeModule==MOD_ABS);
 assert(io.request(operator_abs::indicatorOn,13,out,len)==optest::Reply::Invalid&&frames==6);
 assert(io.request(abs_pulse::kOn,13,out,len)==optest::Reply::Accepted&&frames==7);
 io.release();assert(!diagnosticSession&&activeModule==MOD_ENGINE);

}
'''
with tempfile.TemporaryDirectory() as folder:
    temp = Path(folder)
    (temp / "test.cpp").write_text(pre + adapter + main)
    subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=undefined", "-fno-sanitize-recover=all",
                    "-I", str(root), str(temp / "test.cpp"), "-o", str(temp / "test")], check=True)
    subprocess.run([str(temp / "test")], check=True)
print("Production adapter: HVAC/CR2/HBM/KM20 route isolation, wrong module/address and cross-recipe writes rejected, teardown PASS")
