import json
from pathlib import Path
import subprocess
import sys
import threading
from concurrent.futures import ThreadPoolExecutor
import tempfile
import unittest
from unittest.mock import patch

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
                return out / "app", out / "source"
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

    VERSION = "1.10.99-p4-test"

    def build_fake_candidate(self, out, catalog=b'{"tests":[]}'):
        source = out / "source"
        (source / "firmware/t1n_obd").mkdir(parents=True)
        (source / "firmware/sdcard").mkdir(parents=True)
        (source / "firmware/t1n_obd/t1n_obd.ino").write_text(
            '#if defined(CONFIG_IDF_TARGET_ESP32P4)\nstatic const char* FIRMWARE_VERSION = "%s";\n#endif\n' % self.VERSION)
        (source / release.CATALOG).write_bytes(catalog)
        app = out / "app.bin"
        app.write_bytes(b"mock\0" + self.VERSION.encode() + b"\0" + catalog)
        proof = {"commit":out.name, "version":self.VERSION, "from":"v1",
                 "profile":"r12-pcb-ign3-can28-lcdrst25-audio-i2c1", "app":release.digest(app)}
        return app, source, proof

    def fake_scanner(self, catalog='{"tests":[]}'):
        calls = []
        def run(*args, **kwargs):
            calls.append(args)
            path = args[-1].removeprefix(release.SCANNER)
            if "-F" in args:
                return subprocess.CompletedProcess(args, 0, "ok")
            body = {"/api/status": json.dumps({"firmware":self.VERSION}),
                    "/api/display/status": json.dumps({"uiReady":True}),
                    "/operator-tests.json": catalog}[path]
            return subprocess.CompletedProcess(args, 0, body)
        return run, calls

    def test_offline_never_attempts_upload(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)
            app, source, proof = self.build_fake_candidate(out)
            with patch.object(release,"run",side_effect=subprocess.CalledProcessError(7,["curl"])) as curl:
                self.assertIn("offline",release.deploy(app,source,proof,out))
                self.assertEqual(curl.call_count,1)
                self.assertNotIn("-F", curl.call_args.args)
                self.assertFalse((out/"ota-attempted").exists())

    def test_installed_release_checks_embedded_catalog(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)
            app, source, proof = self.build_fake_candidate(out)
            run, calls = self.fake_scanner()
            with patch.object(release,"run",side_effect=run):
                self.assertIn("verified: " + self.VERSION, release.deploy(app,source,proof,out))
            self.assertFalse(any("-F" in c for c in calls))
            self.assertEqual(calls[-1][-1], release.SCANNER + "/operator-tests.json")
            self.assertTrue((out/"installed.json").exists())

    def test_wrong_served_catalog_leaves_completion_marker_untouched(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)
            app, source, proof = self.build_fake_candidate(out)
            run, _ = self.fake_scanner(catalog="wrong")
            with patch.object(release,"run",side_effect=run):
                with self.assertRaisesRegex(RuntimeError, "Tests catalog"):
                    release.deploy(app,source,proof,out)
            self.assertFalse((out/"installed.json").exists())

    def test_image_from_other_source_rejected_before_scanner_io(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)
            app, source, proof = self.build_fake_candidate(out)
            (source / release.CATALOG).write_bytes(b'{"tests":[1]}')
            with patch.object(release, "run") as run:
                with self.assertRaisesRegex(RuntimeError, "not in the firmware"):
                    release.deploy(app, source, proof, out)
                run.assert_not_called()
            self.assertFalse((out/"ota-attempted").exists())

    def test_cached_build_revalidated_without_rebuild_or_scanner_contact(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)
            app, source, _ = self.build_fake_candidate(out)
            (out/"build").mkdir()
            app = app.rename(out/"build/t1n_obd.ino.bin")
            archive = out/"source.tar"
            archive.write_bytes(b"mock source")
            manifest = out/"build.json"
            def cache():
                manifest.write_text(json.dumps({"commit":"mock", "app":release.digest(app),
                    "source":release.digest(archive)}))
            cache()
            with patch.object(release,"run") as run:
                self.assertEqual(release.build("mock",out),(app,source))
                app.write_bytes(b"other firmware")
                cache()
                with self.assertRaisesRegex(RuntimeError, "not in the firmware"):
                    release.build("mock",out)
                run.assert_not_called()

    def test_web_dependencies_cleaned_on_success_and_both_failures(self):
        for fail in (None, "npm", "node"):
            with self.subTest(fail=fail), tempfile.TemporaryDirectory() as d:
                source = Path(d).resolve() / "source"
                project = source / "web"
                project.mkdir(parents=True)
                cache = Path(d) / "outside"
                cache.write_text("keep")
                built = []
                def run(*args, **kwargs):
                    self.assertEqual(kwargs["cwd"], source)
                    if args[0] == "npm":
                        (project / "node_modules").mkdir()
                        (project / "node_modules" / "external").symlink_to(cache)
                    else:
                        self.assertEqual(args[1], "web/build.mjs")
                        self.assertTrue((project / "node_modules").is_dir())
                        built.append(project)
                    if args[0] == fail:
                        raise subprocess.CalledProcessError(1,args)
                with patch.object(release,"run",side_effect=run):
                    if fail:
                        with self.assertRaises(subprocess.CalledProcessError):
                            release.build_web(source)
                    else:
                        release.build_web(source)
                        self.assertEqual(built, [project])
                self.assertFalse((project / "node_modules").exists())
                self.assertEqual(cache.read_text(),"keep")

    def test_web_does_not_delete_preexisting_or_follow_linked_dependencies(self):
        with tempfile.TemporaryDirectory() as d:
            source = Path(d).resolve() / "source"
            deps = source / "web/node_modules"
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
