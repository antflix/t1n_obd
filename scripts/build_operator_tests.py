#!/usr/bin/env python3
"""Generate flash/static views from the single operator catalog; no bus commands."""
import json,pathlib
ROOT=pathlib.Path(__file__).resolve().parents[1]
data=json.loads((ROOT/'data/operator_tests.json').read_text())
assert [t['id'] for t in data['tests']]==[1,2,3,4,5,6,8,9,10,11,12,13,14,15,16,17,18,20,21,28,29,30,31,32,51,52,53,55,56,57]
q=lambda x:json.dumps(x,ensure_ascii=True)
header='#pragma once\nstruct OperatorGuide { int id; const char *title,*module,*kind,*setup,*run,*watch,*stop,*implication,*reason,*evidence; bool enabled; };\nstatic const OperatorGuide OP_GUIDES[]={\n'
for t in data['tests']:
 header+='  {'+str(t['id'])+','+','.join(q(t[k]) for k in ['title','module','kind','setup','run','watch','stop','implication','reason','evidence'])+','+str(t['enabled']).lower()+'},\n'
header+='};\nstatic const OperatorGuide *operatorGuide(int id){for(const auto &g:OP_GUIDES)if(g.id==id)return &g;return nullptr;}\n'
(ROOT/'firmware/t1n_obd/operator_catalog.h').write_text(header)
(ROOT/'firmware/sdcard/operator-tests.json').write_text(json.dumps(data,ensure_ascii=True,separators=(',',':')))
assets={'CATALOG':json.dumps(data,ensure_ascii=True,separators=(',',':'))}
for name,file in [('JS','operator-tests.js'),('CSS','operator-tests.css')]:
 p=ROOT/'firmware/sdcard'/file
 if p.exists():assets[name]=p.read_text()
(ROOT/'firmware/t1n_obd/operator_assets_generated.h').write_text('#pragma once\n'+''.join('static const char OP_'+name+'[] PROGMEM=R"OPTASSET('+body+')OPTASSET";\n' for name,body in assets.items()))
print(f"Generated {len(data['tests'])} operator guides and shared flash assets")
