#!/usr/bin/env python3
"""scripts/publish_update.py: signed manifests the scanner accepts, tampering refused (offline)."""
import importlib.util, pathlib, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('publish_update', ROOT / 'scripts/publish_update.py')
pub = importlib.util.module_from_spec(spec); spec.loader.exec_module(pub)

with tempfile.TemporaryDirectory(prefix='t1n-update-test-') as d:
    d = pathlib.Path(d)
    key, public = d / 'key.pem', d / 'public.pem'
    subprocess.run(['openssl', 'ecparam', '-name', 'prime256v1', '-genkey', '-noout', '-out', key], check=True)
    subprocess.run(['openssl', 'ec', '-in', key, '-pubout', '-out', public], check=True, capture_output=True)
    image = bytes(range(256)) * 100
    notes = pub.read_notes('1.10.83-x\n- One\n- Two\n', '1.10.83-x')
    assert notes == ['One', 'Two']
    manifest = pub.sign(pub.manifest_body('1.10.83-x', image, 'https://example.invalid/fw.bin', notes), key)
    assert pub.verify(manifest, public)
    assert b'size 25600\n' in manifest and manifest.endswith(b'\n') and manifest.count(b'\nsig ') == 1
    # Any change to the signed lines breaks the signature.
    assert not pub.verify(manifest.replace(b'note One', b'note 0ne'), public)
    assert not pub.verify(manifest.replace(b'size 25600', b'size 25601'), public)
    other = d / 'other.pem'
    subprocess.run(['openssl', 'ecparam', '-name', 'prime256v1', '-genkey', '-noout', '-out', other], check=True)
    assert not pub.verify(pub.sign(pub.manifest_body('1.10.83-x', image, 'https://x/y', notes), other), public)
    for bad in ['1.10.82-x\n- One\n', '1.10.83-x\n', '1.10.83-x\nOne\n', '1.10.83-x\n- café\n', '1.10.83-x\n' + '- n\n' * 7, '1.10.83-x\n- ' + 'x' * 121 + '\n']:
        try: pub.read_notes(bad, '1.10.83-x'); raise AssertionError('accepted ' + repr(bad))
        except SystemExit: pass
    # The board comes from the profile name compiled into the image.
    assert pub.board_of(b'x r12-pcb-ign3-can28-lcdrst25-audio-i2c1 y') == 'p4-r12'
    assert pub.board_of(b'x rewired-abs23-touch-polled-audio-i2c1 y') == 'p4'
    for bad in [b'no profile', b'r12-pcb-ign3-can28-lcdrst25-audio-i2c1 rewired-abs23-touch-polled-audio-i2c1']:
        try: pub.board_of(bad); raise AssertionError('board accepted for ' + repr(bad))
        except SystemExit: pass
    assert b'board p4-r12\n' in pub.manifest_body('1.10.83-x', image, 'https://x/y', notes, 'p4-r12')
    (d / 'update.txt').write_bytes(manifest)
    binary = d / 'self_update'
    subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-Ifirmware/t1n_obd', 'tests/self_update.cpp', '-o', binary], cwd=ROOT, check=True)
    subprocess.run([binary, d / 'update.txt'], check=True)
    # The committed notes are valid for the version being built.
    version = next(l.split('"')[1] for l in (ROOT / 'firmware/t1n_obd/t1n_obd.ino').read_text().splitlines()
                   if 'FIRMWARE_VERSION' in l and '-p4-' in l and '"' in l)
    pub.read_notes((ROOT / 'firmware/RELEASE_NOTES.txt').read_text(), version)
print('Update publishing: ECDSA signature verifies, tampering and other keys refused, notes rules, board from image PASS')
