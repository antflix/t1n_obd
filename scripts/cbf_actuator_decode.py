# SPDX-License-Identifier: BSD-3-Clause
# Opcode layout adaptation: Copyright Olivier Galibert (MAME).
# Permission notice: docs/cbf_analysis_licenses.md
"""Candidate static MCS-96 decode of the CBF's ECU-side actuator routine.

Opcode/address-mode reference: MAME mcs96ops.lst and mcs96d.cpp (BSD-3-Clause,
Olivier Galibert). No ECU CPU identification or runtime execution is claimed.
This file contains no hardware I/O or diagnostic sender.
"""
from pathlib import Path
import json,re

def decode(data,ops,*,entry=0,reachable=False,allow_external=False):
    """Decode a supplied candidate region; offsets are relative, not ECU addresses.

    In reachable mode, retain data after returns as undecoded and follow both
    sides of conditional branches. An external target is a dependency, never
    evidence of its actual runtime address (the load address is unknown).
    """
    result=[];pc=entry;pending=[];occupied={};starts=set()
    def r(n,width='b'):
        return ('R' + ('%02X'%n) + (':16' if width in ('w','e') else ':8')) if n else '0'
    while True:
        if reachable and not 0<=pc<len(data):raise ValueError('fallthrough outside candidate region')
        if reachable and pc in starts:
            if not pending:break
            pc=pending.pop();continue
        if not reachable and pc>=len(data):break
        if pc in occupied:raise ValueError('branch into an instruction operand')
        op=data[pc]
        if op not in ops:raise ValueError(f'unsupported opcode {op:02x} at {pc:04x}')
        name,mode=ops[op];n=1;args=[];target=None
        def b(i):
            if pc+i>=len(data):raise ValueError(f'truncated instruction at {pc:04x}')
            return data[pc+i]
        def w(i):return b(i)|(b(i+1)<<8)
        def s8(v):return v-256 if v&128 else v
        if mode=='none':pass
        elif mode=='nop_2':n=2;args=[hex(b(1))]
        elif mode in ('rel8','rel11','rel16'):
            if mode=='rel8':n=2;delta=s8(b(1))
            elif mode=='rel16':n=3;delta=w(1)
            else:
                n=2;delta=((op&7)<<8)|b(1)
                if delta&1024:delta-=2048
            target=(pc+n+delta)&0xffff;args=[f'0x{target:04x}']
        elif mode in ('rrel8','brrel8','wrrel8'):
            n=3;target=(pc+n+s8(b(2)))&0xffff
            args=[r(b(1),'w' if mode=='wrrel8' else 'b')]
            if mode=='brrel8':args += ['bit '+str(op&7)]
            args += [f'0x{target:04x}']
        elif mode.startswith('direct_'):
            count=int(mode.split('_')[1][0]);width=mode[-1];n=1+count
            args=[r(b(i),width if i==n-1 or width!='e' else 'b') for i in reversed(range(1,n))]
        elif mode.startswith('immed_or_reg_'):
            n=3;args=[r(b(2),mode[-1]),r(b(1)) if b(1)>=16 else '#'+hex(b(1))]
        elif mode.startswith('immed_'):
            count=int(mode.split('_')[1][0]);width=mode[-1];size=2 if width=='w' else 1;n=1+size+count-1
            args=[r(b(i),width if i==n-1 or width!='e' else 'b') for i in reversed(range(1+size,n))]+['#'+hex(w(1) if size==2 else b(1))]
        elif mode.startswith('indirect_'):
            count=int(mode.split('_')[1][0]);width=mode[-1];n=1+count
            args=[r(b(i),width if i==n-1 or width!='e' else 'b') for i in reversed(range(2,n))]+['['+r(b(1)&254,'w')+']'+('+' if b(1)&1 else '')]
        elif mode.startswith('indexed_'):
            count=int(mode.split('_')[1][0]);width=mode[-1];size=2 if b(1)&1 else 1;n=2+size+count-1
            delta=w(2) if size==2 else s8(b(2));base=b(1)&254
            addr=hex(delta&0xffff) if not base else f'{delta:+d}['+r(base,'w')+']'
            args=[r(b(i),width if i==n-1 or width!='e' else 'b') for i in reversed(range(2+size,n))]+[addr]
        else:raise ValueError('unsupported operand mode '+mode)
        assert pc+n<=len(data)
        for at in range(pc,pc+n):
            if at in occupied:raise ValueError('overlapping instructions')
            occupied[at]=pc
        starts.add(pc)
        scope=None if target is None else ('internal' if target<len(data) else 'external')
        result.append({'offset':pc,'bytes_hex':data[pc:pc+n].hex(' '),'mnemonic':name,
                       'operand_mode':mode,'operands':args,'branch_target':target,
                       'target_scope':scope,'end_offset':pc+n})
        if reachable:
            if target is not None and scope=='internal':pending.append(target)
            terminal=name in ('ret','sjmp','ljmp','br','rst','trap')
            if name=='br':raise ValueError('indirect control flow unresolved')
            if terminal:
                if not pending:break
                pc=pending.pop();continue
        pc+=n
    result.sort(key=lambda i:i['offset'])
    starts={i['offset'] for i in result}
    assert all(i['branch_target'] is None or i['branch_target'] in starts or
               (allow_external and i['target_scope']=='external') for i in result),'branch not on an instruction'
    if not reachable:assert bytes.fromhex(' '.join(i['bytes_hex'] for i in result))==data[entry:]
    return result

