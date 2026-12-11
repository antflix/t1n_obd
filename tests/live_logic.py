#!/usr/bin/env python3
"""Engine poll schedule (live_schedule.h) and boost / rail warnings (deviation_alerts.h)."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
TEST = r'''
#include <cassert>
#include <cstdio>
#include <map>
#include "live_schedule.h"
#include "deviation_alerts.h"
using namespace deviation;
static Reading at(double v,uint32_t t){Reading r;r.value=v;r.at=t;r.valid=true;return r;}
int main(){
  // Every other request is the fast group; every group is reached within 32.
  uint32_t slot=0;std::map<int,int> seen;
  for(int i=0;i<64;i++){uint8_t g=liveScheduleNext(slot,[](uint8_t){return true;});if(i%2==0)assert(g==0x10);seen[g]++;}
  assert(seen[0x10]==32&&seen[0x12]==8&&seen[0x30]==8&&seen[0x28]==8);
  for(int g:{0x13,0x18,0x20,0x22})assert(seen[g]==2);
  // Rail is read right before its target, so they pair within one request gap.
  slot=1;assert(liveScheduleNext(slot,[](uint8_t){return true;})==0x12);slot++;
  assert(liveScheduleNext(slot,[](uint8_t){return true;})==0x30);
  // Disabled groups are skipped; none enabled returns 0.
  slot=0;for(int i=0;i<40;i++)assert(liveScheduleNext(slot,[](uint8_t g){return g!=0x10;})!=0x10);
  slot=0;assert(liveScheduleNext(slot,[](uint8_t){return false;})==0);

  // Low boost: three deviating checks under load raise it, three normal clear it.
  State s;uint32_t t=1000;const Reading atmos=at(1000,0);
  for(int i=0;i<2;i++,t+=2500)assert(check(LowBoost,s,at(1500,t),at(2000,t),at(2400,t),atmos,t)==Change::None);
  assert(check(LowBoost,s,at(1500,t),at(2000,t),at(2400,t),atmos,t)==Change::Raised&&s.active&&s.episodes==1);
  t+=2500;assert(check(LowBoost,s,at(1300,t),at(2000,t),at(2400,t),atmos,t)==Change::None&&s.worst==700);
  for(int i=0;i<2;i++){t+=2500;assert(check(LowBoost,s,at(1950,t),at(2000,t),at(2400,t),atmos,t)==Change::None);}
  t+=2500;assert(check(LowBoost,s,at(1950,t),at(2000,t),at(2400,t),atmos,t)==Change::Cleared&&!s.active);
  // A deviation between set and clear thresholds neither raises nor clears.
  State m;t=1000;for(int i=0;i<5;i++,t+=2500)assert(check(LowBoost,m,at(1800,t),at(2000,t),at(2400,t),atmos,t)==Change::None);
  // Low RPM, little boost demand, or an unpaired sample never count.
  State q;t=1000;
  for(int i=0;i<5;i++,t+=2500){
    assert(check(LowBoost,q,at(1000,t),at(2000,t),at(1200,t),atmos,t)==Change::None);
    assert(check(LowBoost,q,at(1000,t),at(1200,t),at(2400,t),atmos,t)==Change::None);
    assert(check(LowBoost,q,at(1000,t-2000),at(2000,t),at(2400,t),atmos,t)==Change::None);
  }
  assert(!q.active);
  // Overboost needs two checks; rail needs a meaningful target.
  State o;t=1000;assert(check(HighBoost,o,at(2400,t),at(2000,t),at(1500,t),atmos,t)==Change::None);
  t+=2500;assert(check(HighBoost,o,at(2400,t),at(2000,t),at(1500,t),atmos,t)==Change::Raised);
  State r;t=1000;for(int i=0;i<5;i++,t+=2500)assert(check(LowRail,r,at(0,t),at(150,t),at(800,t),atmos,t)==Change::None);
  for(int i=0;i<2;i++,t+=2500)assert(check(LowRail,r,at(400,t),at(800,t),at(1800,t),atmos,t)==Change::None);
  assert(check(LowRail,r,at(400,t),at(800,t),at(1800,t),atmos,t)==Change::Raised);
  // Two minutes without a usable check clears an active warning.
  t+=60000;assert(check(LowRail,r,at(400,t),at(800,t),at(300,t),atmos,t)==Change::None&&r.active);
  t+=61000;assert(check(LowRail,r,at(400,t),at(800,t),at(300,t),atmos,t)==Change::Cleared);
  puts("live logic ok");
}
'''

def main():
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / 'test.cpp'
        src.write_text(TEST)
        subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-I' + str(ROOT / 'firmware/t1n_obd'),
                        str(src), '-o', str(Path(tmp) / 'test')], check=True)
        subprocess.run([str(Path(tmp) / 'test')], check=True)

if __name__ == '__main__':
    main()
