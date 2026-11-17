"""Offline ABS download sequencer hypothesis; never executes ECU commands.

Request offset 5 appears to begin a byte-offset continuation table relative to
the payload at request offset 2. The first entry bounds the table/code region.
Offset 4 appears to identify an auxiliary entry, possibly finalization/cleanup.
This is cross-file-consistent static evidence, not a verified ECU caller ABI.
"""
import argparse
import hashlib
import json
from pathlib import Path
from cbf_actuator_decode import decode, load_opcodes


def sequence_header(data):
    if len(data)<7 or data[:2]!=b'\x3b\0':raise ValueError('unsupported download envelope')
    base=2;table=5;first=base+data[table]
    if not table<first<len(data):raise ValueError('initial entry outside payload')
    entries=[];sentinel=None
    for p in range(table,first):
        if data[p]==0:
            sentinel=p;break
        entry=base+data[p]
        if not first<=entry<len(data):raise ValueError('continuation entry outside code region')
        entries.append({'table_request_offset':p,'encoded_offset':data[p],'entry_request_offset':entry})
    auxiliary=base+data[4] if data[4] else None
    if auxiliary is not None and not first<=auxiliary<len(data):raise ValueError('auxiliary entry outside code region')
    end=sentinel+1 if sentinel is not None else first
    return {'payload_request_offset':base,'initial_response_size_byte':data[2],
            'unknown_control_byte':data[3],'auxiliary_entry_request_offset':auxiliary,
            'auxiliary_role':'candidate finalization/cleanup entry; caller lifecycle unverified',
            'entries':entries,'table_end_request_offset':end,'zero_sentinel_request_offset':sentinel,
            'initial_entry_request_offset':first,
            'unresolved_prefix_offsets':list(range(end,first))}


def audit(reference, ops):
    downloads=[]
    for service in reference['services']:
        if service.get('type_label')!='DOWNLOAD':continue
        data=bytes.fromhex(service['request_hex']);header=sequence_header(data)
        entries={e['entry_request_offset'] for e in header['entries']}
        if header['auxiliary_entry_request_offset'] is not None:entries.add(header['auxiliary_entry_request_offset'])
        merged={};paths=[]
        for entry in sorted(entries):
            instructions=decode(data,ops,entry=entry,reachable=True,allow_external=True)
            paths.append({'entry_request_offset':entry,'instruction_offsets':[i['offset'] for i in instructions]})
            for ins in instructions:
                if ins['offset'] in merged and merged[ins['offset']]!=ins:raise ValueError('inconsistent entry decode')
                merged[ins['offset']]=ins
        occupied={}
        for ins in merged.values():
            for at in range(ins['offset'],ins['end_offset']):
                if at in occupied and occupied[at]!=ins['offset']:raise ValueError('entry graphs overlap operands')
                occupied[at]=ins['offset']
        dependencies=[{'instruction_request_offset':i['offset'],'kind':i['mnemonic'],
                       'relative_target':i['branch_target'],'runtime_address':None}
                      for i in merged.values() if i['target_scope']=='external']
        downloads.append({'service_index':service['index'],'qualifier':service['qualifier'],
                          'description':service.get('description'),'request_bytes':len(data),
                          'request_sha256':hashlib.sha256(data).hexdigest(),
                          'header_hypothesis':header,'entry_paths':paths,
                          'instruction_bytes':len(occupied),
                          'unclassified_byte_offsets':[p for p in range(len(data)) if p not in occupied],
                          'external_dependencies':dependencies,
                          'instructions':sorted(merged.values(),key=lambda i:i['offset'])})
    return {'status':'candidate ABS download sequencer decode; ECU caller, CPU and runtime ABI unverified',
            'method':'header-derived entry graphs; exhaustive offset guessing removed',
            'downloads':downloads,
            'limitations':['Header interpretation is a hypothesis checked for consistency across this file.',
                           'Entry consistency does not independently identify the CPU or its caller.',
                           'External targets are relative to the request offset, not known ECU addresses.',
                           'Unclassified bytes are retained; none are assumed to be padding.',
                           'Indirect control flow and unsupported instructions reject a candidate.',
                           'Neither commands nor native code are executed.']}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--reference',type=Path,required=True)
    p.add_argument('--opcodes',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    args=p.parse_args()
    result=audit(json.loads(args.reference.read_text()),load_opcodes(args.opcodes))
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    for item in result['downloads']:
        print(item['qualifier']+': '+str(len(item['instructions']))+' candidate instructions, '+str(item['instruction_bytes'])+' bytes')
