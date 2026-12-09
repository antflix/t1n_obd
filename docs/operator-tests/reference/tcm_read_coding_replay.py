"""Offline TCM Read Coding dispatch order, with scripted host replies."""
from dataclasses import dataclass

@dataclass(frozen=True)
class Read:
    table: int
    command_id: int
    payload: bytes
    retry_argument: int

ID = Read(1,0x7000,bytes.fromhex("1A 86"),3)
VIN = Read(23,0x7005,bytes.fromhex("1A 90"),3)
FINAL = Read(23,0x7011,bytes.fromhex("1A 96"),3)
LOW = Read(1,0x800C,bytes.fromhex("30 01 01"),1)
HIGH = Read(1,0x8018,bytes.fromhex("21 B1"),1)

def read_coding(selector, *, id_status, vin_status=None, vin_tag=None,
                variant_status=None, variant_host=None, final_status=None):
    sends = (ID,)
    if id_status != 0:
        return "identity_error", None, sends
    sends += (VIN,)
    if vin_status != 0 and vin_tag != 0x5A:
        return "vin_error", None, sends
    is_high = selector >= 0x51
    sends += (HIGH if is_high else LOW,)
    if variant_status != 0:
        return "variant_read_error", None, sends
    tag, start = ((0x61,0x16) if is_high else (0x70,0x17))
    if variant_host is None or len(variant_host) <= 0x14:
        result, found = "unavailable_variant_buffer", None
    elif variant_host[0x14] != tag:
        result, found = "not_coded", None
    elif len(variant_host) < start+42:
        result, found = "unavailable_variant_buffer", None
    else:
        result, found = "coding", bytes(variant_host[start:start+42])
    sends += (FINAL,)
    if final_status != 0:
        return "final_read_error", None, sends
    return result, found, sends
