"""Byte-addressed CBF decoding ledger. Offline; no diagnostic execution.

The denominator is the original file, never JSON size or record envelopes.
Decoded means a documented field/text/instruction encoding, not verified ECU
behavior. Unknown field values and copied payloads do not count as decoded.
"""
import argparse
import base64
import hashlib
import json
import struct
import xml.etree.ElementTree as ET
import zlib
from collections import Counter
from pathlib import Path

STATES = ('unprocessed', 'raw_unexplained', 'candidate_native', 'decoded_instruction', 'decoded_structure')


class Ledger:
    def __init__(self, data):
        self.data = data
        self.claims = []
        self.states = bytearray(len(data))

    def claim(self, start, size, state, reason):
        if start < 0 or size < 0 or start + size > len(self.data):
            raise ValueError(f'out-of-file range: {start}+{size}: {reason}')
        rank = STATES.index(state)
        if not size:return
        self.claims.append({'start':start, 'end':start+size, 'state':state, 'reason':reason})
        for at in range(start, start+size):
            # A record copied raw may subsequently have individual fields or
            # instructions decoded. Highest evidence counts; never sum claims.
            if rank > self.states[at]:self.states[at] = rank

    def number(self, at, fmt, reason, known=True):
        size = struct.calcsize('<'+fmt)
        self.claim(at, size, 'decoded_structure' if known else 'raw_unexplained', reason)
        return struct.unpack_from('<'+fmt, self.data, at)[0]

    def string(self, at, reason, expected=None):
        if at < 0 or at >= len(self.data):raise ValueError('string outside file')
        end = self.data.index(b'\0',at)
        raw = self.data[at:end]
        try:text = raw.decode('utf8')
        except UnicodeDecodeError:text = raw.decode('latin1')
        if expected is not None and text != expected:raise ValueError(f'string mismatch: {reason}')
        self.claim(at, end+1-at, 'decoded_structure', reason)
        return text

    def crc32(self, start, end, at, label, inverted=False):
        if not 0<=start<=end<=len(self.data) or not 0<=at<=len(self.data)-4:
            raise ValueError('CRC range outside file')
        calculated=zlib.crc32(self.data[start:end])^(0xffffffff if inverted else 0)
        stored=struct.unpack_from('<I',self.data,at)[0]
        if stored!=calculated:raise ValueError(label+' CRC mismatch')
        self.claim(at,4,'decoded_structure',label+'.validated_crc32')
        return {'start':start,'end':end,'stored_at':at,'value':hex(stored),'inverted':inverted}

    def report(self, regions):
        counts=Counter(self.states)
        runs=[]
        start=0
        for end in range(1,len(self.data)+1):
            if end==len(self.data) or self.states[end]!=self.states[start]:
                runs.append({'start':start,'end':end,'state':STATES[self.states[start]]})
                start=end
        summary={s:{'bytes':counts[i],'percent':round(counts[i]*100/len(self.data),4)} for i,s in enumerate(STATES)}
        interpreted=counts[3]+counts[4]
        structural=set();instructions=set();native=set()
        for claim in self.claims:
            if claim['state']=='decoded_structure':structural.update(range(claim['start'],claim['end']))
            elif claim['state']=='decoded_instruction':instructions.update(range(claim['start'],claim['end']))
            elif claim['state']=='candidate_native':native.update(range(claim['start'],claim['end']))
        if structural & instructions or structural & native or instructions & native:
            raise ValueError('structure/instruction claims overlap')
        result={'source_bytes':len(self.data),'source_sha256':hashlib.sha256(self.data).hexdigest(),
                'definition':'Decoded encoding coverage, not behavioral or hardware verification.',
                'decoded_bytes':interpreted,'decoded_percent':round(interpreted*100/len(self.data),4),
                'summary':summary,'regions':[],'ranges':runs,'claims':self.claims,
                'limitations':['The archive/base64 copy earns no coverage credit.',
                               'Unknown numerical values and opaque payloads remain raw/unexplained.',
                               'Candidate native instructions are excluded from decoded totals.',
                               'Record envelopes and zero-filled gaps earn no coverage credit.',
                               'A decoded field/instruction encoding does not establish a safe ECU command.']}
        cursor=0
        for region in regions:
            at,size=region['offset'],region['length']
            if at!=cursor or size<0 or at+size>len(self.data):raise ValueError('invalid region partition')
            cursor=at+size; c=Counter(self.states[at:cursor])
            result['regions'].append({**region,'counts':{s:c[i] for i,s in enumerate(STATES)}})
        if cursor!=len(self.data):raise ValueError('regions do not cover source')
        assert sum(v['bytes'] for v in summary.values())==len(self.data)
        assert sum(r['end']-r['start'] for r in runs)==len(self.data)
        return result


