import hashlib
import json
from pathlib import Path
import subprocess
import sys
import threading
from concurrent.futures import ThreadPoolExecutor
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import end_turn_release as release
import provision_sd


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

    def test_overlapping_stops_push_new_commit_during_slow_build(self):
        with tempfile.TemporaryDirectory() as d:
            first_build = threading.Event()
            second_push = threading.Event()
            release_build = threading.Event()
            state = {"head": "before", "remote": "before", "staged": ["firmware/t1n_obd/test.h"]}
            commits, pushes, builds = [], [], []
            def git(*args):
                if args[0] == "symbolic-ref":
                    return "recovery/p4-test"
                if args[0] == "remote":
                    return release.ORIGIN
                if args[-1] == "--git-common-dir":
                    return d
                if args in [("rev-parse", "HEAD"), ("rev-parse", "refs/heads/recovery/p4-test")]:
                    return state["head"]
                raise AssertionError(args)
            def run(*args, **kwargs):
                if args[:2] == ("git", "commit"):
                    state["head"] = "a" if not commits else "b"
                    commits.append(state["head"])
                    state["staged"] = []
                elif args[:2] == ("git", "push"):
                    state["remote"] = args[3].split(":", 1)[0]
                    pushes.append(state["remote"])
                    if state["remote"] == "b":
                        second_push.set()
                elif args[:2] == ("git", "ls-remote"):
                    return subprocess.CompletedProcess(args, 0, state["remote"] + " refs/heads/recovery/p4-test")
                else:
                    assert args[:2] == ("git", "diff"), args
                return subprocess.CompletedProcess(args, 0, "")
            def build(commit, out):
                builds.append(commit)
                if commit == "a":
                    (out / "approved.json").write_text("{}")
                    first_build.set()
                    self.assertTrue(release_build.wait(5))
                return out / "app", out / "web"
            with patch.object(release, "git", git), patch.object(release, "run", run), patch.object(release, "staged_paths", side_effect=lambda: state["staged"]), patch.object(release, "build", build), patch.object(release, "deploy") as deploy, patch.object(Path, "home", return_value=Path(d)), ThreadPoolExecutor(max_workers=2) as pool:
                first = pool.submit(release.checkpoint, True)
                try:
                    self.assertTrue(first_build.wait(5))
                    state["staged"] = ["firmware/t1n_obd/test.h"]
                    second = pool.submit(release.checkpoint, False)
                    self.assertTrue(second_push.wait(5), "Second checkpoint did not push while first build held its lock")
                    self.assertEqual(commits, ["a", "b"])
                    self.assertEqual(builds, ["a"])
                    self.assertEqual(state["remote"], "b")
                finally:
                    release_build.set()
                self.assertIn("superseded", first.result(timeout=5))
                self.assertIn("no deployment", second.result(timeout=5))
                deploy.assert_not_called()
                self.assertEqual(pushes, ["a", "b"])
                self.assertEqual(builds, ["a", "b"])

    def build_fake_candidate(self, out, extras=()):
        app, bundle = out/"app.bin", out/"web.zip"
        assets = {name:name.encode() for name in (*provision_sd.FILES[:-1], *release.FLASH_TEST_ASSETS, *extras)}
        app.write_bytes(b"mock" + b"\0".join(assets[n] for n in release.FLASH_TEST_ASSETS))
        with zipfile.ZipFile(bundle,"w") as z:
            for name, data in assets.items():
                z.writestr(name, data)
            z.writestr("www/manifest.json",json.dumps({"version":"v2","sha256":{
                name:hashlib.sha256(data).hexdigest() for name, data in assets.items()}}))
        proof = {"commit":out.name,"version":"v2","from":"v1","profile":"rewired-abs23-touch-polled-audio-i2c1","app":release.digest(app),"web":release.digest(bundle)}
        return app, bundle, proof

    def fake_installed_status(self, *args, **kwargs):
        responses = {"/api/status":{"firmware":"v2"}, "/api/display/status":{"uiReady":True},
                     "/api/sd/status":{"mounted":True}}
        assert "-F" not in args
        path = args[-1].removeprefix(release.SCANNER)
        return subprocess.CompletedProcess(args, 0, json.dumps(responses[path]))

    def test_offline_never_attempts_upload(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)
            app, bundle, proof = self.build_fake_candidate(out)
            with patch.object(release,"run",side_effect=subprocess.CalledProcessError(7,["curl"])) as curl:
                self.assertIn("offline",release.deploy(app,bundle,proof,out))
                self.assertEqual(curl.call_count,1)
                self.assertNotIn("-F", curl.call_args.args)
                self.assertFalse((out/"ota-attempted").exists())

    def test_verifies_flash_routes_and_only_writes_sd_assets(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)
            app, bundle, proof = self.build_fake_candidate(out)
            with patch.object(release,"run",side_effect=self.fake_installed_status), \
                 patch.object(provision_sd,"request",side_effect=lambda base, path, **kwargs: ("www"+path).encode()) as read, \
                 patch.object(provision_sd,"upload") as write:
                self.assertIn("verified: v2",release.deploy(app,bundle,proof,out))
                self.assertEqual([c.args[1] for c in read.call_args_list],
                                 [n.removeprefix("www") for n in release.FLASH_TEST_ASSETS])
                self.assertEqual([c.args[1] for c in write.call_args_list],
                                 [n.split("/")[1] for n in provision_sd.FILES])
                self.assertTrue((out/"installed.json").exists())

    def test_bad_flash_bytes_leave_sd_and_completion_marker_untouched(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)
            app, bundle, proof = self.build_fake_candidate(out)
            with patch.object(release,"run",side_effect=self.fake_installed_status), \
                 patch.object(provision_sd,"request",return_value=b"wrong"), \
                 patch.object(provision_sd,"upload") as write:
                with self.assertRaisesRegex(RuntimeError, "embedded Tests asset"):
                    release.deploy(app,bundle,proof,out)
                write.assert_not_called()
                self.assertFalse((out/"installed.json").exists())

    def test_unexpected_zip_asset_rejected_before_scanner_io(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)
            app, bundle, proof = self.build_fake_candidate(out, ("www/unexpected.html",))
            with patch.object(release,"run") as run:
                with self.assertRaisesRegex(RuntimeError,"asset contract"):
                    release.deploy(app,bundle,proof,out)
                run.assert_not_called()

    def test_cross_build_pair_rejected_even_when_each_hash_matches_proof(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)
            app, bundle, proof = self.build_fake_candidate(out)
            app.write_bytes(app.read_bytes().replace(b"www/operator-tests.json", b"other catalog"))
            proof["app"] = release.digest(app)
            with patch.object(release, "run", side_effect=subprocess.CalledProcessError(7, ["curl"])) as run:
                with self.assertRaisesRegex(RuntimeError, "not in the firmware"):
                    release.deploy(app, bundle, proof, out)
                run.assert_not_called()
            self.assertFalse((out/"ota-attempted").exists())

    def test_cached_pair_revalidated_without_rebuild_or_scanner_contact(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)
            app, bundle, _ = self.build_fake_candidate(out)
            (out/"build").mkdir()
            app = app.rename(out/"build/t1n_obd.ino.bin")
            archive = out/"source.tar"
            archive.write_bytes(b"mock source")
            manifest = out/"build.json"
            def cache():
                manifest.write_text(json.dumps({"commit":"mock", "app":release.digest(app),
                    "web":release.digest(bundle), "source":release.digest(archive)}))
            cache()
            with patch.object(release,"run") as run:
                self.assertEqual(release.build("mock",out),(app,bundle))
                app.write_bytes(b"other firmware")
                cache()
                with self.assertRaisesRegex(RuntimeError, "not in the firmware"):
                    release.build("mock",out)
                run.assert_not_called()

    def test_web_dependencies_cleaned_on_success_and_both_failures(self):
        for fail in (None, "npm", "node"):
            for failing in ("design/pi-health-preview", "web"):
                with self.subTest(fail=fail, project=failing), tempfile.TemporaryDirectory() as d:
                    source = Path(d).resolve() / "source"
                    projects = [source / "design/pi-health-preview", source / "web"]
                    for project in projects:
                        project.mkdir(parents=True)
                    cache = Path(d) / "outside"
                    cache.write_text("keep")
                    built = []
                    def run(*args, **kwargs):
                        self.assertEqual(kwargs["cwd"], source)
                        if args[0] == "npm":
                            project = source / args[args.index("--prefix") + 1]
                            (project / "node_modules").mkdir()
                            (project / "node_modules" / "external").symlink_to(cache)
                        else:
                            project = source / Path(args[1]).parts[0] if args[1].startswith("web/") else source / "design/pi-health-preview"
                            self.assertTrue((project / "node_modules").is_dir())
                            (project / "generated.js").write_text("bundle")
                            built.append(project)
                        if args[0] == fail and project == source / failing:
                            raise subprocess.CalledProcessError(1,args)
                    with patch.object(release,"run",side_effect=run):
                        if fail:
                            with self.assertRaises(subprocess.CalledProcessError):
                                release.build_web(source)
                        else:
                            release.build_web(source)
                            self.assertEqual(built, projects)
                    for project in projects:
                        self.assertFalse((project / "node_modules").exists())
                    self.assertEqual(cache.read_text(),"keep")

    def test_web_does_not_delete_preexisting_or_follow_linked_dependencies(self):
        with tempfile.TemporaryDirectory() as d:
            source = Path(d).resolve() / "source"
            deps = source / "design/pi-health-preview/node_modules"
            deps.mkdir(parents=True)
            with patch.object(release,"run"):
                release.build_web(source)
            self.assertTrue(deps.is_dir())
            deps.rmdir()
            outside = Path(d) / "outside"
            outside.mkdir()
            deps.symlink_to(outside, target_is_directory=True)
            with patch.object(release,"run") as run:
                with self.assertRaisesRegex(RuntimeError,"symlink"):
                    release.build_web(source)
                run.assert_not_called()
            self.assertTrue(deps.is_symlink())
            self.assertTrue(outside.is_dir())

    def test_excludes_local_private_and_generated_files(self):
        self.assertTrue(release.safe_path("firmware/t1n_obd/p4_display_test.h"))
        for name in ("notes.json","data/credentials.json","firmware/sdcard/image.bin","firmware/secret.txt"):
            self.assertFalse(release.safe_path(name))


if __name__ == "__main__":
    unittest.main()
