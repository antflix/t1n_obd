"""Offline model of the saved DRB SLA result-list loop, given its table data."""
from dataclasses import dataclass

# Selector -> (first packed lookup word, number of words, subgroup map).
SELECTOR_TABLES = {
    2: (0x547A44, 29, 0x547AB8),
    5: (0x547B14, 6, 0x547B2C),
    10: (0x5478E8, 27, None),
    11: (0x547BC0, 15, 0x547BFC),
    15: (0x547D30, 32, None),
}


@dataclass(frozen=True)
class Result:
    identifier: int
    table_index: int
    formatter_flags: int


def stage_result(identifier, status, mode, words, *, subgroup_subcode=None):
    """Project one retained record using the first matching packed DRB word.

    A supplied subgroup subcode is already decoded from the original table
    and staged record. None means this selector has no subgroup map.
    """
    if mode not in (0, 1):
        raise ValueError("expected one of the two recorded menu modes")
    if not 0 <= status <= 255:
        raise ValueError("invalid raw status byte")
    for index, word in enumerate(words):
        if ((word >> 4) & 0xFFFF) == identifier:
            break
    else:
        return Result(identifier, 0, 0)

    preferred, suppress = (0x10, 0x02) if mode == 1 else (0x02, 0x10)
    if not status & preferred and status & suppress:
        return None

    if subgroup_subcode is not None:
        if not 0 <= subgroup_subcode <= 255:
            raise ValueError("invalid decoded subgroup subcode")
        for candidate in range(index, len(words)):
            if words[candidate] == (identifier << 4) + subgroup_subcode:
                return Result(identifier, candidate, 0xC000 | subgroup_subcode)

    return Result(identifier, index, 0x8000 | (subgroup_subcode or 0))