class Fields:
    """Account only for present bitflag fields; absent defaults use no bytes."""
    def __init__(self, ledger, base, mask_fmt='I', extra_fmt=None, label='record'):
        self.l=ledger; self.base=base; self.label=label; self.pos=base
        self.flags=self.fixed('presence_mask',mask_fmt)
        self.extra=self.fixed('extra_presence_mask',extra_fmt) if extra_fmt else None
        self.values={}; self.resolved={}

    def fixed(self, name, fmt):
        v=self.l.number(self.pos,fmt,self.label+'.'+name,not name.startswith('?'))
        self.pos+=struct.calcsize('<'+fmt)
        return v

    def get(self, name, fmt='i', default=0):
        present=self.flags&1; self.flags>>=1
        value=self.fixed(name,'i' if fmt=='str' else fmt) if present else default
        self.values[name.lstrip('?')]=value
        if present and fmt=='str':
            value=self.l.string(self.base+value,self.label+'.'+name+'.text')
        elif not present and fmt=='str':value=''
        self.resolved[name.lstrip('?')]=value
        return value

    def validate(self, expected):
        """Cross-check matching names against the existing independent export."""
        for name,value in self.resolved.items():
            other=expected
            for key in name.split('.'):
                if not isinstance(other,dict) or key not in other:break
                other=other[key]
            else:
                if isinstance(other,(int,float,str)) and other!=value:
                    raise ValueError(f'reference field mismatch: {self.label}.{name}')

    def many(self, names, fmt='i'):
        return [self.get(name,fmt) for name in names.split()]

    def pool(self, name, count_fmt='i'):
        return {'count':self.get(name+'.count',count_fmt),'offset':self.get(name+'.offset')}


