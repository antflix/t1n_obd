import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import end_turn_release as release


class ReleaseTests(unittest.TestCase):
    def test_push_happens_before_build_failure(self):
        with tempfile.TemporaryDirectory() as d:
            log = []
            def git(*a):
                return {"symbolic-ref":"recovery/p4-test", "remote":release.ORIGIN,
                        "rev-parse":d if a[-1]=="--git-common-dir" else "abc"}[a[0]]
            def run(*a, **k):
                log.append(a)
                return subprocess.CompletedProcess(a,0,"abc refs/heads/recovery/p4-test" if any(c[:2] == ("git","push") for c in log) else "")
            def build(*a):
                self.assertTrue(any(c[:2] == ("git","push") for c in log))
                raise RuntimeError("compile failed")
            with patch.object(release, "git", git), patch.object(release,"run",run), patch.object(release,"staged_paths",return_value=[]), patch.object(release,"build",build), patch.object(Path,"home",return_value=Path(d)):
                with self.assertRaisesRegex(RuntimeError,"compile failed"):
                    release.checkpoint(True)

    def test_offline_never_attempts_upload(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)
            app, bundle = out/"app.bin", out/"web.zip"
            app.write_bytes(b"mock")
            file = "www/index.html"
            with zipfile.ZipFile(bundle,"w") as z:
                z.writestr(file,b"ok")
                z.writestr("www/manifest.json",json.dumps({"version":"v2","sha256":{file:hashlib.sha256(b"ok").hexdigest()}}))
            proof = {"commit":out.name,"version":"v2","from":"v1","profile":"rewired-abs23-touch-polled-audio-i2c1","app":release.digest(app),"web":release.digest(bundle)}
            with patch.object(release,"run",side_effect=subprocess.CalledProcessError(7,["curl"])) as curl:
                self.assertIn("offline",release.deploy(app,bundle,proof,out))
                self.assertEqual(curl.call_count,1)
                self.assertNotIn("-F", curl.call_args.args)
                self.assertFalse((out/"ota-attempted").exists())

    def test_excludes_local_private_and_generated_files(self):
        self.assertTrue(release.safe_path("firmware/t1n_obd/p4_display_test.h"))
        for name in ("notes.json","data/credentials.json","firmware/sdcard/image.bin","firmware/secret.txt"):
            self.assertFalse(release.safe_path(name))


if __name__ == "__main__":
    unittest.main()
