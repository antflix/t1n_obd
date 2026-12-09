#!/usr/bin/env python3
from pathlib import Path
import subprocess
out=Path(__file__).resolve().parent
evidence=out.parent
src=evidence.parent/'rebuild/firmware/t1n_obd'
hal=evidence/'audio-source-reference/tests/audio_hal'
prog=(hal/'runtime_prefix.h').read_text()
old='static int xTaskCreate(void(*)(void*),'
assert old in prog
prog=prog.replace(old,'static void (*audioTask)(void*)=nullptr;\nstatic int xTaskCreate(void(*entry)(void*),')
prog=prog.replace('assert(stack==4096);return audioTaskAvailable?pdPASS:0;', 'assert(stack==4096);if(audioTaskAvailable)audioTask=entry;return audioTaskAvailable?pdPASS:0;')
port=r'''
#define OUTPUT 1
#define LOW 0
static void pinMode(int pin,int mode){assert(lockDepth==0);gpio_set_direction(pin,mode);}
static void digitalWrite(int pin,int v){assert(lockDepth==0);gpio_set_level(pin,v);}
struct TestEnd {};
static void workerDelay(uint32_t ms){
 assert(lockDepth==0 && ms==4);
 now+=ms;
 if(now>16000)throw TestEnd{};
 if(now==5){
  audible::Request preview;preview.command=audible::Command::Preview;
  assert(audibleEnqueue(preview));
 }
 integrationTick();
}
'''
prog += '\nstatic void integrationTick();\n'+port
c=(src/'39_critical_alerts.ino').read_text()
prog += c[c.index('static const CriticalRule criticalRules[]'):c.index('void criticalAlertsTick')]
display=(src/'p4_display_test.h').read_text()
prog+='\n'+'\n'.join(l for l in display.splitlines() if l.startswith('static constexpr int'))+'\n'
router=(src/'15_relay_router.ino').read_text()
prog+=router[router.index('static constexpr uint8_t K_RX'):router.index('static const uint8_t K_OBD')]
prog+='\n'+(src/'39_speaker_alerts.ino').read_text().replace('#include "p4_display_test.h"','').replace("vTaskDelay(pdMS_TO_TICKS(4)","workerDelay(pdMS_TO_TICKS(4)")+'\n'
prog+=r'''
static void integrationTick(){audibleTick();}
int main(){
 fake::reset();
 audibleBegin();
 assert(audioTask && !fake::amp && !fake::writes);
 try {audioTask(nullptr);assert(false);} catch(const TestEnd&) {}
 assert(audibleRead().hardware==audible::HardwareStatus::Ready);
 assert(audibleRead().response==1&&audibleScheduler.voice.priority==audible::Priority::None);
 assert(fake::writes>2700&&!fake::amp&&!fake::channels);
 audibleOutput.shutdown();fake::clean();
 puts("production audio task: silent boot, queued 15 s preview, finite release, pin assertions PASS");
}
'''
p=out/'worker.cpp';p.write_text(prog)
flags=['-I'+str(hal),'-I'+str(src),'-fsanitize=undefined']
subprocess.run(['gcc','-Dcalloc=fake_calloc','-Dfree=fake_free','-std=c11',*flags,'-c',str(src/'src/es8311/es8311.c'),'-o',str(out/'codec.o')],check=True)
subprocess.run(['g++','-std=c++17','-fkeep-inline-functions',*flags,str(p),str(out/'codec.o'),'-o',str(out/'worker')],check=True)
subprocess.run([str(out/'worker')],check=True)
bad=out/'worker-wrong-pin.cpp'
bad.write_text(prog.replace('T1N_REWIRED_AUDIO ? 23 : 7','T1N_REWIRED_AUDIO ? 7 : 7'))
r=subprocess.run(['g++','-std=c++17',*flags,'-fsyntax-only',str(bad)],capture_output=True,text=True)
assert r.returncode and 'Only fourth ABS TX' in r.stderr,r.stderr
print('GPIO7 conflict is rejected at compile time PASS')
