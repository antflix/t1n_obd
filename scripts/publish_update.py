#!/usr/bin/env python3
"""Sign a finished release build as an online update, and optionally publish it.

Reads ~/sprinter-turn-releases/<commit>/ (build.json and build/t1n_obd.ino.bin,
made by scripts/end_turn_release.py) and firmware/RELEASE_NOTES.txt at that
commit, then writes update.txt (the signed manifest the scanner fetches) and
the image under .workbench/update-publish/<version>/.

  scripts/publish_update.py                 # sign HEAD's release, write files only
  scripts/publish_update.py --upload        # also create the GitHub release

The signing key is ~/.config/t1n-update/signing_key.pem (never committed); its
public half is firmware/t1n_obd/update_public_key.h. --upload needs a GitHub
token with Contents read/write on the repository in
~/.config/t1n-update/github_token. Neither is printed.
"""
import argparse, base64, hashlib, json, pathlib, subprocess, sys, tempfile, urllib.request, urllib.error

ROOT = pathlib.Path(__file__).resolve().parents[1]
REPO = 'antflix/t1n_obd'
CONFIG = pathlib.Path.home() / '.config/t1n-update'
RELEASES = pathlib.Path.home() / 'sprinter-turn-releases'
MAX_NOTES, MAX_NOTE = 6, 120


def git(*args):
    return subprocess.run(['git', *args], cwd=ROOT, check=True, capture_output=True, text=True).stdout


def read_notes(text, version):
    """RELEASE_NOTES.txt: the version on the first line, then '- ' lines."""
    lines = [l.rstrip() for l in text.splitlines() if l.strip()]
    if not lines or lines[0].strip() != version:
        raise SystemExit('firmware/RELEASE_NOTES.txt must start with the version ' + version + ' (found ' + (lines[0] if lines else 'nothing') + ')')
    notes = []
    for l in lines[1:]:
        if not l.startswith('- '):
            raise SystemExit('Each release note line must start with "- ": ' + l)
        note = l[2:].strip()
        if not note.isascii() or any(ord(c) < 32 for c in note):
            raise SystemExit('Release notes must be plain ASCII (the scanner font has no other characters): ' + note)
        if len(note) > MAX_NOTE:
            raise SystemExit('Release note longer than %d characters: %s' % (MAX_NOTE, note))
        notes.append(note)
    if not notes or len(notes) > MAX_NOTES:
        raise SystemExit('Write 1 to %d release notes.' % MAX_NOTES)
    return notes


# Each board profile's name is compiled into its image (release_profile.h);
# a scanner refuses an update made for another board.
BOARDS = {b'r12-pcb-ign3-can28-lcdrst25-audio-i2c1': 'p4-r12', b'rewired-abs23-touch-polled-audio-i2c1': 'p4'}


def board_of(image):
    found = {board for profile, board in BOARDS.items() if profile in image}
    if len(found) != 1:
        raise SystemExit('Cannot tell which scanner board this image is for.')
    return found.pop()


def manifest_body(version, image, url, notes, board='p4'):
    lines = ['t1n-update 1', 'board ' + board, 'version ' + version, 'size %d' % len(image),
             'sha256 ' + hashlib.sha256(image).hexdigest(), 'url ' + url]
    lines += ['note ' + n for n in notes]
    return ('\n'.join(lines) + '\n').encode()


def sign(body, key):
    """ECDSA P-256 over SHA-256 of the body, DER, as the scanner's mbedtls_pk_verify expects."""
    with tempfile.NamedTemporaryFile() as f:
        f.write(body); f.flush()
        der = subprocess.run(['openssl', 'dgst', '-sha256', '-sign', str(key), f.name], check=True, capture_output=True).stdout
    return body + b'sig ' + base64.b64encode(der) + b'\n'


def verify(manifest, public_key):
    body, _, sig = manifest.rstrip(b'\n').rpartition(b'\nsig ')
    body += b'\n'
    with tempfile.TemporaryDirectory() as d:
        (pathlib.Path(d) / 'body').write_bytes(body)
        (pathlib.Path(d) / 'sig').write_bytes(base64.b64decode(sig))
        r = subprocess.run(['openssl', 'dgst', '-sha256', '-verify', str(public_key), '-signature', d + '/sig', d + '/body'], capture_output=True)
    return r.returncode == 0


