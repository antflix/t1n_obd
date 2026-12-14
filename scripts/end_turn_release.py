#!/usr/bin/env python3
"""Project-only turn checkpoint. Deployment is a separate verified release step."""
import argparse
import fcntl
import hashlib
import re
import shutil
import time
import zipfile
import json
import os
from pathlib import Path
import subprocess
import sys

SCANNER = "http://192.168.8.233"
# These public routes are served from flash, even when the dashboard is on SD.
FLASH_TEST_ASSETS = ("www/operator-tests.json", "www/operator-tests.js", "www/operator-tests.css")
ORIGIN = "https://github.com/antflix/t1n_obd.git"
SAFE_DIRS = ("firmware/t1n_obd/", "firmware/sdcard/", "scripts/", "tests/", "design/", "data/", ".codex/", "web/")
SAFE_EXT = {".c", ".cpp", ".h", ".hpp", ".ino", ".py", ".js", ".cjs", ".mjs", ".jsx", ".json", ".css", ".html", ".toml", ".webmanifest"}


def run(*cmd, capture=False, **kwargs):
    return subprocess.run(cmd, check=True, text=True, stdout=subprocess.PIPE if capture else None, **kwargs)


def git(*args):
    return run("git", *args, capture=True).stdout.strip()


def staged_paths():
    return run("git", "diff", "--cached", "--name-only", "--no-renames", "-z", capture=True).stdout.rstrip("\0").split("\0")


def safe_path(name):
    return (name.startswith(SAFE_DIRS) and Path(name).suffix in SAFE_EXT and
            not any(x in name.lower() for x in ("/.env", "secret", "credential", "password", "token", "private_key")))


def checkpoint(allow_upload):
    branch = git("symbolic-ref", "--short", "HEAD")
    if not branch.startswith(("recovery/p4-", "release/p4-", "tooling/scanner-turn-")):
        return "Skipped: not a scanner work branch."
    if git("remote", "get-url", "--push", "origin") != ORIGIN:
        raise RuntimeError("Unexpected GitHub destination.")
    lockpath = Path(git("rev-parse", "--path-format=absolute", "--git-common-dir")) / "turn-release.lock"
    with lockpath.open("a") as lock:
        # The hook launches a detached worker. Wait for Git work briefly rather
        # than losing an overlapping turn. Builds never hold this lock.
        fcntl.flock(lock, fcntl.LOCK_EX)
        paths = [p for p in staged_paths() if p]
        if paths:
            if not all(safe_path(p) for p in paths):
                raise RuntimeError("Staged files include paths outside the hook source allowlist; nothing committed.")
            run("git", "diff", "--cached", "--check")
            # Do not collect unstaged/untracked files or other collaborators' edits.
            run("git", "commit", "-m", "Checkpoint reviewed scanner changes")
        commit = git("rev-parse", "HEAD")
        ref = "refs/heads/" + branch
        env = dict(os.environ, GIT_TERMINAL_PROMPT="0", GIT_SSH_COMMAND="ssh -oBatchMode=yes")
        # This stage never contacts the ESP, even if a prior OTA is pending.
        published = False
        try:
            def is_published():
                actual = run("git", "ls-remote", "--refs", "origin", ref, capture=True,
                             timeout=30, env=env).stdout.split()
                return bool(actual and actual[0] == commit)
            published = is_published()
            if not published:
                run("git", "push", "origin", commit + ":" + ref, timeout=90, env=env)
                published = is_published()
        except subprocess.SubprocessError:
            pass
        if published:
            print("GitHub checkpoint verified: " + commit, flush=True)
        else:
            # ML4 has the existing authenticated GitHub SSH session and pulls
            # only this explicit commit/branch request over its pinned HA SSH.
            queue = lockpath.parent / "turn-push"
            queue.mkdir(mode=0o700, exist_ok=True)
            request = queue / (hashlib.sha256(ref.encode()).hexdigest() + ".json")
            draft = request.with_suffix(".new")
            draft.write_text(json.dumps({"ref":ref, "commit":commit}) + "\n")
            draft.replace(request)
            print("GitHub push queued: " + commit, flush=True)
        if branch.startswith("tooling/"):
            return "Tooling branch: no firmware build."
    # Compile and install in a separate lane. Another Stop can commit and push
    # while this lane is occupied, even if compile or the ESP is unavailable.
    with (lockpath.parent / "turn-build.lock").open("a") as build_lock:
        fcntl.flock(build_lock, fcntl.LOCK_EX)
        release_dir = Path.home() / "sprinter-turn-releases" / commit
        release_dir.mkdir(mode=0o700, parents=True, exist_ok=True)
        app, bundle = build(commit, release_dir)
        if not published:
            return "Build preserved; GitHub verification pending."
        if not allow_upload:
            return "Build preserved; no deployment on this run."
        proof = release_dir / "approved.json"
        if not proof.is_file():
            return "Build preserved; not yet qualified for automatic installation."
        if git("symbolic-ref", "--short", "HEAD") != branch or git("rev-parse", ref) != commit:
            return "Build preserved; a newer checkout superseded installation."
        return deploy(app, bundle, json.loads(proof.read_text()), release_dir)



