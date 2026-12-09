#!/usr/bin/env python3
"""Pinned-reference checks; none of these replays are transmitted or imported by firmware."""
import pathlib,json,sys,hashlib
R=pathlib.Path(__file__).resolve().parents[1];ref=R/'docs/operator-tests/reference';sys.path.insert(0,str(ref))
for line in (ref/'SHA256SUMS.txt').read_text().splitlines():
 sha,name=line.split(maxsplit=1);assert hashlib.sha256((ref/name.lstrip('*')).read_bytes()).hexdigest()==sha,name
catalog=json.loads((R/'data/operator_tests.json').read_text())['tests'];paths=json.loads((ref/'path-catalog.json').read_text())
ids=[1,3,9,10,11,12,13,14,15,16,17,18,20,21,28,29,30,31,32,51]
assert [g['id'] for g in catalog]==sorted(ids+[2,4,5,6,8,52,53,55,56,57]) and sorted(map(int,paths))==ids
rows=0;slots=0
for key,path in paths.items():
 if 'guided_reference' in path:continue
 rows+=1
 for case in path['slot_cases']:
  slots+=1
  for name in ['normal','timeout']:
   assert case[name][-1]['kind']=='host_state'
   for event in case[name]:
    if event['kind']!='dispatch':continue
    row=path['descriptor'][str(event['row'])]
    assert event['packet']==row['packet_index']
    assert event['payload']==row['payload']
assert rows==13 and slots>100
# Safe recipes use source bytes; the real-time runner never follows DRB retry counts.
expected={1:['30 10 07 FF 02','30 10 07 FF 00'],3:['30 10 07 FF 08','30 10 07 FF 00'],10:['31 23 02','32 23 01'],11:['31 23 06','32 23 01'],12:['31 23 03 00','31 23 03 01','32 23 01']}
for id,commands in expected.items():
 values=[r['payload'].upper() for r in paths[str(id)]['descriptor'].values()]
 for command in commands:assert command in values,(id,command,values)
from tcm_read_coding_replay import read_coding as source_read_coding
def read_coding(selector,**kw):
 args=dict(id_status=0,vin_status=0,variant_status=0,final_status=0);args.update(kw);return source_read_coding(selector,**args)
for selector,tag,start,command in [(0x51,0x61,0x16,'21b1'),(0x50,0x70,0x17,'300101')]:
 host=bytearray(100);host[0x14]=tag;host[start:start+42]=bytes(range(42))
 kind,data,sends=read_coding(selector,variant_host=host)
 assert kind=='coding' and data==bytes(range(42)) and sends[2].payload.hex()==command
 kind,data,sends=read_coding(selector,variant_status=1,variant_host=host);assert kind=='variant_read_error' and data is None
 host[0x14]=0;kind,data,sends=read_coding(selector,variant_host=host);assert kind=='not_coded' and sends[-1].payload.hex()=='1a96'
from tcm_dataset_replay import replay,Reply,Stage
ok=lambda marker,start,n:Reply(0,bytes([marker])+bytes([0x90])*(start-1)+bytes(range(1,n+1)))
for selector in [0x50,0x51]:
 r=replay(selector,[Reply(1,b''),ok(0x5A,2,4),ok(0x5A,2,4),ok(0x5A,2,4)]);assert r.mfg is None and r.program and r.dataset and r.cvn and r.shared_error==0x14
 r=replay(selector,[ok(0x61,1,49),Reply(0,b'\0'),Reply(1,b'')]);sent=[x.payload.hex() for x in r.events if isinstance(x,Stage)];assert len(sent)==3 and sent[-1]=='1a97' and r.shared_error==3 and r.dataset is None
 try:replay(selector,[Reply(0,b'\x61')]);raise AssertionError('accepted truncated staged data')
 except ValueError:pass
from sla_system_replay import System,BACK,YES,NO,POLL,LAMP_YES,LAMP_NO
assert System('lamp').iteration(poll_status=0,key=YES)[1]==(POLL,LAMP_YES)
assert System('lamp').iteration(poll_status=0,key=NO)[1]==(POLL,LAMP_NO)
assert System('lamp').iteration(poll_status=0,key=BACK)[1]==(POLL,) # runner improves this with Off if enabled
from sla_module2_display import display,WORDS
unknown=display(0xFFFF,0x10,0);assert unknown.result=='unknown'
identifier=(WORDS[0]>>4)&0xFFFF
assert display(identifier,0x10,0).result=='suppressed'
assert display(identifier,0x02,1).result=='suppressed'
assert display(identifier,0x12,1).result!='suppressed'
# The later cold-entry trace is kept alongside the pinned reference.
assert 'scratch_replay' in (ref/'buzzer_cold_replay.py').read_text()
assert next(g for g in catalog if g['id']==9)['enabled']
assert (R/'docs/p4-runnable-tests/codex-buzzer.patch').is_file()
print(f'Pinned manifest, 20 original source-reference IDs, all {rows} generic paths/{slots} slots, TCM branch/error/partial rules, SLA masks/unknown codes and buzzer recovery reference PASS')
