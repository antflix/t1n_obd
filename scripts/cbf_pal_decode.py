# SPDX-License-Identifier: MIT
# Based on CaesarSuite v2, Copyright (c) 2020 JinGen Lim.
# Permission notice: docs/cbf_analysis_licenses.md
"""Static PAL bytecode decoder grounded in CaesarSuite v2 instruction handlers.

Reads bytes and traces static branches only. Never executes PAL instructions,
host calls, diagnostic jobs, or vehicle commands. Stops at unsupported encodings.
"""
from pathlib import Path
import base64, collections, hashlib, json, re

def clean(source):
    return re.sub(r'//[^\n]*', '', re.sub(r'/\*.*?\*/', '', source, flags=re.S))

def load_source_models(directory):
    sources = {p.stem.removeprefix('pal-'): clean(p.read_text(encoding='utf-8-sig')) for p in Path(directory).rglob('*.cs')}
    methods = {}
    for cls, source in sources.items():
        matches = list(re.finditer(r'public static \w+ (\w+)\([^)]*\)\s*\{', source))
        for i, m in enumerate(matches):
            methods[cls + '.' + m[1]] = source[m.end():matches[i+1].start() if i+1<len(matches) else len(source)]
    opcode_handlers = {}
    pending = []
    for token in re.finditer(r'case\s+(0x[\da-fA-F]+|\d+)\s*:|Instructions\.(\w+\.\w+)\(ih\)', sources['Interpreter']):
        if token[1]:
            pending.append(int(token[1], 0))
        else:
            for op in pending: opcode_handlers[op] = token[2]
            pending = []
    source_hashes={str(p.relative_to(directory)):hashlib.sha256(p.read_bytes()).hexdigest()
                   for p in Path(directory).rglob('*.cs')}
    return {'opcodes': opcode_handlers, 'methods': methods, 'source_hashes': source_hashes}

class Unsupported(ValueError): pass