def github(method, url, token, data=None, content_type='application/json'):
    req = urllib.request.Request(url, data=data, method=method, headers={
        'Authorization': 'Bearer ' + token, 'Accept': 'application/vnd.github+json',
        'X-GitHub-Api-Version': '2022-11-28', 'Content-Type': content_type, 'User-Agent': 't1n-update-publisher'})
    try:
        with urllib.request.urlopen(req, timeout=120) as r:
            return json.loads(r.read() or b'{}')
    except urllib.error.HTTPError as e:
        raise SystemExit('GitHub %s %s failed: %d %s' % (method, url.split('?')[0], e.code, e.read()[:300].decode(errors='replace')))


def upload(version, commit, notes, files):
    token_file = CONFIG / 'github_token'
    if not token_file.exists():
        raise SystemExit('No GitHub token at ' + str(token_file) + '; files were written but not published.')
    token = token_file.read_text().strip()
    tag = 'v' + version
    body = 'Online update for the T1N scanner.\n\n' + '\n'.join('- ' + n for n in notes) + '\n\nSource commit ' + commit + '.'
    # A draft until both files are attached, so a scanner never sees half a release.
    release = github('POST', 'https://api.github.com/repos/%s/releases' % REPO, token, json.dumps({
        'tag_name': tag, 'target_commitish': commit, 'name': version, 'body': body, 'draft': True}).encode())
    for path in files:
        github('POST', 'https://uploads.github.com/repos/%s/releases/%d/assets?name=%s' % (REPO, release['id'], path.name),
               token, path.read_bytes(), 'application/octet-stream')
    release = github('PATCH', 'https://api.github.com/repos/%s/releases/%d' % (REPO, release['id']), token,
                     json.dumps({'draft': False, 'make_latest': 'true'}).encode())
    return release['html_url']


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--commit', default='HEAD')
    ap.add_argument('--key', type=pathlib.Path, default=CONFIG / 'signing_key.pem')
    ap.add_argument('--url', help='Image address for the manifest (default: the GitHub release asset)')
    ap.add_argument('--out', type=pathlib.Path)
    ap.add_argument('--upload', action='store_true')
    a = ap.parse_args()
    commit = git('rev-parse', a.commit).strip()
    release = RELEASES / commit
    info = json.loads((release / 'build.json').read_text())
    image = (release / 'build/t1n_obd.ino.bin').read_bytes()
    if hashlib.sha256(image).hexdigest() != info['app']:
        raise SystemExit('The release image does not match build.json; rebuild it with scripts/end_turn_release.py.')
    version = info['version']
    if git('status', '--porcelain', '--', 'firmware/RELEASE_NOTES.txt').strip() and a.commit == 'HEAD':
        raise SystemExit('Commit firmware/RELEASE_NOTES.txt first: the published notes come from the commit.')
    notes = read_notes(git('show', commit + ':firmware/RELEASE_NOTES.txt'), version)
    name = 't1n_obd-' + version + '.bin'
    url = a.url or 'https://github.com/%s/releases/download/v%s/%s' % (REPO, version, name)
    board = board_of(image)
    manifest = sign(manifest_body(version, image, url, notes, board), a.key)
    public = ROOT / 'firmware/t1n_obd/update_public_key.h'
    pem = ''.join(l.strip().strip('"').replace('\\n', '\n') for l in public.read_text().splitlines() if l.strip().startswith('"'))
    with tempfile.NamedTemporaryFile('w', suffix='.pem') as f:
        f.write(pem); f.flush()
        if not verify(manifest, f.name):
            raise SystemExit('The signing key does not match firmware/t1n_obd/update_public_key.h.')
    out = a.out or ROOT / '.workbench/update-publish' / version
    out.mkdir(parents=True, exist_ok=True)
    (out / 'update.txt').write_bytes(manifest)
    (out / name).write_bytes(image)
    print('Signed update %s for board %s (commit %s, %d bytes) in %s' % (version, board, commit[:12], len(image), out))
    if a.upload:
        print('Published ' + upload(version, commit, notes, [out / name, out / 'update.txt']))


if __name__ == '__main__':
    main()
