#!/usr/bin/env python3
"""ML4-side relay for explicitly queued scanner commits; never talks to the ESP."""
import json
import os
from pathlib import Path
import re
import subprocess

ROOT = Path.home() / "sprinter-release-publisher"
CHECKOUT = "/home/ant/sprinter-native-recovery-20261208/rebuild"
GITHUB = "git@github.com:antflix/t1n_obd.git"
SSH = ["ssh", "-T", "-o", "BatchMode=yes", "-o", "ConnectTimeout=6", "-o", "StrictHostKeyChecking=yes"]
VALID_REF = re.compile(r"refs/heads/(?:recovery/p4-|release/p4-|tooling/scanner-turn-)[a-z0-9._/-]+")


def run(*args, capture=False):
    return subprocess.run(args, cwd=ROOT, check=True, timeout=120, text=True, capture_output=capture,
                          env=dict(os.environ,GIT_TERMINAL_PROMPT="0",GIT_SSH_COMMAND=" ".join(SSH))).stdout or ""


def main():
    try:
        records = run(*SSH, "homeassistant", f'find {CHECKOUT}/.git/turn-push -maxdepth 1 -type f -name "*.json" -exec cat {{}} + 2>/dev/null || true', capture=True)
    except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
        # Home Assistant may be rebooting. Requests remain queued on disk.
        return
    for line in records.splitlines():
        try:
            request = json.loads(line)
            ref, commit = request["ref"], request["commit"]
            if not VALID_REF.fullmatch(ref) or not re.fullmatch(r"[0-9a-f]{40}",commit):
                continue
            run("git", "check-ref-format", ref)
            live = run("git","ls-remote","--refs",GITHUB,ref,capture=True).split()
            if live and live[0] == commit:
                continue
            run("git","fetch","--no-tags",f"homeassistant:{CHECKOUT}",ref)
            if run("git","rev-parse","FETCH_HEAD",capture=True).strip() != commit:
                continue  # Newer work superseded the old request; never force-push.
            run("git","push",GITHUB,commit+":"+ref)
            verified = run("git","ls-remote","--refs",GITHUB,ref,capture=True).split()
            if not verified or verified[0] != commit:
                raise RuntimeError("GitHub verification mismatch.")
            print("Verified " + ref + " " + commit,flush=True)
        except (subprocess.SubprocessError, ValueError, KeyError, TypeError, RuntimeError) as e:
            print(f"Checkpoint still pending: {e}",flush=True)


if __name__ == "__main__":
    main()
