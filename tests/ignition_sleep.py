"""Native test of the R12 ignition sleep decision (93_ignition_sleep.ino)."""
import pathlib, re, subprocess, tempfile
ROOT = pathlib.Path(__file__).resolve().parents[1]
src = (ROOT / 'firmware/t1n_obd/93_ignition_sleep.ino').read_text()


def function(signature):
    a = src.index(signature); i = src.index('{', a); depth = 1; j = i + 1
    while depth:
        depth += (src[j] == '{') - (src[j] == '}'); j += 1
    return src[a:j]


program = r'''
#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>
using String=std::string;
constexpr int HIGH=1,LOW=0;
constexpr int T1N_IGNITION_SENSE_PIN=3;
uint32_t ticks=0;uint32_t millis(){return ticks;}
int ignitionLevel=LOW;int digitalRead(int){return ignitionLevel;}
std::vector<String> log_;void activity(const String &s){log_.push_back(s);}
bool moving=false,updating=false,testing=false,engineContacted=false;uint32_t engineLastContactMs=0;
bool faultVehicleMoving(){return moving;}bool selfUpdateBusy(){return updating;}bool operatorOwns(){return testing;}
int sleeps=0;
static volatile bool ignSeenOn=false,ignHigh=false;static volatile uint32_t ignOffSinceMs=0;
static bool ignLoggedOn=false,ignLoggedOff=false;static uint32_t ignHoldLogMs=0;
// Deep sleep ends this run: like a reboot, nothing carries over.
static void ignitionSleepNow(){sleeps++;ignSeenOn=false;ignOffSinceMs=0;ignLoggedOn=ignLoggedOff=false;}
static constexpr uint32_t IGN_OFF_SLEEP_MS=6000;
''' + function('static void ignitionSample(') + '\n' + function('bool ignitionKeyOff(') + '\n' + function('static const char *ignitionSleepHold(') + '\n' + function('void ignitionSleepTick(') + r'''
uint32_t loopEvery=10;
void run(uint32_t ms){for(uint32_t end=ticks+ms;ticks<end;ticks+=10){if(ticks%20==0)ignitionSample(ignitionLevel==HIGH,ticks);if(ticks%loopEvery==0)ignitionSleepTick();}}
int main(){
 ticks=1000;
 // Bench or USB power: the ignition is never seen on, so it never sleeps.
 run(60000);assert(sleeps==0&&log_.empty());
 // Ignition on, then off: asleep after 6 s, not before.
 ignitionLevel=HIGH;run(1000);ignitionLevel=LOW;run(5900);assert(sleeps==0);
 run(200);assert(sleeps==1);
 // A key turned back on within 6 s cancels it.
 sleeps=0;ignOffSinceMs=0;ignitionLevel=HIGH;run(500);ignitionLevel=LOW;run(4000);
 ignitionLevel=HIGH;run(500);ignitionLevel=LOW;run(4000);assert(sleeps==0);run(2100);assert(sleeps==1);
 // Holds: moving, an update, a guided test, or an engine that still answers.
 for(int k=0;k<4;k++){
  sleeps=0;ignOffSinceMs=0;ignitionLevel=HIGH;run(100);ignitionLevel=LOW;
  moving=k==0;updating=k==1;testing=k==2;engineContacted=k==3;
  for(uint32_t end=ticks+20000;ticks<end;ticks+=10){if(k==3)engineLastContactMs=ticks;if(ticks%20==0)ignitionSample(false,ticks);ignitionSleepTick();}
  assert(sleeps==0);
  moving=updating=testing=false;engineContacted=k==3;run(7000);assert(sleeps==1);
 }
 // A loop held 3 s at a time by K-line timeouts still sleeps on time: the
 // sampler timestamps key-off, and key-off pauses new K-line work.
 sleeps=0;ignitionLevel=HIGH;run(100);assert(!ignitionKeyOff());
 loopEvery=3000;ignitionLevel=LOW;run(1000);assert(ignitionKeyOff());
 moving=true;assert(!ignitionKeyOff());moving=false;
 run(5000);assert(sleeps==0);run(3000);assert(sleeps==1);loopEvery=10;
 // Never armed on the bench: no pause, no sleep.
 run(30000);assert(!ignitionKeyOff()&&sleeps==1);
 std::cout<<"Ignition sleep: awake on the bench, 6 s after key off even with a slow loop, key on cancels, K-line pause on key-off, moving/update/test/engine reply hold PASS\n";
}
'''
with tempfile.TemporaryDirectory() as d:
    c = pathlib.Path(d) / 'ignition_sleep.cpp'; c.write_text(program)
    subprocess.run(['g++', '-std=c++17', '-Wall', '-Werror', '-Wno-unused-function', str(c), '-o', d + '/t'], check=True)
    subprocess.run([d + '/t'], check=True)
