"""Synthetic coverage-accounting regressions; no proprietary input or ECU I/O."""
import importlib.util
import unittest
import struct
from pathlib import Path

spec=importlib.util.spec_from_file_location('coverage_tool',Path(__file__).resolve().parents[1]/'scripts/cbf_coverage.py')
coverage=importlib.util.module_from_spec(spec);spec.loader.exec_module(coverage)


class CoverageTests(unittest.TestCase):
    def report(self,ledger):
        return ledger.report([{'name':'source','offset':0,'length':len(ledger.data)}])

    def test_overlapping_and_repeated_claims_count_once(self):
        l=coverage.Ledger(bytes(10))
        l.claim(1,7,'raw_unexplained','raw record')
        l.claim(3,3,'decoded_structure','known field')
        l.claim(3,3,'decoded_structure','same field encountered again')
        r=self.report(l)
        self.assertEqual(r['decoded_bytes'],3)
        self.assertEqual(r['summary']['raw_unexplained']['bytes'],4)
        self.assertEqual(r['summary']['unprocessed']['bytes'],3)
        self.assertEqual(sum(x['bytes'] for x in r['summary'].values()),10)

    def test_candidate_instructions_are_excluded_from_decoded_total(self):
        l=coverage.Ledger(bytes(8));l.claim(0,8,'raw_unexplained','payload')
        l.claim(2,3,'candidate_native','unverified CPU')
        self.assertEqual(self.report(l)['decoded_bytes'],0)
        self.assertEqual(self.report(l)['summary']['candidate_native']['bytes'],3)

    def test_conflicting_structure_and_instruction_claims_fail(self):
        l=coverage.Ledger(bytes(8));l.claim(0,4,'decoded_structure','header')
        l.claim(3,2,'decoded_instruction','conflicting instruction')
        with self.assertRaises(ValueError):self.report(l)
        l=coverage.Ledger(bytes(8));l.claim(0,4,'decoded_structure','header')
        l.claim(3,2,'candidate_native','conflicting native code')
        with self.assertRaises(ValueError):self.report(l)

    def test_source_archive_and_region_envelopes_earn_no_credit(self):
        l=coverage.Ledger(bytes(8));r=self.report(l)
        self.assertEqual(r['summary']['unprocessed']['bytes'],8)
        self.assertEqual(r['decoded_percent'],0)

    def test_negative_and_out_of_file_claims_fail(self):
        l=coverage.Ledger(bytes(8))
        for at,size in ((-1,1),(7,2),(0,-1)):
            with self.assertRaises(ValueError):l.claim(at,size,'decoded_structure','invalid')

    def test_region_partition_cannot_hide_or_duplicate_bytes(self):
        l=coverage.Ledger(bytes(8))
        with self.assertRaises(ValueError):l.report([{'offset':0,'length':7}])
        with self.assertRaises(ValueError):l.report([{'offset':0,'length':4},{'offset':3,'length':5}])

    def test_absent_flag_default_consumes_no_bytes(self):
        l=coverage.Ledger(b'\0\0' + b'garbage');f=coverage.Fields(l,0,'H')
        self.assertEqual(f.get('field','i',42),42)
        self.assertEqual(f.pos,2)
        self.assertEqual(self.report(l)['decoded_bytes'],2)

    def test_unknown_fields_remain_raw(self):
        l=coverage.Ledger(bytes.fromhex('01 00 78 56 34 12'));f=coverage.Fields(l,0,'H')
        self.assertEqual(f.get('?unknown','I'),0x12345678)
        self.assertEqual(self.report(l)['summary']['raw_unexplained']['bytes'],4)

    def test_string_pointer_includes_terminator(self):
        l=coverage.Ledger(bytes.fromhex('01 00 06 00 00 00')+b'Hi\0XX');f=coverage.Fields(l,0,'H')
        self.assertEqual(f.get('name','str'),'Hi')
        self.assertEqual(self.report(l)['decoded_bytes'],9)
        self.assertEqual(self.report(l)['summary']['unprocessed']['bytes'],2)

    def test_reference_mismatch_fails_instead_of_counting_stale_decode(self):
        l=coverage.Ledger(bytes.fromhex('01 00 07 00 00 00'));f=coverage.Fields(l,0,'H')
        f.get('service.type');f.validate({'service':{'type':7}})
        with self.assertRaises(ValueError):f.validate({'service':{'type':8}})

    def test_source_hash_is_checked_before_parsing(self):
        with self.assertRaises(ValueError):coverage.decode_coverage(b'x',{'metadata':{'source_sha256':'bad'}})

    def test_crc_validates_only_the_requested_source_interval(self):
        raw=b'123456789';l=coverage.Ledger(b'xx'+raw+struct.pack('<I',0xcbf43926))
        result=l.crc32(2,11,11,'fixture')
        self.assertEqual(result['value'],'0xcbf43926')
        self.assertEqual(self.report(l)['decoded_bytes'],4)

    def test_inverted_crc_and_corruption(self):
        raw=b'123456789';l=coverage.Ledger(raw+struct.pack('<I',0x340bc6d9))
        l.crc32(0,9,9,'fixture',inverted=True)
        with self.assertRaises(ValueError):l.crc32(0,9,9,'fixture',inverted=False)
        broken=coverage.Ledger(b'023456789'+struct.pack('<I',0x340bc6d9))
        with self.assertRaises(ValueError):broken.crc32(0,9,9,'fixture',inverted=True)

    def test_ranges_are_an_exact_partition_of_final_states(self):
        l=coverage.Ledger(bytes(12));l.claim(2,4,'decoded_structure','a');l.claim(8,2,'raw_unexplained','b')
        r=self.report(l);cursor=0
        for segment in r['ranges']:
            self.assertEqual(segment['start'],cursor);cursor=segment['end']
            self.assertEqual(list(l.states[segment['start']:cursor]),[coverage.STATES.index(segment['state'])]*(cursor-segment['start']))
        self.assertEqual(cursor,12)


if __name__=='__main__':unittest.main()