def decode_coverage(data, ref):
    if hashlib.sha256(data).hexdigest()!=ref['metadata']['source_sha256']:raise ValueError('source SHA mismatch')
    if base64.b64decode(ref['original_file_base64'],validate=True)!=data:raise ValueError('archive mismatch')
    l=Ledger(data);xml_records=[];argument_records=[]
    def num(at,fmt,label,known=True):return l.number(at,fmt,label,known)
    def f(at,label,mask='I',extra=None):return Fields(l,at,mask,extra,label)
    def pointers(at,count,label):
        return [at+num(at+4*i,'i',label+f'[{i}].offset') for i in range(count)]
    def ints(at,count,label):
        return [num(at+4*i,'i',label+f'[{i}]') for i in range(count)]
    def dump(at,size,label):l.claim(at,size,'raw_unexplained',label)
    def comm(at):
        c=f(at,'communication','H');c.many('parameter_index interface_index subinterface_index ?unknown5','h')
        c.get('?unknown_ctf');c.get('?phrase','h');size=c.get('dump_size');off=c.get('dump_offset')
        # Encoded bytes preserved as a number, but meaning depends on CP type.
        dump(at+off,size,'communication.value_bytes')
    def comms(base,pool):
        for at in pointers(base+pool['offset'],pool['count'],'communication_table'):comm(at)
    def xml_record(cursor,name):
        text=cursor.get(name,'str')
        if not isinstance(text,str) or not text:return
        root=ET.fromstring(text)
        if root.tag!='SelectionConfiguration':raise ValueError('unrecognized selection XML')
        at=cursor.base+cursor.values[name]
        xml_records.append({'start':at,'end':at+len(text.encode('utf8'))+1,
                            'sha256':hashlib.sha256(text.encode('utf8')).hexdigest(),
                            'root_tag':root.tag,'element_count':sum(1 for _ in root.iter()),
                            'selected_variants':[n.text for n in root.iter('VariantName')],
                            'purpose':'diagnostic definition build/selection metadata; no actuator job identified'})

    # Text preamble is an actual parsed string, not a credit for the whole stub.
    l.string(0,'translator_text_preamble')
    size=num(0x410,'i','CFF.header_size'); h=f(0x414,'CFF','H')
    h.many('caesar_version gpd_version ecu_count ecu_offset ctf_offset string_pool_size dsc_offset dsc_count dsc_entry_size')
    h.get('cbf_version','str');h.get('gpd_version','str');xml_record(h,'selection_xml')
    h.validate(ref['header'])
    string_base=0x414+size; data_base=string_base+ref['header']['string_pool_size']
    ctf=ref['language_metadata'];c=f(ctf['address'],'CTF','H')
    c.get('?unknown1');c.get('qualifier','str');c.get('?unknown3','h');c.get('?unknown4')
    count=c.get('language_count');off=c.get('language_offset');c.get('?unknown7','str');xml_record(c,'selection_xml')
    c.validate(ctf)
    language_addresses=pointers(ctf['address']+off,count,'language_table')
    for at,language in zip(language_addresses,ctf['languages']):
        c=f(at,'language','H');c.get('qualifier','str');c.get('index','h')
        c.many('pool_size pool_offset string_count')
        c.validate(language)
        if language['pool_offset']:
            # Existing upstream string loaders ignore this pool offset. Its
            # slot/null semantics have not been resolved; do not count zeros
            # as decoded merely because they occupy a declared language pool.
            dump(string_base+language['pool_offset'],language['pool_size'],
                 'secondary_language_pool.retained_without_resolved_slot_semantics')
    # Match the existing reference's ORIGINAL language only. Other language
    # bytes stay unprocessed until their interpretation is established.
    for i,expected in enumerate(ref['strings']):
        at=string_base+num(string_base+4*i,'i',f'string[{i}].offset')
        l.string(at,f'string[{i}].text',expected)
    eb=ref['ecu']['address'];pointers(0x414+ref['header']['ecu_offset'],ref['header']['ecu_count'],'ECU_table')
    c=f(eb,'ECU','I','H');c.fixed('?unresolved_header_word','i')
    c.get('qualifier','str');c.many('name_ctf description_ctf');c.get('xml','str')
    c.many('iface_count iface_offset subiface_count subiface_offset');c.get('class','str')
    c.get('?unknown7','str');c.get('?unknown8','str')
    c.many('?unknown9 ?unknown10 ?unknown11','h');c.get('?unknown12');c.get('?unknown13','h');c.get('?unknown14')
    for name in ('variants','services','dtcs'):
        c.many(f'{name}.offset {name}.count {name}.entry_size {name}.size')
    c.many('env.offset env.count env.entry_size');c.flags=c.extra;c.get('env.size')
    for name in ('vc_domain','presentations','internal_presentations','unknown'):
        c.many(' '.join(('?' if name=='unknown' else '')+name+'.'+v for v in ('offset','count','entry_size','size')))
    c.validate(ref['ecu'])
    pointers(eb+ref['ecu']['iface_offset'],ref['ecu']['iface_count'],'interface_table')
    pointers(eb+ref['ecu']['subiface_offset'],ref['ecu']['subiface_count'],'interface_subtype_table')
    for obj in ref['interfaces']:
        c=f(obj['address'],'interface');c.get('qualifier','str');c.many('name_ctf description_ctf');c.get('version_string','str')
        c.many('version parameter_count parameter_offset');c.get('?unknown6','h')
        c.validate(obj)
        for at in pointers(obj['address']+obj['parameter_offset'],obj['parameter_count'],'CP_names'):
            l.string(at,'CP_name')
    for obj in ref['interface_subtypes']:
        c=f(obj['address'],'interface_subtype');c.get('qualifier','str');c.many('name_ctf description_ctf')
        c.many('?unknown3 ?unknown4','h');c.many('?unknown5 ?unknown6 ?unknown7');c.many('?unknown8 ?unknown9 ?unknown10','b')
        c.validate(obj)

    for name,pool in ref['pools'].items():
        for i,obj in enumerate(ref['record_inventory'][name]):
            at=pool['offset']+i*pool['entry_size']
            assert pool['offset']+num(at,'i',name+'.record_offset')==obj['address']
            assert num(at+4,'i',name+'.record_length')==obj['length']
            dump(at+8,pool['entry_size']-8,name+'.extra_table_bytes')

    def preparation(at):
        c=f(at,'preparation');c.get('qualifier','str');c.get('name_ctf')
        c.many('?unknown1 ?unknown2','b');c.many('alternative_width ?itt_offset info_pool_idx pres_pool_idx ?field1e')
        c.get('system_param','h',-1);c.get('?dump_mode','h');size=c.get('dump_size');off=c.get('dump_offset',default=None)
        if off is not None:dump(at+off,size,'preparation.constant_or_dump')
    def preps(at,count):
        for i in range(count):
            p=at+i*10;target=at+num(p,'i','preparation_pointer')
            num(p+4,'i','preparation.bit_position');num(p+8,'H','preparation.implementation_type');preparation(target)
    def script_refs(base,pool):
        for at in pointers(base+pool['offset'],pool['count'],'script_reference_table'):
            c=f(at,'script_reference','H');c.many('?unknown1 ?unknown2','B');c.get('script_index');c.get('qualifier','str')
    for obj in ref['services']+ref['environments']:
        at=obj['address'];c=f(at,'service','I','I');qualifier=c.get('qualifier','str')
        assert qualifier==obj['qualifier']
        c.many('name_ctf description_ctf');c.many('type executable client_access security_access','H')
        pools={name:c.pool(name) for name in ('comm','?q','?r')};c.get('input_ref','str')
        pools.update({name:c.pool(name) for name in ('input_preps','argument_indices')})
        request=c.pool('request','h');out=c.pool('outputs');c.get('?field50','H')
        for name in ('negative_response','?unknown3','?unknown4'):c.get(name,'str')
        c.pool('?p');code=c.pool('service_code');c.pool('?s','h');c.flags=c.extra
        for name in ('?x','?y','?z'):c.pool(name)
        c.validate(obj)
        payload=data[at+request['offset']:at+request['offset']+request['count']]
        assert payload==bytes.fromhex(obj['request_hex'])
        dump(at+request['offset'],request['count'],qualifier+'.request_payload')
        args=pools['argument_indices']
        indices=ints(at+args['offset'],args['count'],qualifier+'.argument_preparation_indices')
        expected=[i for i,p in enumerate(obj['request_parameters'])
                  if not p.get('kind','').startswith('const') and p.get('system_param')==-1]
        if indices!=expected:raise ValueError('argument index relationship failed: '+qualifier)
        if indices:argument_records.append({'service_index':obj['index'],'indices':indices,
                                            'start':at+args['offset'],'end':at+args['offset']+4*len(indices)})
        preps(at+pools['input_preps']['offset'],pools['input_preps']['count'])
        ob=at+out['offset']
        for i in range(out['count']):
            count=num(ob+i*8,'i','response_group.count');off=num(ob+i*8+4,'i','response_group.offset');preps(ob+off,count)
        comms(at,pools['comm']);script_refs(at,code)

    for obj in ref['dtcs']:
        c=f(obj['address'],'DTC','H');c.get('qualifier','str');c.many('description_ctf reference_ctf')
        c.validate(obj)
    for obj in ref['presentations']+ref['internal_presentations']:
        at=obj['address'];c=f(at,'presentation','I','H');c.get('qualifier','str');c.get('description_ctf')
        scaleoff=c.get('scale_table_offset',default=-1);count=c.get('scale_count')
        enumoff=c.get('enum_offset');enumcount=c.get('enum_count')
        c.many('?unknown7 ?unknown8 ?unknown9 ?unknowna ?unknownb ?unknownc');c.many('?unknownd ?unknowne ?unknownf','h')
        c.get('unit_ctf');c.many('?unknown11 ?unknown12 ?unknown13 ?unknown14 ?unknown15')
        c.get('description2_ctf');c.many('?unknown17 ?unknown18 ?unknown19 type_length')
        c.many('?unknown1b type ?unknown1d enumtype ?unknown1f','b');c.get('?unknown20')
        c.flags=c.extra;c.get('type_length_bytes');c.get('?unknown22');c.get('?unknown23','h');c.many('?unknown24 ?unknown25 ?unknown26')
        c.validate(obj)
        assert enumoff==obj['unk5'] and enumcount==obj['unk6']
        for p in pointers(at+scaleoff,count,'scale_table'):
            sc=f(p,'scale','H');sc.many('enum_lower enum_upper prep_lower prep_upper');sc.many('multiply offset','f')
            sc.many('si_count si_offset us_count us_offset description_ctf')
        for i in range(enumcount):
            num(at+enumoff+i*8,'i','enum.value');num(at+enumoff+i*8+4,'i','enum.label_ctf')

    for obj in ref['variants']:
        at=obj['address'];c=f(at,'variant','I','I');c.get('qualifier','str');c.many('name_ctf description_ctf')
        c.get('?unknown1','str');c.get('?unknown2','str');c.get('?unknown3')
        pools={name:c.pool(name) for name in ('matching','?subsection','comm','service_code','services','dtcs','env','xref','vc_domain')}
        c.validate(obj)
        for name in ('services','env','xref','vc_domain'):ints(at+pools[name]['offset'],pools[name]['count'],name+'_indices')
        for i in range(pools['dtcs']['count']):
            p=at+pools['dtcs']['offset']+i*12
            for j,name in enumerate(('DTC_index','xref_start','xref_count')):num(p+j*4,'i','variant.'+name)
        comms(at,pools['comm']);script_refs(at,pools['service_code'])
        for p in pointers(at+pools['matching']['offset'],pools['matching']['count'],'matching_table'):
            c=f(p,'matching');size=c.get('?buffer_size');off=c.get('?buffer_offset');dump(p+off,size,'matching.unknown_buffer')
            c.many('?unknown3 ?unknown4 ?unknown5');c.get('vendor_name','str')
            c.many('kwp_vendor_id ?unknown8 ?unknown9 ?unknown10','h');c.many('?unknown11 ?unknown12 ?unknown13 ?unknown14 ?unknown15','B')
            c.get('ecu_id','I');c.many('?unknown17 ?unknown18 ?unknown19 ?unknown20','B');c.get('?unknown21','str')
            c.many('?unknown22 ?unknown23 uds_vendor_id pattern_type')

    # Coding and PAL coverage are attached by the helpers below.
    coding_coverage(l,ref,pointers)
    integrity=pal_coverage(l,ref,data_base)
    integrity['file']=l.crc32(0,len(data)-4,len(data)-4,'CFF',inverted=True)
    result=l.report(ref['source_regions'])
    result['integrity']=integrity
    result['newly_resolved']={'selection_xml':xml_records,'argument_preparation_indices':argument_records,
                            'argument_relationship_checked_services':len(ref['services'])+len(ref['environments'])}
    return result


