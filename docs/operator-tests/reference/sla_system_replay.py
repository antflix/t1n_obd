"""Offline SLA System Test UI/dispatch edges. No ECU I/O."""
from dataclasses import dataclass

POLL = bytes.fromhex("2A 01 01")
LAMP_YES = bytes.fromhex("2F 00 04 01")
LAMP_NO = bytes.fromhex("2F 00 04 00")
SHIFT_YES = bytes.fromhex("2F 00 03 01")
SHIFT_NO = bytes.fromhex("2F 00 03")
YES, NO, BACK = 1, 6, 11

@dataclass(frozen=True)
class System:
    view: str
    last_gear: int | None = 0xFFFFFFFF
    phase: str = "poll"

    def __post_init__(self):
        if self.view not in ("shift", "lamp", "actual"):
            raise ValueError("no enabled selection")

    def iteration(self, *, poll_status, gear_field=None, key=None):
        if self.phase != "poll":
            raise ValueError("not polling")
        gear = self.last_gear
        if self.view == "shift" and poll_status == 0:
            gear = gear_field & 0x0F if gear_field is not None else None
        send = (POLL,)
        phase = "poll"
        if key == BACK:
            phase = "menu"
        elif self.view == "lamp" and key in (YES, NO):
            send += (LAMP_YES if key == YES else LAMP_NO,)
        elif self.view == "shift" and key == NO:
            send += (SHIFT_NO,)
        elif self.view == "shift" and key == YES:
            if gear in (5, 6):
                send += (SHIFT_YES,)
            else:
                phase = "gear_warning" if gear is not None else "unknown_initial_gear"
        return System(self.view, gear, phase), send

    def acknowledge_gear_warning(self, key):
        if self.phase != "gear_warning":
            raise ValueError("no known warning available")
        return System(self.view, self.last_gear), ()