def decode_script(script, models):
    opcode_handlers = models['opcodes']
    methods = models['methods']
    blob = base64.b64decode(script['script_base64'])
    functions = {f['ordinal']: f for f in script['functions']}
    def u(p, size=1):
        if p < 0 or p+size > len(blob): raise Unsupported('read outside script')
        return int.from_bytes(blob[p:p+size], 'little')
    def extended(p):
        op = u(p); p += 1
        if op in (0xfd,0xfe,0xff):
            op = {0xfd:0x300,0xfe:0x200,0xff:0x100}[op] + u(p); p += 1
        return op, p
    def literal(p):
        if not 0 <= p < len(blob): return None
        end = blob.find(b'\0',p,min(p+256,len(blob)))
        if end < 0: return None
        b = blob[p:end]
        return b.decode('latin1') if b and all(v>=32 or v in (9,10,13) for v in b) else None
    globals_metadata=[]
    if blob.startswith(b'PAL\0'):
        # DSCContext.CreateGlobalVars / GVFillInitializedData. This interprets
        # declaration/initialization records, not script execution.
        allocation=u(0x1e,2);table=u(0x22,4);count=u(0x26,2)
        pos=u(0x2e,4);remaining=u(0x32,2);initial=bytearray(allocation)
        while remaining:
            dest=u(pos,2);size=u(pos+2);pos+=3
            if size+3>remaining or dest+size>allocation or pos+size>len(blob):
                raise Unsupported('invalid global initialization range')
            initial[dest:dest+size]=blob[pos:pos+size];pos+=size;remaining-=size+3
        widths={1:1,2:2,3:4,4:1,5:2,6:4,7:4}
        for index in range(count):
            pos=table+index*12;name=u(pos,4);basic=u(pos+4,2);derived=u(pos+6,2)
            elements=u(pos+8,2);offset=u(pos+10,2)
            width=4 if derived==3 else widths[basic]
            size=width*(elements if derived==2 else 1)
            if offset+size>allocation:raise Unsupported('global declaration exceeds allocation')
            globals_metadata.append({'index':index,'name':literal(name),'basic_type':basic,
                                     'derived_type':derived,'elements':elements,'offset':offset,
                                     'size':size,'initial_hex':initial[offset:offset+size].hex(' '),
                                     'initialization_basis':'CaesarSuite zero-fill plus encoded initialization chunks'})
    def one(start):
        op, p = extended(start); handler = opcode_handlers.get(op)
        if handler is None: raise Unsupported(f'unknown opcode 0x{op:x}')
        width = 0; operands = {}; targets = []; stop = False
        if handler == 'Push.PushImmediate':
            width = {0x41:1,0x42:2,0x43:4}[op]
        elif handler in ('Push.PushStackAbsolute','Push.PushFunctionParameter','Store.LoadPointerValue','Store.LoadPointerValueNegative'):
            width = 1
        elif handler == 'Push.PushValuePointedByStackBase':
            width = 1 if op in (7,8,9,0x333,0x334) else 2
        elif handler == 'Push.PushFromGlobalVarScalar':
            width = 1 if op in (0x19,0x1a,0x1b,0x345,0x346) else 2
        elif handler == 'Push.PushFromGlobalVarVector': width = 2
        elif handler == 'Push.PushFromGlobalVarDereference':
            width = 1 if op in (0x22,0x23,0x24,0x34e,0x34f) else 2
        elif handler == 'Push.PushScriptOffset':
            width = 2; target = p+u(p,2)
            operands.update(script_offset=target, text=literal(target))
        elif handler == 'Load.LoadA':
            mode, p = extended(p); operands['address_mode'] = hex(mode)
            if op == 0x83:
                if mode == 0x1f: width = 2
                elif mode in (1,2,3,7,0xd,0x16,0x17,0x18,0x19,0x1a,0x1b,0x22,0x332,0x338,0x344,0x345,0x346,0x34d): width = 1
                else: raise Unsupported(f'unsupported LoadMode1 0x{mode:x}')
            elif mode in (0x25,0x26,0x27,0x10c,0x350,0x351,0x352): width = 2
            elif mode in (0xd,0xe,0xf,0x104,0x338,0x339,0x33a,0x16,0x17,0x18,0x107,0x341,0x342,0x343,0x22,0x23,0x24,0x10b,0x34d,0x34e,0x34f): width = 1
            else: raise Unsupported(f'unsupported LoadMode2 0x{mode:x}')
        elif handler == 'Store.TwoStageStore':
            while u(p)==0: p += 1
            mode, p = extended(p); operands['destination_mode'] = hex(mode)
            if mode in (0x3d,0x3e,0x3f): width = 0
            elif mode in (0xa,0xb,0xc,0x10,0x11,0x12,0x1c,0x1d,0x1e,0x109,0x347,0x348,0x349,0x1f,0x20,0x21): width = 2
            elif mode in (1,2,3,0x100,0x32c,0x32d,0x32e,7,8,9,0xd,0xe,0xf,0x16,0x17,0x18,0x19,0x1a,0x1b,0x108,0x344,0x345,0x346,0x22,0x23,0x24): width = 1
            else: raise Unsupported(f'unsupported store destination 0x{mode:x}')
        elif handler == 'ControlFlow.UnconditionalJump':
            width = 1 if op in (0xa4,0xa6) else 2
            delta = u(p,width)
            if width==2 and delta&0x8000: delta-=0x10000
            if op in (0xa6,0xa7): delta=-delta
            targets=[p+delta];stop=True
        elif handler == 'ControlFlow.ConditionalJump':
            width = 1 if op%2==0 else 2;targets=[p+u(p,width)]
        elif handler == 'ControlFlow.Call':
            if op in (0xb6,0xb8):
                width=1;idx=u(p);f=functions.get(idx)
                if f is None: raise Unsupported(f'unknown function ordinal {idx}')
                operands.update(function_ordinal=idx,function_name=f['name'])
        elif handler in ('ControlFlow.Return','ControlFlow.SetEndOfFunctionAndReturn'):
            stop=True
        elif handler == 'ControlFlow.SwitchJump':
            # Dispatch in ControlFlow.SwitchJump selects byte/word variants.
            size=1 if op==0xb1 else 2
            table=p+u(p,size);count=u(p+size,size);width=2*size
            if size==1:
                if count%2: raise Unsupported('odd byte-switch table length')
                count//=2
            cases=[{'value':u(table+i*size*2,size),'target':p+u(table+i*size*2+size,size)} for i in range(count)]
            default=p+u(table+count*size*2,size)
            operands.update(cases=cases,default_target=default,table_offset=table)
            targets=[v['target'] for v in cases]+[default];stop=True
        else:
            method = methods.get(handler)
            if method is None or re.search(r'ih\.Script\.(?:Read|Peek|Seek)',method):
                raise Unsupported(f'unhandled operand layout for {handler}')
        if width:
            operands['encoded_value']=u(p,width);operands['encoded_width']=width
        end=p+width;u(end-1)
        return {'offset':start,'file_address':script['address']+start,'opcode':hex(op),
                'handler':handler,'operands':operands,'bytes_hex':blob[start:end].hex(' '),
                'end_offset':end,'branch_targets':targets,'terminates_block':stop}
    work=collections.deque(f['entry_offset']+2 for f in functions.values())
    decoded={};errors={}
    while work:
        pc=work.popleft()
        while pc not in decoded and pc not in errors:
            try: ins=one(pc)
            except (Unsupported,KeyError) as e:
                errors[pc]={'offset':pc,'reason':str(e),'next_bytes_hex':blob[pc:pc+12].hex(' ')};break
            decoded[pc]=ins
            work.extend(ins['branch_targets'])
            if ins['terminates_block']:break
            pc=ins['end_offset']
    occupied={}
    for p,ins in decoded.items():
        for q in range(p,ins['end_offset']):
            if q in occupied and occupied[q]!=p:raise AssertionError(('instruction overlap',p,q,occupied[q]))
            occupied[q]=p
        for target in ins['branch_targets']:
            if target not in decoded and target not in errors:raise AssertionError(('unvisited branch',target))
    for f in functions.values():
        work=[f['entry_offset']+2];seen=set()
        while work:
            pc=work.pop()
            if pc in seen or pc not in decoded:continue
            seen.add(pc);ins=decoded[pc];work.extend(ins['branch_targets'])
            if not ins['terminates_block']:work.append(ins['end_offset'])
        f['decoded_instruction_offsets']=sorted(seen)
        f['required_stack_bytes']=u(f['entry_offset'],2)
    return {'format':'Caesar PAL bytecode','source':'https://github.com/jglim/CaesarSuite/tree/v2/Caesar/Interpreter',
            'source_hashes':models.get('source_hashes',{}),
            'globals':globals_metadata,
            'status':'static instruction decoding; not execution or full high-level reconstruction',
            'instruction_count':len(decoded),'decoded_instruction_bytes':len(occupied),
            'unsupported_sites':list(errors.values()),'instructions':sorted(decoded.values(),key=lambda i:i['offset']),
            'functions':list(functions.values()),
            'handler_counts':dict(collections.Counter(i['handler'] for i in decoded.values()))}

if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, required=True)
    parser.add_argument('--sources', type=Path, required=True, help='CaesarSuite v2 Interpreter source directory')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    models = load_source_models(args.sources)
    reference = json.loads(args.reference.read_text())
    result = [decode_script(script, models) for script in reference['scripts']]
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n')
    for decoded in result:
        print(json.dumps({k:v for k,v in decoded.items() if k not in ('instructions','functions')}, indent=2))