def load_opcodes(path):
    ops={}
    for line in Path(path).read_text().splitlines():
        m=re.match(r'^([0-9a-f]{2}(?:-[0-9a-f]{2})?)\s+(\w+)\s+(\w+)(?:\s+(196))?$',line)
        if not m:continue
        lo,*hi=m[1].split('-')
        for i in range(int(lo,16),int(hi[0] if hi else lo,16)+1):ops[i]=(m[2],m[3])
    return ops

if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, required=True)
    parser.add_argument('--opcodes', type=Path, required=True, help='MAME mcs96ops.lst')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--listing', type=Path, required=True)
    args=parser.parse_args()
    ref=json.loads(args.reference.read_text());ops=load_opcodes(args.opcodes)
    service=next(s for s in ref['services'] if s['qualifier']=='DL_RT_Stellglied_Diagnose')
    request=bytes.fromhex(service['request_hex'])
    # Initial entry inferred from the continuation-table header; still not an
    # independently verified ECU ABI. Other entry points are audited separately.
    if len(request)<6 or request[:2]!=b'\x3b\0':raise ValueError('unsupported actuator download')
    entry=2+request[5]
    if not 5<entry<len(request):raise ValueError('invalid candidate entry')
    instructions=decode(request[entry:],ops)
    result={'service':service['qualifier'],'request_prefix_hex':request[:entry].hex(' '),
            'candidate_code_request_offset':entry,'candidate_code_bytes':len(request)-entry,
            'status':'candidate MCS-96 static decode; CPU and runtime ABI unverified',
            'instructions':instructions,
            'dependencies':[{'address':'0x20A2','use':'loads a pointer to the output descriptor table'},
                            {'address':'0x20AC','use':'loads the base for a table of output register addresses'},
                            {'address':'0x20A6','use':'loads the decrement subtracted from remaining wait in R7C; timebase unresolved'}],
            'unresolved':['ECU CPU/ABI','descriptor table contents','physical output polarity',
                          'ECU continuation dispatch and auxiliary-entry lifecycle','wait/timebase semantics','reset/disconnect release behavior']}
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    lines=[result['status'],'',*(f"{i['offset']:04x}  {i['bytes_hex']:16} {i['mnemonic']:6} {', '.join(i['operands'])}" for i in instructions)]
    args.listing.write_text('\n'.join(lines)+'\n')
    print('Candidate decode:',len(instructions),'instructions,',len(request)-entry,'bytes; all bytes accounted for; all branches on instruction boundaries')