def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def validate_bundle(app, bundle):
    """Verify the local flash/SD pair with no scanner access."""
    from provision_sd import FILES
    with zipfile.ZipFile(bundle) as z:
        names = z.namelist()
        if names != list(dict.fromkeys(names)) or "www/manifest.json" not in names:
            raise RuntimeError("Invalid assets archive.")
        assets = {n:z.read(n) for n in names}
    sd = json.loads(assets.pop("www/manifest.json"))
    target = sd.get("version")
    if not isinstance(target, str) or not re.fullmatch(r"[A-Za-z0-9.-]+", target):
        raise RuntimeError("Release bundle lacks a valid firmware version.")
    if set(assets) != set(sd["sha256"]) or any(
        not re.fullmatch(r"www/[A-Za-z0-9_.-]+", n) or hashlib.sha256(v).hexdigest() != sd["sha256"][n]
        for n, v in assets.items()
    ):
        raise RuntimeError("Release assets do not match manifest hashes.")
    if set(assets) != set(FILES[:-1]) | set(FLASH_TEST_ASSETS):
        raise RuntimeError("Release bundle does not match the SD and flash asset contract.")
    binary = app.read_bytes()
    for name in FLASH_TEST_ASSETS:
        if not assets[name] or assets[name] not in binary:
            raise RuntimeError(f"{name}: packaged Tests asset is not in the firmware.")
    return target, assets


def build_web(source):
    # Each immutable release holds its own extracted build tree. Only clean
    # dependencies created by this build, never the checkout or project cache.
    # design/pi-health-preview builds the shared chart runtime; web/ builds the
    # embedded AntLink app (firmware/t1n_obd/webapp_generated.h).
    for folder, script in (("design/pi-health-preview", "design/pi-health-preview/build-live.mjs"), ("web", "web/build.mjs")):
        project = source / folder
        if project.resolve() != project.absolute():
            raise RuntimeError("Unexpected symlink in release Web build path.")
        dependencies = project / "node_modules"
        if dependencies.is_symlink():
            raise RuntimeError("Unexpected symlink for release Web dependencies.")
        created_here = not dependencies.exists()
        try:
            run("npm", "ci", "--include=dev", "--prefix", folder, cwd=source, timeout=240)
            run("node", script, cwd=source, timeout=180)
        finally:
            if created_here and dependencies.is_dir() and dependencies.resolve() == dependencies.absolute():
                try:
                    shutil.rmtree(dependencies)
                except OSError as exc:
                    print(f"Could not clean temporary Web dependencies: {exc}", file=sys.stderr)


def build(commit, out):
    source, archive = out / "source", out / "source.tar"
    app, bundle = out / "build/t1n_obd.ino.bin", out / "web.zip"
    manifest = out / "build.json"
    if manifest.is_file() and app.is_file() and bundle.is_file() and archive.is_file():
        m = json.loads(manifest.read_text())
        if (m["commit"], m["app"], m["web"], m["source"]) == (commit, digest(app), digest(bundle), digest(archive)):
            validate_bundle(app, bundle)
            return app, bundle
    source.mkdir(exist_ok=True)
    with archive.open("wb") as stream:
        subprocess.run(["git", "archive", commit], stdout=stream, check=True)
    run("tar", "-xf", str(archive), "-C", str(source))
    build_web(source)
    run(sys.executable, "scripts/build_p4.py", "--build-path", str(app.parent),
        "--assets-zip", str(bundle), cwd=source, timeout=1200)
    validate_bundle(app, bundle)
    result = {"commit": commit, "app": digest(app), "web": digest(bundle), "source": digest(archive)}
    tmp = out / "build.json.tmp"
    tmp.write_text(json.dumps(result, indent=2) + "\n")
    tmp.replace(manifest)
    return app, bundle


