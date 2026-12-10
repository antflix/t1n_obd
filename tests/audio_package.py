"""In-memory package fixture using the production asset function; writes nothing."""
import base64
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import sys
from unittest.mock import patch
import zipfile

ROOT = Path(__file__).resolve().parents[1]
overrides = {ROOT / 'firmware/sdcard' / name: base64.b64decode(body)
             for name, body in json.loads(sys.stdin.readline()).items()}
spec = importlib.util.spec_from_file_location('audio_package', ROOT / 'scripts/package_web.py')
package = importlib.util.module_from_spec(spec)
spec.loader.exec_module(package)
original = Path.read_bytes


def read_bytes(path):
    return overrides[path] if path in overrides else original(path)


with patch.object(Path, 'read_bytes', read_bytes):
    assets = package.assets('OFFLINE-WEB-AUDIO-FIXTURE')
manifest = json.loads(assets['www/manifest.json'])
assert all(hashlib.sha256(assets[name]).hexdigest() == digest
           for name, digest in manifest['sha256'].items())
archive = io.BytesIO()
with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED) as zipped:
    for name, data in assets.items():
        zipped.writestr(name, data)
with zipfile.ZipFile(archive) as zipped:
    result = {name: base64.b64encode(zipped.read(name)).decode() for name in zipped.namelist()}
json.dump(result, sys.stdout)