def coding_coverage(l,ref,pointers):
    def fragment(table,index):
        p=table+index*10;at=table+l.number(p,'i','coding_fragment.offset')
        l.number(p+4,'i','coding_fragment.bit_position');l.number(p+8,'H','coding_fragment.mode')
        c=Fields(l,at,label='coding_fragment');c.many('name_ctf description_ctf')
        c.many('read_access write_access','B');c.get('byte_order','H')
        c.many('raw_bit_length ?itt_offset info_pool_index ?meaning_b ?meaning_c');c.get('?ccf_handle','h')
        size=c.get('dump_size');off=c.get('dump_offset',default=None)
        if off is not None:l.claim(at+off,size,'raw_unexplained','coding_fragment.dump')
        count=c.get('subfragment_count');off=c.get('subfragment_offset');c.get('qualifier','str')
        for p in pointers(at+off,count,'subfragment_table'):
            s=Fields(l,p,'H',label='subfragment');s.get('name_ctf');o=s.get('dump_offset',default=None)
            if o is not None:l.claim(p+o,size,'raw_unexplained','subfragment.dump')
            s.get('description_ctf');s.get('qualifier','str');s.get('?unknown3');s.get('?unknown4','h');s.get('supplement_key','str')
    for obj in ref['coding_domains']:
        at=obj['address'];c=Fields(l,at,'H',label='coding_domain')
        c.get('qualifier','str');c.many('name_ctf description_ctf');c.get('read_service','str');c.get('write_service','str')
        count=c.get('fragment_count');off=c.get('fragment_offset');c.get('dump_size')
        defaults=c.get('default_count');doff=c.get('default_offset');c.get('?unknown1','h')
        for i in range(count):fragment(at+off,i)
        for p in pointers(at+doff,defaults,'coding_defaults'):
            s=Fields(l,p,'H',label='coding_default');s.get('name_ctf');o=s.get('dump_offset');size=s.get('dump_size')
            s.get('type_ctf');s.get('?unknown_string1','str');s.get('?unknown2');s.get('?unknown3','h');s.get('?unknown_string2','str')
            l.claim(p+o,size,'raw_unexplained','coding_default.dump')