def deploy(app, bundle, proof, out):
    # Existing updater and SD readback helpers are reused. A release proof is
    # written only after feature, profile and rollback checks, never by Stop.
    from provision_sd import FILES, request, upload
    if (out / "installed.json").is_file():
        return "Release already verified on this device."
    if (proof.get("commit"), proof.get("app"), proof.get("web")) != (out.name, digest(app), digest(bundle)):
        raise RuntimeError("Release qualification does not match this build.")
    if proof.get("profile") != "rewired-abs23-touch-polled-audio-i2c1":
        raise RuntimeError("Release profile mismatch.")
    if not re.fullmatch(r"[A-Za-z0-9.-]+", proof.get("from", "")):
        raise RuntimeError("Release proof lacks the expected installed version.")
    def get(path):
        return json.loads(run("curl", "--noproxy", "*", "-fsS", "--max-time", "3", SCANNER+path,
                              capture=True, stderr=subprocess.DEVNULL).stdout)
    target, assets = validate_bundle(app, bundle)
    if target == proof["from"] or target != proof.get("version"):
        raise RuntimeError("Release needs a unique target firmware version.")
    try:
        status = get("/api/status")
        display = get("/api/display/status")
    except (subprocess.SubprocessError, ValueError):
        return "ESP offline/unreachable; build and GitHub commit are preserved."
    if not display.get("uiReady") or status.get("firmware") not in (proof["from"], target):
        return "Device identity or current version did not match; not uploaded."
    if any(status.get(k) for k in ("connected", "busy", "polling")):
        return "Scanner is busy; upload deferred."
    pending = out / "ota-attempted"
    if status["firmware"] != target:
        if pending.exists():
            return "Previous OTA was attempted; verify device state before retrying."
        pending.write_text(str(time.time()))
        try:
            run("curl", "--noproxy", "*", "-fsS", "--max-time", "90", "-F",
                "file=@" + str(app), SCANNER+"/api/update")
        except subprocess.SubprocessError:
            # A response can be lost during reboot; never resend blindly.
            pass
        for _ in range(15):
            time.sleep(2)
            try:
                status = get("/api/status")
                if status.get("firmware") == target and get("/api/display/status").get("uiReady"):
                    break
            except (subprocess.SubprocessError, ValueError):
                pass
        else:
            return "OTA attempt not verified; no automatic retry."
    if any(status.get(k) for k in ("connected", "busy", "polling")):
        return "ESP firmware verified; SD asset sync deferred while scanner is busy."
    # This content is compiled into the image. The SD endpoint intentionally
    # rejects these names; writing them there cannot update the active routes.
    for n in FLASH_TEST_ASSETS:
        if hashlib.sha256(request(SCANNER, n.removeprefix("www"), timeout=5)).digest() != hashlib.sha256(assets[n]).digest():
            raise RuntimeError(f"{n}: embedded Tests asset does not match the release.")
    if get("/api/sd/status").get("mounted"):
        with zipfile.ZipFile(bundle) as z:
            # FILES ends with the activation manifest, after verified readbacks.
            for n in FILES:
                upload(SCANNER, n.split("/")[1], z.read(n))
    (out / "installed.json").write_text(json.dumps({"version":target, "at":time.time()})+"\n")
    return "ESP firmware verified: " + target


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--hook", action="store_true")
    p.add_argument("--allow-upload", action="store_true")
    args = p.parse_args()
    if args.hook:
        # Stop expects one JSON object on stdout. A detached worker lets the
        # turn end without tying its timeout to GitHub or Arduino CLI.
        event = json.load(sys.stdin)
        if event.get("stop_hook_active"):
            print("{}")
            return
        root = git("rev-parse", "--show-toplevel")
        state = Path(git("rev-parse", "--path-format=absolute", "--git-dir"))
        with (state / "turn-release.log").open("a") as log:
            subprocess.Popen([sys.executable, str(Path(__file__).resolve()), "--allow-upload"], cwd=root,
                             stdin=subprocess.DEVNULL, stdout=log, stderr=log,
                             start_new_session=True)
        print("{}")
        return
    print(checkpoint(args.allow_upload))


if __name__ == "__main__":
    main()
