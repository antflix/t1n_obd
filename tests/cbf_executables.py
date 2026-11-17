"""Synthetic offline bytecode fixtures; no private CBF or vehicle operations."""
import base64
import importlib.util
from pathlib import Path
import tempfile
import unittest
import sys

ROOT=Path(__file__).resolve().parents[1]
def module(name):
    spec=importlib.util.spec_from_file_location(name,ROOT/'scripts'/f'{name}.py')
    m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m
pal=module('cbf_pal_decode');native=module('cbf_actuator_decode')
sys.modules['cbf_actuator_decode']=native
downloads=module('cbf_download_audit')

class ExecutableDecodeTests(unittest.TestCase):
    def setUp(self):
        self.models={'opcodes':{0x41:'Push.PushImmediate',0xbb:'ControlFlow.SetEndOfFunctionAndReturn',
                              0xaa:'ControlFlow.ConditionalJump',0xa6:'ControlFlow.UnconditionalJump',
                              0x10e:'Push.PushScriptOffset',0x295:'Store.TwoStageStore'},'methods':{}}
    def script(self,hex_bytes):
        return {'address':1000,'script_base64':base64.b64encode(bytes.fromhex('00 00 '+hex_bytes)).decode(),
                'functions':[{'ordinal':1,'name':'Synthetic','entry_offset':0}]}
    def test_immediate_and_return(self):
        x=pal.decode_script(self.script('41 04 bb'),self.models)
        self.assertEqual(x['instruction_count'],2);self.assertEqual(x['unsupported_sites'],[])
        self.assertEqual(x['instructions'][0]['operands']['encoded_value'],4)
    def test_both_conditional_paths_are_decoded(self):
        x=pal.decode_script(self.script('41 01 aa 04 41 02 bb bb'),self.models)
        self.assertEqual([i['offset'] for i in x['instructions']],[2,4,6,8,9])
    def test_back_edge_is_bounded(self):
        x=pal.decode_script(self.script('a6 01'),self.models)
        self.assertEqual(x['instruction_count'],1)
        self.assertEqual(x['instructions'][0]['branch_targets'],[2])
    def test_unknown_opcode_stops_without_inventing_a_length(self):
        x=pal.decode_script(self.script('41 ff fe d4 41 01 bb'),self.models)
        self.assertEqual(x['instruction_count'],1)
        self.assertEqual(x['unsupported_sites'][0]['offset'],4)
        self.assertIn('0x2d4',x['unsupported_sites'][0]['reason'])
    def test_literal_offset_uses_operand_position(self):
        x=pal.decode_script(self.script('ff 0e 03 00 bb 48 69 00'),self.models)
        self.assertEqual(x['instructions'][0]['operands']['text'],'Hi')
    def test_store_padding_is_part_of_instruction(self):
        x=pal.decode_script(self.script('fe 95 00 02 04 bb'),self.models)
        self.assertEqual(x['instructions'][0]['bytes_hex'],'fe 95 00 02 04')
        self.assertEqual(x['unsupported_sites'],[])
    def test_source_model_maps_case_groups(self):
        with tempfile.TemporaryDirectory() as tmp:
            Path(tmp,'Interpreter.cs').write_text('case 0x41: case 0x42: Instructions.Push.PushImmediate(ih);')
            m=pal.load_source_models(tmp)
        self.assertEqual(m['opcodes'],{0x41:'Push.PushImmediate',0x42:'Push.PushImmediate'})
    def test_native_bit_number_and_branch_alignment(self):
        ops={0x38:('jbs','brrel8'),0xf0:('ret','none')}
        x=native.decode(bytes.fromhex('38 1e 00 f0'),ops)
        self.assertIn('bit 0',x[0]['operands']);self.assertEqual(x[0]['branch_target'],3)
    def test_native_branch_into_operand_is_rejected(self):
        ops={0xdf:('je','rel8'),0xb1:('ldb','immed_2b'),0xf0:('ret','none')}
        with self.assertRaises(AssertionError):native.decode(bytes.fromhex('df 01 b1 02 24 f0'),ops)
    def test_native_absolute_dependency_and_roundtrip(self):
        ops={0xa3:('ld','indexed_2w'),0xf0:('ret','none')}
        b=bytes.fromhex('a3 01 a2 20 20 f0');x=native.decode(b,ops)
        self.assertEqual(x[0]['operands'],['R20:16','0x20a2'])
        self.assertEqual(bytes.fromhex(' '.join(i['bytes_hex'] for i in x)),b)
    def test_native_external_call_keeps_return_path(self):
        ops={0xef:('lcall','rel16'),0xf0:('ret','none')}
        x=native.decode(bytes.fromhex('ef 00 10 f0'),ops,reachable=True,allow_external=True)
        self.assertEqual([i['offset'] for i in x],[0,3])
        self.assertEqual(x[0]['target_scope'],'external')
        self.assertEqual(x[0]['branch_target'],0x1003)
    def test_native_external_jump_is_terminal(self):
        ops={0xe7:('ljmp','rel16')}
        x=native.decode(bytes.fromhex('e7 00 10 00'),ops,reachable=True,allow_external=True)
        self.assertEqual(len(x),1)
    def test_native_return_does_not_decode_data(self):
        x=native.decode(bytes.fromhex('f0 00'),{0xf0:('ret','none')},reachable=True)
        self.assertEqual(len(x),1)
    def test_native_reachable_overlap_is_rejected(self):
        ops={0xdf:('je','rel8'),0xb1:('ldb','immed_2b'),0xf0:('ret','none')}
        with self.assertRaises(ValueError):
            native.decode(bytes.fromhex('df 01 b1 02 24 f0'),ops,reachable=True)
    def test_native_conditional_external_target_keeps_fallthrough(self):
        ops={0xdf:('je','rel8'),0xf0:('ret','none')}
        x=native.decode(bytes.fromhex('df 20 f0'),ops,reachable=True,allow_external=True)
        self.assertEqual([i['offset'] for i in x],[0,2])
    def test_native_truncated_or_falling_off_is_rejected(self):
        with self.assertRaises(ValueError):
            native.decode(bytes.fromhex('b1'),{0xb1:('ldb','immed_2b')},reachable=True)
        with self.assertRaises(ValueError):
            native.decode(bytes.fromhex('fd'),{0xfd:('nop','none')},reachable=True)
    def test_download_audit_preserves_unclassified_bytes_and_filters_services(self):
        ref={'services':[{'index':8,'qualifier':'Synthetic','type_label':'DOWNLOAD',
                          'request_hex':'3b 00 00 aa 00 06 07 00 f0 f0'},
                         {'type_label':'FUNCTION'}]}
        x=downloads.audit(ref,{0xf0:('ret','none')})
        self.assertEqual(len(x['downloads']),1)
        s=x['downloads'][0];self.assertEqual(len(s['entry_paths']),2)
        self.assertEqual(s['instruction_bytes'],2)
        self.assertEqual(s['unclassified_byte_offsets'],list(range(8)))
    def test_sequence_header_preserves_repeated_continuations(self):
        h=downloads.sequence_header(bytes.fromhex('3b 00 00 aa 06 06 06 00 f0'))
        self.assertEqual([e['entry_request_offset'] for e in h['entries']],[8,8])
        self.assertEqual(h['auxiliary_entry_request_offset'],8)
    def test_sequence_single_step_can_end_at_code_boundary(self):
        h=downloads.sequence_header(bytes.fromhex('3b 00 00 aa 00 04 f0'))
        self.assertIsNone(h['zero_sentinel_request_offset'])
        self.assertEqual(h['table_end_request_offset'],6)
        self.assertEqual(h['initial_entry_request_offset'],6)
    def test_sequence_header_rejects_bad_targets(self):
        for value in ('3b 00 00 aa 00 01 f0',
                      '3b 00 00 aa 00 06 ff 00 f0',
                      '3b 00 00 aa ff 06 00 00 f0'):
            with self.assertRaises(ValueError):downloads.sequence_header(bytes.fromhex(value))
    def test_sequence_entry_graphs_cannot_overlap_operands(self):
        ref={'services':[{'index':0,'qualifier':'Synthetic','type_label':'DOWNLOAD',
                          'request_hex':'3b 00 00 aa 00 06 07 00 b1 f0 24 f0'}]}
        with self.assertRaises(ValueError):
            downloads.audit(ref,{0xb1:('ldb','immed_2b'),0xf0:('ret','none')})

if __name__=='__main__':unittest.main()