def pal_coverage(l,ref,data_base):
    table=data_base+ref['header']['dsc_offset'];checks=[]
    for index,script in enumerate(ref['scripts']):
        at=script['address'];size=script['length'];p=table+index*ref['header']['dsc_entry_size']
        assert table+l.number(p,'i','DSC.script_offset')==at
        assert l.number(p+4,'i','DSC.script_size')==size
        l.claim(at,size,'raw_unexplained','PAL.body_copied_not_interpreted')
        l.claim(at,4,'decoded_structure','PAL.magic')
        for off,fmt,name in ((4,'I','?version'),(8,'i','?size_or_end_marker'),(12,'i','?debug'),(16,'i','function_table_offset'),
                (20,'h','function_count'),(22,'i','?function_hash_offset'),(26,'h','?function_hash_count'),(28,'h','?unknown1c'),
                (30,'h','global_allocation'),(32,'h','?unknown20'),(34,'i','global_table_offset'),(38,'h','global_count'),
                (40,'i','?unknown28'),(44,'h','?unknown2c'),(46,'i','global_init_offset'),(50,'h','global_init_size')):
            l.number(at+off,fmt,'PAL.'+name,not name.startswith('?'))
        # Source header +8 is 10565, one below the actual CRC offset 10566.
        # Keep its meaning unresolved; derive CRC position from record length.
        crc_offset=size-4
        checks.append(l.crc32(at,at+crc_offset,at+crc_offset,'PAL'))
        for fn in script['functions']:
            p=at+script['function_table_offset']+fn['ordinal']*50
            for off,fmt,name in ((0,'h','ordinal'),(2,'i','name_offset'),(6,'i','entry_offset'),(38,'i','input_offset'),
                                  (42,'h','input_count'),(44,'i','output_offset'),(48,'h','output_count')):
                v=l.number(p+off,fmt,'PAL.function.'+name)
                if name=='name_offset':l.string(at+v,'PAL.function.name',fn['name'])
            l.number(at+fn['entry_offset'],'H','PAL.function.required_stack')
        decoded=script.get('decoded',{})
        gvtable=struct.unpack_from('<i',l.data,at+34)[0]
        for i,g in enumerate(decoded.get('globals',[])):
            p=at+gvtable+i*12
            name=l.number(p,'i','PAL.global.name_offset');l.string(at+name,'PAL.global.name',g['name'])
            for off in (4,6,8,10):l.number(p+off,'h','PAL.global.declaration')
        for ins in decoded.get('instructions',[]):
            raw=bytes.fromhex(ins['bytes_hex']);start=at+ins['offset']
            if l.data[start:start+len(raw)]!=raw:raise ValueError('PAL instruction source mismatch')
            # Unk handlers have known width but unresolved meaning: raw only.
            if '.Unk' not in ins['handler']:
                l.claim(start,len(raw),'decoded_instruction','PAL.'+ins['handler'])
            target=ins.get('operands',{}).get('script_offset');text=ins.get('operands',{}).get('text')
            if target is not None and text is not None:l.string(at+target,'PAL.literal',text)
    for service in ref['services']:
        analysis=service.get('download_control_flow')
        if service.get('type_label')=='DOWNLOAD' and not analysis:
            raise ValueError('missing canonical download control-flow record')
        if not analysis:continue
        base=service['address']+service['request']['offset']
        payload=l.data[base:base+service['request']['count']]
        if hashlib.sha256(payload).hexdigest()!=analysis['request_sha256']:
            raise ValueError('download control-flow source mismatch')
        for ins in analysis['instructions']:
            raw=bytes.fromhex(ins['bytes_hex']);start=base+ins['offset']
            if l.data[start:start+len(raw)]!=raw:raise ValueError('native instruction source mismatch')
            l.claim(start,len(raw),'candidate_native',service['qualifier']+'.candidate '+ins['mnemonic'])
    return {'PAL':checks}


