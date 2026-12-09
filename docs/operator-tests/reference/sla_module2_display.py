"""Offline model of pinned DRB read-only Shift Lever Assembly result selection."""
from dataclasses import dataclass
import json
from pathlib import Path

LABEL_ROWS = json.loads(Path(__file__).with_name("sla-module2-labels.json").read_text())
WORDS = tuple(int(row[1], 16) for row in LABEL_ROWS)
SUBGROUP_OFFSETS = bytes.fromhex(
    "00 04 04 04 00 04 04 04 04 00 00 04 04 04 04 04 "
    "04 04 00 00 00 00 00 04 04 04 00 00 00"
)


@dataclass(frozen=True)
class Display:
    result: str
    label_index: int | None
    numeric_line: str | None
    description: tuple[str, ...] = ()


def display(identifier, status, mode, *, staged_bytes=None, marker_index=None):
    """Module 2 only. Offsets use the padded host capture, not a raw wire frame."""
    if mode not in (0, 1):
        raise ValueError("unsupported screen mode")
    first = next((i for i, w in enumerate(WORDS) if (w >> 4) & 0xFFFF == identifier), None)
    if first is None:
        return Display("unknown", 0, f"SLA FAULT CODE:  {identifier:04X}-0000",
                       ("Unknown DTC Found",))
    preferred, suppressed = (0x10, 0x02) if mode else (0x02, 0x10)
    if not status & preferred and status & suppressed:
        return Display("suppressed", None, None)
    offset = SUBGROUP_OFFSETS[first]
    if offset:
        if staged_bytes is None or marker_index is None or not 0 <= marker_index + offset < len(staged_bytes):
            return Display("subfault_byte_unavailable", first, None)
        subgroup = staged_bytes[marker_index + offset]
    else:
        subgroup = 0
    key = (identifier << 4) + subgroup
    exact = next((i for i in range(first, len(WORDS)) if WORDS[i] == key), None)
    index = first if exact is None else exact
    prefix = "SLA FAULT CODE" if exact is None else "FAULT CODE"
    title, suffix = LABEL_ROWS[index][3], LABEL_ROWS[index][5]
    return Display("known", index, f"{prefix}:  {identifier:04X}-{subgroup:04X}",
                   tuple(line.strip() for line in (title, suffix) if line.strip()))
