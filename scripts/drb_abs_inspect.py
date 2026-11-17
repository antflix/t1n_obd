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
    args = parser.parse_args()
    reference = json.loads(args.reference.read_text())
    # The original source is archived in the private reference. Its identity is
    # already checked by the CBF coverage tool; check it here as well.
    import base64
    require(hashlib.sha256(base64.b64decode(reference['original_file_base64'])).hexdigest() == CBF_SHA256,
            'unsupported CBF source SHA256')
    report = inspect(read_executable(args.exe), reference)
    args.output.write_text(json.dumps(report, indent=2)+'\n')
    print('Pinned source: 36 ABS records; exact 112-byte CBF download match; pump on/off/status bindings PASS')
    print('Offline evidence only; hardware_verified=false, actuation_ready=false')


if __name__ == '__main__':
    main()
