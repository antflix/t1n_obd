#!/usr/bin/env python3
"""Extract pinned DRB ABS definitions offline. Never loads or runs the target PE.

Requires pefile only when reading the executable. Full output belongs in ignored
dist/ research artifacts; no vendor binary or downloaded routine is bundled here.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import re

EXE_SHA256 = 'be85cf4f9ed4db685942cad956bb8d5a84c91162bb0029ecf7d34bcd2d6e46ad'
CBF_SHA256 = '3c9518b96ec61d6b43373147c7d13902b511214d6340cc94049ab4c303aa35fa'
PACKETS = 0x4F547C
ABS_RECORDS = 0x554518
ABS_LABELS = 0x554950


def require(condition, message):
    if not condition:
        raise ValueError(message)


def descriptor(data):
    require(len(data) == 30, 'truncated command descriptor')
    command, operation, word4, packet = struct.unpack_from('<4H', data)
    mask = int.from_bytes(data[12:20], 'big')
    return {
        'command_id': command, 'operation': operation, 'word4': word4,
        'packet_index': packet, 'control_byte': data[10], 'category': data[11],
        'variant_mask_hex': data[12:20].hex(),
        'variant_indices': [i for i in range(64) if mask & (1 << i)],
        'variant_check_bypassed': data[11] == 5,
        'condition_ids': list(struct.unpack_from('<2H', data, 20)),
        'group': data[24], 'prerequisite_byte': data[25],
        'uninterpreted_hex': data.hex(' '),
    }


def packet(data):
    require(len(data) == 24, 'truncated packet row')
    length = data[0]
    require(0 < length <= 16, 'not an inline packet of at most 16 bytes')
    return {'length': length, 'payload_hex': data[1:1+length].hex(' '),
            'response_offset_byte': data[18], 'response_count_byte': data[19],
            'flags': int.from_bytes(data[20:22], 'little'),
            'uninterpreted_hex': data.hex(' ')}


def relay_actions(payload):
    require(len(payload) == 13 and payload[:3] == bytes.fromhex('31 23 00'),
            'not the CBF actuator function layout')
    return {'pairs': [{'command': payload[i], 'selector': payload[i+1]}
                      for i in (3, 5, 9, 11)],
            'wait_word': int.from_bytes(payload[7:9], 'little')}


def module_inventory(read):
    """Trace the pinned initializer's MOV pairs; no general x86 execution.

    Category 1 alone is insufficient: J1979 also uses it for read-only PIDs.
    Keep those out of the actuator candidate list rather than advertising them.
    """
    def u32(va):
        return struct.unpack('<I', read(va, 4))[0]
    def cstring(va):
        result = bytearray()
        for i in range(160):
            value = read(va+i, 1)[0]
            if not value:
                return result.decode('ascii')
            require(32 <= value <= 126, 'non-ASCII module/command label')
            result.append(value)
        raise ValueError('unterminated module/command label')

    cursor = 0x43226C
    modules = []
    while read(cursor, 1) != b'\xc3':
        require(cursor < 0x43232C, 'module initializer exceeded its known boundary')
        start = cursor
        first = read(cursor, 1)
        if first == b'\xa1':  # MOV eax,[global]; MOV [slot],eax
            pointer = u32(cursor+1)
            require(read(cursor+5, 1) == b'\xa3', 'unrecognized initializer store')
            slot = u32(cursor+6)
            cursor += 10
        else:  # MOV ecx/edx,[global]; MOV [slot],same register
            op = read(cursor, 2)
            require(op in (b'\x8b\x0d', b'\x8b\x15'), 'unrecognized initializer load')
            pointer = u32(cursor+2)
            require(read(cursor+6, 2) == b'\x89'+op[1:], 'initializer register mismatch')
            slot = u32(cursor+8)
            cursor += 12
        require(0x5139DC <= slot < 0x5139DC+39*4 and (slot-0x5139DC) % 4 == 0,
                'initializer does not target a module table slot')
        module = (slot-0x5139DC)//4
        base = u32(pointer)
        count_function = u32(0x513B0C+module*4)
        code = read(count_function, 6)
        require(code[0] == 0xB8 and code[5] == 0xC3, 'module count is not a constant return')
        count = struct.unpack_from('<I', code, 1)[0]
        require(0 < count <= 600, 'unreasonable module record count')
        labels = u32(0x513A74+module*4)
        candidates = []
        for i in range(count):
            row = descriptor(read(base+i*30, 30))
            if module == 22 or row['category'] != 1 or not row['variant_indices'] or row['command_id'] >= 0x8000:
                continue
            label_id = row['command_id'] & 0xFFF if row['command_id'] & 0x6000 else row['command_id']
            candidates.append({
                'label': cstring(u32(labels+label_id*4)), 'index': i,
                'descriptor_va': f'0x{base+i*30:08x}', 'descriptor': row,
                'classification': 'factory menu candidate; vehicle applicability and release unqualified',
            })
        modules.append({'module_index': module, 'label': cstring(u32(0x513BA4+module*4)),
                        'record_count': count, 'descriptor_base_va': f'0x{base:08x}',
                        'initializer_va': f'0x{start:08x}', 'candidates': candidates})
    require(len(modules) == 17, 'initialized module count changed')
    return {'source_sha256': EXE_SHA256, 'modules': modules,
            'limitation': 'Generic menu candidates only. Procedural jobs outside these tables are catalogued separately. No commands are enabled.'}


def capture_frames(data):
    """Validate addresses, lengths and checksum; preserve skipped/noise bytes."""
    frames = []
    at = 0
    while at+5 <= len(data):
        fmt = data[at]
        if fmt & 0xC0 != 0x80 or data[at+1:at+3] not in (b'\x34\xf3', b'\xf3\x34'):
            at += 1
            continue
        length = fmt & 0x3F
        header = 3
        if not length:
            length = data[at+3]
            header = 4
        end = at+header+length+1
        if not length or end > len(data) or sum(data[at:end-1]) & 255 != data[end-1]:
            at += 1
            continue
        frames.append({'offset': at, 'end': end, 'direction': 'TX' if data[at+1] == 0x34 else 'RX',
                       'payload_hex': data[at+header:end-1].hex(' '), 'frame_hex': data[at:end].hex(' ')})
        at = end
    return frames


def capture_audit(path, reference):
    text = path.read_text()
    data = bytes(int(n, 16) for n in re.findall(r'^uart-1: ([0-9A-Fa-f]{2})$', text, re.M))
    require(hashlib.sha256(data).hexdigest() == 'ea592b32898f9227164ac575efed5c096e2216ebb43d5c6eb6ae387d731845ea',
            'unsupported Autel transcript; review provenance before interpreting it')
    frames = capture_frames(data)
    require(len(frames) == 130, 'pinned transcript frame extraction changed')
    downloads = []
    for f in frames:
        if f['direction'] != 'TX' or not f['payload_hex'].startswith('3b '):
            continue
        matches = [s['index'] for s in reference['services'] if s.get('request_hex') == f['payload_hex']]
        downloads.append({'offset': f['offset'], 'payload_bytes': len(bytes.fromhex(f['payload_hex'])),
                          'exact_cbf_service_matches': matches})
    relevant = [f for f in frames if f['payload_hex'].split()[0] in ('31','32','33','71','72','73','7b','7f')]
    return {'transcript_sha256': hashlib.sha256(path.read_bytes()).hexdigest(),
            'decoded_bytes_sha256': hashlib.sha256(data).hexdigest(), 'decoded_bytes': len(data),
            'checksum_valid_frames': len(frames), 'skipped_bytes': len(data)-sum(f['end']-f['offset'] for f in frames),
            'downloads': downloads, 'routine_transactions': relevant,
            'scope': 'Autel coding/read-only session; no pump actuator download/start/stop captured',
            'proves_pump_reply_format': False}


def inspect(read, reference):
    """read(VA, count) must reject unbacked/truncated ranges, not zero-pad them."""
    # Prove this table is assigned to module 15, and its count is 36, rather
    # than interpreting the adjacent string pointer table as more commands.
    require(read(0x4322E8, 12) == bytes.fromhex('8b 0d 80 49 55 00 89 0d 18 3a 51 00'),
            'ABS descriptor initialization changed')
    require(struct.unpack('<I', read(0x554980, 4))[0] == ABS_RECORDS,
            'ABS descriptor pointer changed')
    require(struct.unpack('<I', read(0x513B0C+15*4, 4))[0] == 0x462D44,
            'ABS count function changed')
    require(read(0x462D44, 6) == bytes.fromhex('b8 24 00 00 00 c3'),
            'ABS record count is not the observed 36')
    require(struct.unpack('<I', read(0x513A74+15*4, 4))[0] == ABS_LABELS,
            'ABS label table changed')
    label_pointer = struct.unpack('<I', read(ABS_LABELS+11*4, 4))[0]
    require(read(label_pointer, 12) == b'RETURN PUMP\0', 'pump label binding changed')
    require(read(struct.unpack('<I', read(0x513BA4+15*4, 4))[0], 4) == b'ABS\0',
            'module name is not ABS')
    require(read(struct.unpack('<I', read(0x513C3C+15*4, 4))[0], 3) == b' 9\0',
            'module is not on OBD pin 9')

    services = {s['index']: s for s in reference['services']}
    download = bytes.fromhex(services[8]['request_hex'])
    require(services[8]['qualifier'] == 'DL_RT_Stellglied_Diagnose' and len(download) == 112,
            'wrong actuator download reference')
    require(read(0x514E68, len(download)) == download,
            'vendor actuator download differs from CBF')
    require(services[81]['qualifier'] == 'FN_RT_Stellglied_Diagnose' and
            bytes.fromhex(services[81]['request_hex']) == bytes.fromhex('31 23 00')+bytes(10),
            'wrong actuator function reference')
    km20 = next(v for v in reference['variants'] if v['qualifier'] == 'ABSR_5_7_KM20')
    require({8, 81}.issubset(km20['services_indices']), 'KM20 lacks these services')
    outputs = next(p for p in reference['internal_presentations']
                   if p['qualifier'] == 'PREP_Stellglied_Tabelle')
    require(any(e['value'] == 0x22 and e['label'] == 'Pumpenmotorrelais (MRA)'
                for e in outputs['enumerations']), 'CBF pump selector binding changed')
    require(read(0x41E426, 4) == bytes.fromhex('6a 00 6a 01') and
            read(0x41E42A, 5) == bytes.fromhex('e8 51 2d 01 00'),
            'module menu no longer initializes vendor variant index zero')

    records = []
    for i in range(36):
        row = descriptor(read(ABS_RECORDS+i*30, 30))
        row.update(index=i, va=f'0x{ABS_RECORDS+i*30:08x}')
        if row['packet_index'] != 0xFFF:
            va = PACKETS+row['packet_index']*24
            row['packet'] = dict(packet(read(va, 24)), va=f'0x{va:08x}')
        records.append(row)
    on, off, status = (records[i] for i in (22, 23, 24))
    for row, command, index in ((on, 0xB, 659), (off, 0x8013, 660), (status, 0xB, 657)):
        require(row['command_id'] == command and row['packet_index'] == index and
                row['operation'] == 0xE and row['variant_indices'] == list(range(11)),
                'pump binding/operation/variant mask changed')
    for row, command in ((on, 255), (off, 0)):
        actions = relay_actions(bytes.fromhex(row['packet']['payload_hex']))
        require(actions['wait_word'] == 0 and
                all(p == {'command': command, 'selector': 0x22} for p in actions['pairs']),
                'pump command contains a different output or delay')
        row['relay_actions'] = actions
    require(on['control_byte'] == 0x29 and on['category'] == 1 and off['category'] == 0,
            'pump cycle/controller binding changed')
    require(status['category'] == 0 and on['group'] == status['group'] == 2 and
            status['packet']['payload_hex'] == '2a 01 03', 'pump readback binding changed')

    return {
        'source': {'vendor_page': 'https://www.controllertech.com/software-downloads',
                   'installer_version_label': '1.21', 'file': 'sprinter.exe',
                   'sha256': EXE_SHA256, 'module_index': 15, 'record_count': 36},
        'download_match': {'cbf_service': 8, 'vendor_va': '0x00514e68',
                           'bytes': len(download), 'sha256': hashlib.sha256(download).hexdigest()},
        'label': 'RETURN PUMP', 'on': on, 'off': off, 'status': status,
        'applicability': {'cbf_variant': 'ABSR_5_7_KM20', 'cbf_pump_selector': 0x22,
                          'vendor_module_menu_initial_variant_index': 0,
                          'indices_are_not_a_cbf_variant_mapping': True},
        'controller': {'entry_va': '0x004088b4', 'mode': 9, 'interval_field': 2,
                       'meaning': 'host alternates adjacent on/off records; timing inspected in assembly',
                       'not_an_ecu_enforced_run_limit': True},
        'hardware_verified': False, 'actuation_ready': False,
        'remaining': ['Retain the existing independently identified KM20 gate in the implementation.',
                      'Verify accepted download/function responses and completion handling.',
                      'Verify release after communication loss and error/timeout paths.',
                      'Implement and bench-test bounded single-owner test controller before live actuation.'],
        'records': records,
        'other_test_candidates': module_inventory(read),
    }


def read_executable(path):
    raw = path.read_bytes()
    require(hashlib.sha256(raw).hexdigest() == EXE_SHA256, 'unsupported executable SHA256')
    try:
        import pefile
    except ImportError as exc:
        raise SystemExit('Offline host dependency: pip install pefile==2024.8.26') from exc
    pe = pefile.PE(data=raw)
    def read(va, count):
        rva = va-pe.OPTIONAL_HEADER.ImageBase
        section = pe.get_section_by_rva(rva)
        require(section is not None and rva >= section.VirtualAddress and
                rva+count <= section.VirtualAddress+section.SizeOfRawData,
                f'unbacked PE range at {va:#x}')
        offset = pe.get_offset_from_rva(rva)
        result = raw[offset:offset+count]
        require(len(result) == count, 'truncated PE section')
        return result
    return read


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exe', type=Path, required=True)
    parser.add_argument('--reference', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--protocol-header', type=Path,
                        help='Optionally verify an offline firmware protocol prototype; no deployment')
    parser.add_argument('--autel-transcript', type=Path,
                        help='Audit the pinned archived ABS transcript; never contacts a vehicle')
    parser.add_argument('--off-qualification-header', type=Path,
                        help='Verify the experimental OFF-only collector vectors')
    parser.add_argument("--pulse-qualification-header",type=Path,help="Verify the additional fixed research ON vector against the factory source")
    args = parser.parse_args()
    reference = json.loads(args.reference.read_text())
    # The original source is archived in the private reference. Its identity is
    # already checked by the CBF coverage tool; check it here as well.
    import base64
    require(hashlib.sha256(base64.b64decode(reference['original_file_base64'])).hexdigest() == CBF_SHA256,
            'unsupported CBF source SHA256')
    report = inspect(read_executable(args.exe), reference)
    if args.autel_transcript:
        report['autel_capture'] = capture_audit(args.autel_transcript, reference)
    report['prototype_vectors_verified'] = False
    if args.protocol_header:
        header = args.protocol_header.read_text()
        def vector(name):
            match = re.search(r'\b'+name+r'\[\]\s*=\s*\{([^}]+)\}', header)
            require(match is not None, 'missing firmware vector '+name)
            return bytes(int(n, 0) for n in re.findall(r'0x[0-9a-fA-F]+|\d+', match[1]))
        require(vector('kDownload') == bytes.fromhex(reference['services'][8]['request_hex']),
                'prototype routine does not match CBF and factory source')
        for name, role in (('kOn','on'), ('kOff','off'), ('kStatus','status')):
            require(vector(name) == bytes.fromhex(report[role]['packet']['payload_hex']),
                    'prototype '+role+' vector differs from factory source')
        report['prototype_vectors_verified'] = True
    if args.off_qualification_header:
        header = args.off_qualification_header.read_text()
        require(re.search(r'\bkOn\b', header) is None, 'ON vector forbidden in the OFF-only collector')
        def off_vector(name):
            match = re.search(r'\b'+name+r'\[\]\s*=\s*\{([^}]+)\}', header)
            require(match is not None, 'missing OFF-only vector '+name)
            return bytes(int(n, 0) for n in re.findall(r'0x[0-9a-fA-F]+|\d+', match[1]))
        require(off_vector('kDownload') == bytes.fromhex(reference['services'][8]['request_hex']),
                'OFF-only routine differs from CBF/factory source')
        for name, role in (('kOff','off'),('kStatus','status')):
            require(off_vector(name) == bytes.fromhex(report[role]['packet']['payload_hex']),
                    'OFF-only '+role+' vector differs from factory source')
        report['off_qualification_vectors_verified'] = True
    if args.pulse_qualification_header:
        require(args.off_qualification_header is not None, 'Pulse audit also requires the complete OFF/download vector audit')
        header=args.pulse_qualification_header.read_text()
        match=re.search(r'\bkOn\[\]\s*=\s*\{([^}]+)\}',header)
        require(match is not None,'missing pulse ON vector')
        on=bytes(int(n,0) for n in re.findall(r'0x[0-9a-fA-F]+|\d+',match[1]))
        require(on==bytes.fromhex(report['on']['packet']['payload_hex']),'Pulse ON differs from factory source')
        report['pulse_qualification_on_vector_verified']=True
    args.output.write_text(json.dumps(report, indent=2)+'\n')
    print('Pinned source: 36 ABS records; exact 112-byte CBF download match; pump on/off/status bindings PASS')
    print('Offline evidence only; hardware_verified=false, actuation_ready=false')
    if args.protocol_header:
        print('Offline prototype download/on/off/status vectors match the pinned factory source')


if __name__ == '__main__':
    main()
