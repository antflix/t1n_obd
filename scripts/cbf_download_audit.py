"""Offline candidate control-flow inventory; never chooses an ECU command.

Download envelope/entry/CPU/load address remain unverified. Scanning several
entry offsets exposes ambiguity rather than declaring one of them correct.
Requires private reference JSON and the BSD-3-Clause MAME opcode source.
"""
import argparse
import hashlib
import json
from pathlib import Path
from cbf_actuator_decode import decode, load_opcodes


def audit(reference, ops, entries=range(2,17)):
    entries=list(entries);downloads=[]
    for service in reference['services']:
        if service.get('type_label')!='DOWNLOAD':continue
        data=bytes.fromhex(service['request_hex']);candidates=[];rejected=[]
        for entry in entries:
            try:
                instructions=decode(data,ops,entry=entry,reachable=True,allow_external=True)
            except (ValueError,AssertionError,IndexError) as error:
                rejected.append({'entry_request_offset':entry,'reason':str(error)})
                continue
            covered={p for i in instructions for p in range(i['offset'],i['end_offset'])}
            dependencies=[{'instruction_request_offset':i['offset'],'kind':i['mnemonic'],
                           'relative_target':i['branch_target'],
                           'runtime_address':None} for i in instructions if i['target_scope']=='external']
            absolute_operands=sorted({operand for i in instructions if i['operand_mode'].startswith('indexed_')
                                      for operand in i['operands'] if operand.startswith('0x')})
            candidates.append({'entry_request_offset':entry,'decoded_bytes':len(covered),
                               'unclassified_byte_offsets':[p for p in range(len(data)) if p not in covered],
                               'external_dependencies':dependencies,'absolute_memory_operands':absolute_operands,
                               'instructions':instructions})
        downloads.append({'service_index':service['index'],'qualifier':service['qualifier'],
                          'description':service.get('description'),'request_bytes':len(data),
                          'request_sha256':hashlib.sha256(data).hexdigest(),
                          'candidates':candidates,'rejected_entries':rejected})
    return {'status':'candidate control-flow inventory; entry points, CPU and runtime ABI unverified',
            'entry_scan_offsets':list(entries),'downloads':downloads,
            'limitations':['A valid instruction graph does not prove a correct entry point or CPU.',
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
        print(item['qualifier']+': '+str(len(item['candidates']))+' candidate entries')