def markdown(report):
    lines=['# ABSBR901 byte coverage','',f"Source: {report['source_bytes']:,} bytes, SHA256 `{report['source_sha256']}`.",'',
           '**This measures decoded encodings, not verified ECU behavior.**','', '| State | Bytes | File percentage |','| --- | ---: | ---: |']
    for state,values in report['summary'].items():lines.append(f"| {state} | {values['bytes']:,} | {values['percent']:.2f}% |")
    lines+=['',f"Decoded structure + supported instructions: **{report['decoded_bytes']:,} bytes ({report['decoded_percent']:.2f}%)**.",'',
            'Every byte belongs to exactly one state; overlapping claims are counted once.','',
            '| Region | Size | Decoded | Candidate | Raw | Unprocessed |','| --- | ---: | ---: | ---: | ---: | ---: |']
    for r in report['regions']:
        c=r['counts'];lines.append(f"| {r['name']} | {r['length']:,} | {c['decoded_structure']+c['decoded_instruction']:,} | {c['candidate_native']:,} | {c['raw_unexplained']:,} | {c['unprocessed']:,} |")
    lines+=['','## Counting rules','']+['* '+s for s in report['limitations']]
    return '\n'.join(lines)+'\n'


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source',type=Path,required=True)
    parser.add_argument('--reference',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--markdown',type=Path,required=True)
    args=parser.parse_args()
    report=decode_coverage(args.source.read_bytes(),json.loads(args.reference.read_text()))
    report['tool_sha256']=hashlib.sha256(Path(__file__).read_bytes()).hexdigest()
    report['reference_sha256']=hashlib.sha256(args.reference.read_bytes()).hexdigest()
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    args.markdown.write_text(markdown(report))
    print(json.dumps({k:report[k] for k in ('source_bytes','decoded_bytes','decoded_percent','summary')},indent=2))
