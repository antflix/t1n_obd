#!/usr/bin/env python3
"""Summarize a known Codex CLI JSONL job without printing prompts or logs."""
import argparse
import hashlib
import json
from datetime import datetime, timezone
from pathlib import Path

def inspect(path, artifact=None):
    turn, thread = "pending", None
    if not path.is_file():
        return {"state":"missing"}
    seq = 0
    with path.open("rb") as log:
        for raw in log:
            if not raw.endswith(b"\n"):
                break  # producer may still be writing this event
            try:
                event = json.loads(raw)
            except (ValueError, UnicodeError):
                continue
            if not isinstance(event, dict):
                continue
            kind = event.get("type")
            if kind == "thread.started":
                thread = event.get("thread_id")
            elif kind == "turn.started":
                seq += 1
                turn = "running"
            elif kind == "turn.completed":
                turn = "completed"
            elif kind == "turn.failed":
                turn = "failed"
    result = {"state":turn, "thread_id":thread, "turn":seq}
    if turn in ("completed","failed"):
        result["checked_at"] = datetime.now(timezone.utc).isoformat()
    if artifact and turn == "completed":
        try:
            with artifact.open("rb") as f:
                result["artifact_sha256"] = hashlib.file_digest(f,"sha256").hexdigest()
        except OSError:
            result["artifact_sha256"] = None
    return result

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("log",type=Path)
    p.add_argument("--artifact",type=Path)
    args=p.parse_args()
    print(json.dumps(inspect(args.log,args.artifact),sort_keys=True))
