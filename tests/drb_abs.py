"""Synthetic binary-layout regressions; no vendor files or vehicle access."""
import importlib.util
from pathlib import Path
import struct
import unittest

spec = importlib.util.spec_from_file_location(
    'drb_abs', Path(__file__).resolve().parents[1]/'scripts/drb_abs_inspect.py')
drb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(drb)


class DrbLayoutTests(unittest.TestCase):
    def test_descriptor_uses_mixed_byte_orders(self):
        row = bytearray(30)
        struct.pack_into('<4H', row, 0, 0x1234, 0x30E, 0x2468, 0x345)
        row[12:20] = ((1 << 63) | (1 << 9) | 1).to_bytes(8, 'big')
        parsed = drb.descriptor(row)
        self.assertEqual(parsed['command_id'], 0x1234)
        self.assertEqual(parsed['packet_index'], 0x345)
        self.assertEqual(parsed['variant_indices'], [0, 9, 63])
        self.assertFalse(parsed['variant_check_bypassed'])

    def test_bypass_is_explicit_and_keeps_empty_variant_set(self):
        row = bytearray(30)
        row[11] = 5
        parsed = drb.descriptor(row)
        self.assertTrue(parsed['variant_check_bypassed'])
        self.assertEqual(parsed['variant_indices'], [])

    def test_truncated_rows_and_oversize_packets_rejected(self):
        for n in (0, 29, 31):
            with self.assertRaises(ValueError):
                drb.descriptor(bytes(n))
        for n in (0, 23, 25):
            with self.assertRaises(ValueError):
                drb.packet(bytes(n))
        for length in (0, 17, 255):
            with self.assertRaises(ValueError):
                drb.packet(bytes([length])+bytes(23))

    def test_packet_keeps_unsigned_values_and_excludes_metadata(self):
        row = bytes([3, 0xFD, 0xFE, 0xFF])+bytes(14)+bytes([9, 2, 0x80, 1, 0, 0])
        parsed = drb.packet(row)
        self.assertEqual(parsed['payload_hex'], 'fd fe ff')
        self.assertEqual(parsed['response_offset_byte'], 9)
        self.assertEqual(parsed['flags'], 0x180)

    def test_actions_do_not_collapse_the_follow_up_stage(self):
        parsed = drb.relay_actions(bytes.fromhex('31 23 00 04 11 08 12 34 12 00 13 01 14'))
        self.assertEqual(parsed['wait_word'], 0x1234)
        self.assertEqual(parsed['pairs'], [
            {'command': 4, 'selector': 0x11}, {'command': 8, 'selector': 0x12},
            {'command': 0, 'selector': 0x13}, {'command': 1, 'selector': 0x14}])

    def test_wrong_service_and_length_rejected(self):
        for value in (bytes(13), bytes.fromhex('31 23 00')+bytes(9),
                      bytes.fromhex('32 23 00')+bytes(10)):
            with self.assertRaises(ValueError):
                drb.relay_actions(value)

    def test_capture_addresses_checksum_and_explicit_lengths(self):
        tx=bytes.fromhex('80 34 f3 05 31 23 00 07 ff 06')
        rx=bytes.fromhex('83 f3 34 73 23 00 40')
        frames=drb.capture_frames(bytes.fromhex('00 55')+tx+rx)
        self.assertEqual(len(frames),2)
        self.assertEqual((frames[0]['offset'],frames[0]['direction']), (2,'TX'))
        self.assertEqual(frames[0]['payload_hex'],'31 23 00 07 ff')
        self.assertEqual(frames[1]['payload_hex'],'73 23 00')
        self.assertEqual(frames[1]['direction'],'RX')
        bad=bytearray(tx);bad[-1]^=1
        self.assertEqual(len(drb.capture_frames(bad+rx)),1)
        for short in (tx[:-1],rx[:-1],bytes.fromhex('80 34 f3 00')):
            self.assertEqual(drb.capture_frames(short),[])

    def test_valid_outer_frame_is_not_split_at_payload_header(self):
        payload=bytes.fromhex('83 f3 34 73 23 00 40')
        body=bytes([0x80,0x34,0xf3,len(payload)])+payload
        frames=drb.capture_frames(body+bytes([sum(body)&255]))
        self.assertEqual(len(frames),1)
        self.assertEqual(frames[0]['payload_hex'],payload.hex(' '))

    def test_unrecognized_module_initializer_is_not_guessed(self):
        with self.assertRaisesRegex(ValueError,'initializer load'):
            drb.module_inventory(lambda va,n: bytes([0x90])*n)


if __name__ == '__main__':
    unittest.main()
