"""Replay the pinned host's first buzzer request after direct entry or one scan."""
from scratch_replay import Scratch, buzzer_request

SCAN_ORDER = (0, 1, 2, 3, 5, 6, 7, 9, 10, 11, 13, 14, 15, 16, 18, 19)

# Complete builder prefixes, including the byte at the declared payload length.
# Keys are scan steps reached after the wake gate, not successful ECU replies.
IDENTITY_WRITES = {9: bytes.fromhex("21 02 ff ff ff ff ff 00"),
                   16: bytes.fromhex("21 02 ff ff ff ff ff 00")}
FAULT_WRITES = {
    0: bytes.fromhex("18 02 00 00 02"),
    1: bytes.fromhex("18 02 ff 00 18"),
    3: bytes.fromhex("18 02 ff 00 18"),
    7: bytes.fromhex("18 02 80 00 00"),
    13: bytes.fromhex("18 02 ff 00 18"),
    16: bytes.fromhex("a1 01 ff ff ff ff ff 00"),
    18: bytes.fromhex("18 02 ff 00 18"),
    19: bytes.fromhex("18 02 ff 00 00"),
}


def scan_is_dispatched(page, *, refresh=True, inhibit=False, armed=True):
    return bool(refresh and not inhibit and page == 0x48 and armed)


def first_buzzer_request(*, scan_dispatched=False, identity_attempts=(), fault_attempts=()):
    """Model the tail-driving writes before the original actuator's first start.

    Inputs describe host steps reached in a saved or hypothetical history.
    An attempted construction still counts when the corresponding reply fails.
    All histories start at process load and go to IC with no intervening job.
    """
    identity_attempts = set(identity_attempts)
    fault_attempts = set(fault_attempts)
    if not identity_attempts <= IDENTITY_WRITES.keys():
        raise ValueError("unsupported tail-writing identity step")
    if not fault_attempts <= FAULT_WRITES.keys():
        raise ValueError("unsupported tail-writing fault step")
    if not scan_dispatched and (identity_attempts or fault_attempts):
        raise ValueError("scan steps need a dispatched scan")
    if 16 in fault_attempts and 16 not in identity_attempts:
        raise ValueError("heater fault step follows its identity attempt")

    scratch = Scratch.cold()
    for module in SCAN_ORDER:
        if module in identity_attempts:
            scratch.write(IDENTITY_WRITES[module])
        if module in fault_attempts:
            scratch.write(FAULT_WRITES[module])
    # Subsequent IC link/wake and optional keepalive touch only indexes 0–2.
    buzzer_request(scratch)
    return scratch.fixed_request(8)
