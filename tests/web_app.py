#!/usr/bin/env python3
"""AntLink web app (web/): readers, build output and firmware serving routes.

Offline only. Needs web/node_modules (cd web && npm ci). Uses the synthetic
fault reference from tests/dtc_pack.py, never the private manuals.
"""
import pathlib
import re
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
sys.path.insert(0, str(ROOT / 'tests'))
import build_dtc_pack  # noqa: E402
import dtc_pack  # noqa: E402

WEB = ROOT / 'web'
FW = ROOT / 'firmware/t1n_obd'


def run(*args):
    subprocess.run(args, cwd=ROOT, check=True)


if not (WEB / 'node_modules/esbuild').is_dir():
    sys.exit('web/node_modules missing: run  npm ci --prefix web')

# The build regenerates the sensor labels and firmware/t1n_obd/webapp_generated.h.
run('node', 'web/build.mjs')
header = (FW / 'webapp_generated.h').read_text()
paths = re.findall(r'\{"(/[^"]*)","([^"]+)","([^"]+)","(\\"[0-9a-f]{16}\\")"', header)
served = {p: (t, c) for p, t, c, _ in paths}
for path in ('/', '/sw.js', '/app.webmanifest', '/icons/icon-192.png', '/icons/icon-512.png', '/icons/apple-touch-icon.png'):
    assert path in served, path
assert served['/'][1] == 'no-cache' and served['/icons/icon-512.png'][1].startswith('public')
run('node', 'web/build.mjs', '--check')

with tempfile.TemporaryDirectory(prefix='antlink-web-') as folder:
    folder = pathlib.Path(folder)
    source = folder / 'reference'
    source.mkdir()
    dtc_pack.write_fixture(source)
    pack, _ = build_dtc_pack.build(source)
    (folder / 'pack.bin').write_bytes(pack)
    bundle = folder / 'check.mjs'
    run(str(WEB / 'node_modules/.bin/esbuild'), 'tests/web_app_check.mjs', '--bundle', '--platform=node', '--format=esm',
        '--log-level=warning', '--loader:.png=dataurl', '--outfile=' + str(bundle))
    run('node', str(bundle), str(folder / 'pack.bin'))

# Firmware: "/" is the app on the P4, the previous page stays at /classic, the
# fault library is downloadable, and large replies are sent from the loop.
setup = (FW / '90_setup.ino').read_text()
app = (FW / '42_web_app.ino').read_text()
assert 'web.on("/",HTTP_GET,webAppServeIndex);' in setup
assert 'web.on("/classic",HTTP_GET,classicPage);' in setup and 'webAppRoutes();' in setup
assert 'webAppSendTick();' in setup
assert '"/api/dtc-pack/file"' in app and 'MSG_DONTWAIT' in app and 'If-None-Match' in app
print('AntLink web app checks PASS')
