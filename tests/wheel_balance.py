#!/usr/bin/env python3
"""Wheel-balance vectors through the firmware header and the web copy; no device I/O."""
import json,pathlib,subprocess,tempfile
ROOT=pathlib.Path(__file__).resolve().parents[1]
cases=json.loads((ROOT/'tests/wheel_balance.json').read_text())['cases']
NAMES={0:'unknown',1:'ok',2:'watch',3:'off'}
rows=''.join('{{%s},%sf},\n'%(','.join('%sf'%float(v) for v in c['speed']),float(c['min'])) for c in cases)
program='''#include <cstdio>
#include "wheel_balance.h"
struct Case{float s[4];float min;};
static const Case cases[]={%s};
int main(){
  std::printf("[");
  for(unsigned i=0;i<sizeof(cases)/sizeof(*cases);i++){
    wheels::Input in{};for(int w=0;w<4;w++){in.speed[w]=cases[i].s[w];in.valid[w]=cases[i].s[w]>=0;}
    const wheels::Result r=wheels::evaluate(in,cases[i].min);
    std::printf("%%s{\\"overall\\":%%d,\\"moving\\":%%d,\\"turning\\":%%d,\\"worst\\":%%d,\\"levels\\":[%%d,%%d,%%d,%%d],\\"dead\\":[%%d,%%d,%%d,%%d],\\"share\\":[%%.6f,%%.6f,%%.6f,%%.6f]}",
      i?",":"",r.overall,r.moving,r.turning,r.worst,r.level[0],r.level[1],r.level[2],r.level[3],r.dead[0],r.dead[1],r.dead[2],r.dead[3],r.share[0],r.share[1],r.share[2],r.share[3]);
  }
  std::printf("]");
  wheels::Session s;wheels::Input in{{400,400,400,412},{true,true,true,true}};
  for(int i=0;i<25;i++)s.add(wheels::evaluate(in,100));
  return s.ready()&&s.average(3)>0.02f&&s.average(3)<0.03f?0:1;
}'''%rows
with tempfile.TemporaryDirectory() as d:
    src=pathlib.Path(d)/'w.cpp';exe=pathlib.Path(d)/'w';src.write_text(program)
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-I'+str(ROOT/'firmware/t1n_obd'),str(src),'-o',str(exe)],check=True)
    native=json.loads(subprocess.run([str(exe)],check=True,capture_output=True,text=True).stdout)
js=subprocess.run(['node','--input-type=module','-e','''
import {evaluateWheels,wheelSession} from %s;
const cases=%s;
const out=cases.map(c=>evaluateWheels(c.speed,c.min));
const s=wheelSession(Array.from({length:25},()=>[400,400,400,412]),100);
console.log(JSON.stringify({out,session:s}));'''%(json.dumps(str(ROOT/'web/src/lib/wheels.js')),json.dumps(cases))],check=True,capture_output=True,text=True,cwd=ROOT)
web=json.loads(js.stdout)
assert web['session']['ready'] and 0.02<web['session']['average'][3]<0.03
for c,n,w in zip(cases,native,web['out']):
    name=c['name']
    assert NAMES[n['overall']]==w['overall']==c['overall'],(name,n,w)
    if 'moving' in c:assert bool(n['moving'])==w['moving']==c['moving'],name
    if 'turning' in c:assert bool(n['turning'])==w['turning']==c['turning'],name
    if 'levels' in c:assert [NAMES[x] for x in n['levels']]==w['level']==c['levels'],(name,n,w)
    if 'worst' in c:assert n['worst']==w['worst']==c['worst'],name
    if 'dead' in c:assert [bool(x) for x in n['dead']]==w['dead']==c['dead'],name
    for a,b in zip(n['share'],w['share']):assert abs(a-b)<1e-4,(name,n['share'],w['share'])
print('Wheel balance: %d vectors agree in firmware and web, turning and drive slip not flagged PASS'%len(cases))
