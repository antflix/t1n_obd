"""Scripted offline trace of the TCM Read Data Set screen (not Read Coding)."""
from dataclasses import dataclass

@dataclass(frozen=True)
class Stage:
    command_id: int
    packet: int
    payload: bytes
    retry_argument: int = 1

@dataclass(frozen=True)
class Reply:
    status: int
    staged: bytes

@dataclass(frozen=True)
class Result:
    events: tuple
    shared_error: int
    mfg: bytes | None
    program: bytes | None
    dataset: bytes | None
    cvn: str | None

def replay(initial_selector, replies, *, dataset_selector=None):
    """Accept the bytes staged at host +0x14; reply shortage is an input error."""
    seen=[]
    it=iter(replies)
    upper=initial_selector>=0x51
    error=0
    def read(cmd,pkt,body,tag,start,n,wrong):
        nonlocal error
        seen.append(Stage(cmd,pkt,bytes.fromhex(body)))
        try:
            r=next(it)
        except StopIteration as exc:
            raise ValueError("missing reply for dispatched stage") from exc
        if r.status:
            if wrong is not None:
                error=0x14
            return None
        if r.staged[:1] != bytes([tag]):
            if wrong is not None:
                error=wrong
            return None
        if len(r.staged)<start+n:
            raise ValueError("missing staged reply bytes; do not assume padding")
        return r.staged[start:start+n]
    mfg=read(0x800F,638,"21 D1" if upper else "21 50",0x61,1,49,4)
    program=read(0x800D,636,"1A 8A" if upper else "1A 94",0x5A,2,4,3)
    dataset=None
    if program is not None:
        seen.append(("key_interruptible_wait",0.5))
        next_upper=upper if dataset_selector is None else dataset_selector>=0x51
        dataset=read(0x800E,637,"1A 8B" if next_upper else "1A 95",0x5A,2,4,3)
        if dataset is not None:
            seen.append(("key_interruptible_wait",0.5))
    cvn=read(0x800D,636,"1A 97",0x5A,2,4,None)
    shown=lambda b: b if b and b[0] else None
    return Result(tuple(seen)+(("wait_any_key",),),error,shown(mfg),
                  shown(program),shown(dataset),None if cvn is None else cvn.hex().upper())
