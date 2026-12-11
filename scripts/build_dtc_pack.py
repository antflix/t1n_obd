#!/usr/bin/env python3
"""Build the touchscreen fault-reference pack from imported DTC reference JSON.

The pack holds every module's code descriptions (catalogs), the code-indexed
troubleshooting entries, the per-module procedure libraries and every
procedure with its steps and answer routes. The firmware keeps it in internal
flash (/dtc/pack.bin) and reads it in PSRAM, so the display needs no microSD.

The source references are private and are never committed: pass --source with
an imported reference folder (dtc-catalog-*.json, dtc-guide-*.json,
dtc-library-*.json and dtc-<16 hex>.json). Optionally upload the result to a
scanner with --upload; that uses small chunks so the engine link keeps running.

Layout (little-endian, every offset relative to the start of the pack):
  header  magic "T1NDTCP1", u32 version, u32 size, u32 checksum (FNV-1a of
          everything after the header), u32 strings, u32 stringsSize,
          u32 families, u32 familyCount, u32 procedures, u32 procedureCount,
          u32 source string, u32 reserved
  family  char id[8], u32 label, u32 records, u16 recordCount, u16 guideCount,
          u32 guides, u16 libraryCount, u16 pad, u32 library          (32 bytes)
  record  char code[8], u8 subFault, u8 flags(1 = has sub-fault), u16 page,
          u32 label, u32 meaning, u32 definition, u32 notes            (28 bytes)
  guide   char code[8], u8 kind(0 none, 1 cr2-mask, 2 egs-symptom), u8 flags
          (1 verified selector, 2 needs review), u8 valueCount, u8 pad,
          u8 values[8], u16 procedure, u16 pad, u32 variant            (28 bytes)
Codes are the module's own text (P1330, 5100, N1132...), NUL padded and sorted.
  library u32 variant, u32 aliases, u16 procedure, u8 flags, u8 pad   (12 bytes)
  proc    u32 title, u32 conditions, u32 causes, u32 sourceFile, u32 sourceId,
          u32 pages, u16 entryStep, u16 stepCount, u32 steps          (32 bytes)
  step    u16 number, u8 kind(0 decision, 1 terminal), u8 status(0 ready,
          1 manual review), u32 text, u32 sourceText, u32 review, u32 pages,
          u8 choiceCount, u8 pad[3], u32 choices                      (28 bytes)
  choice  u32 label, u32 text, u16 target(0 = result), u8 unresolved, u8 pad
                                                                      (12 bytes)
Strings are NUL-terminated, deduplicated, and limited to ASCII plus the degree
sign and bullet that the dashboard fonts carry. Offset 0 of the string table is
an empty string.

Version 2 stores manual text already laid out by firmware/sdcard/dtc_text.js
(the web viewer's formatter, run through scripts/dtc_text_cli.mjs): step
text, results, conditions and causes are blocks, one per line, whose first
character is the kind (W warning, C caution, N note, A action, Q question,
V verification, G go to, D done, L field "label\x1ftext", H heading,
P paragraph, B cause). \x02 and \x03 open and close bold text. Titles and
condition names are re-cased; the step's raw sourceText is not stored.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import sys
import time

MAGIC = b'T1NDTCP1'
VERSION = 2
HEADER = struct.Struct('<8s11I')
FAMILY = struct.Struct('<8sIIHHIHHI')
RECORD = struct.Struct('<8sBBHIIII')
GUIDE = struct.Struct('<8sBBBB8sHHI')
LIBRARY = struct.Struct('<IIHBB')
PROC = struct.Struct('<IIIIIIHHI')
STEP = struct.Struct('<HBBIIIIB3xI')
CHOICE = struct.Struct('<IIHBB')
assert (FAMILY.size, RECORD.size, GUIDE.size, LIBRARY.size, PROC.size, STEP.size, CHOICE.size) == (32, 28, 28, 12, 32, 28, 12)

FAMILIES = ['cr2', 'cr3', 'egs', 'ewm', 'abs', 'esp', 'airbag', 'alarm', 'ki', 'radio', 'park', 'wsp', 'zv', 'hzr', 'zhe', 'zuh']
LABELS = {'cr2': 'Engine / CR2', 'cr3': 'Engine / CR3', 'egs': 'Transmission / EGS', 'ewm': 'Shifter / EWM',
          'abs': 'ABS brakes', 'esp': 'Stability / ESP', 'airbag': 'Airbag / SRS', 'alarm': 'Alarm / SSM',
          'ki': 'Instrument cluster', 'radio': 'Radio', 'park': 'Park assist', 'wsp': 'Immobilizer / SKREEM',
          'zv': 'Central locking / RKE', 'hzr': 'Heating & A/C', 'zhe': 'Cabin heater', 'zuh': 'Heater booster'}
CODE = re.compile(r'^[0-9A-Z]{1,7}$')
PROC_NAME = re.compile(r'^dtc-[0-9a-f]{16}\.json$')
REPLACE = {'→': '->', '←': '<-', '–': '-', '—': '-', '‘': "'", '’': "'",
           '“': '"', '”': '"', '…': '...', ' ': ' ', '≤': '<=', '≥': '>=',
           '±': '+/-', '×': 'x', '™': '(TM)', '®': '(R)', 'Ω': 'ohm', 'Ω': 'ohm',
           'µ': 'u', '·': '-', '−': '-', '•': '•', '°': '°', 'ﬁ': 'fi', 'ﬂ': 'fl'}


def ascii_text(value):
    """Dashboard fonts: printable ASCII, newline, degree sign and bullet."""
    out = []
    for ch in str(value or ''):
        if ch in REPLACE:
            out.append(REPLACE[ch])
        elif ch in '\n\x02\x03\x1f' or ' ' <= ch <= '~':
            out.append(ch)
        elif ch == '\t':
            out.append(' ')
        elif ch == '\r':
            continue
        else:
            out.append('?')
    return ''.join(out).strip()


def code_key(code):
    """Codes are matched as text; the scanner formats engine and EGS codes as P1330."""
    if not isinstance(code, str) or not CODE.match(code):
        return None
    return code.encode()


class Strings:
    def __init__(self):
        self.data = bytearray(b'\0')
        self.index = {'': 0}

    def add(self, value):
        text = ascii_text(value)
        if text not in self.index:
            self.index[text] = len(self.data)
            self.data += text.encode('utf-8') + b'\0'
        return self.index[text]


def pages_text(pages):
    return ', '.join(str(p) for p in pages or [])


class Formatter:
    """Format every manual string in one node call (firmware/sdcard/dtc_text.js)."""
    def __init__(self):
        self.requests, self.index = [], {}

    def want(self, kind, value):
        key = json.dumps([kind, value], sort_keys=True)
        if key not in self.index:
            self.index[key] = len(self.requests)
            self.requests.append([kind, value])
        return key

    def run(self):
        cli = Path(__file__).resolve().parent / 'dtc_text_cli.mjs'
        res = subprocess.run(['node', str(cli)], input=json.dumps(self.requests), capture_output=True, text=True, check=False)
        if res.returncode:
            raise SystemExit('Text formatter failed: ' + res.stderr.strip())
        out = json.loads(res.stdout)
        if len(out) != len(self.requests):
            raise SystemExit('Text formatter returned the wrong count')
        self.result = {key: out[i] for key, i in self.index.items()}

    def __getitem__(self, key):
        return self.result[key]


def load(folder):
    def read(name):
        return json.loads((folder / name).read_text())
    catalogs, guides, libraries, procedures = {}, {}, {}, {}
    for path in sorted(folder.iterdir()):
        name = path.name
        if name.startswith('dtc-catalog-'):
            data = read(name)
            if data.get('schemaVersion') != 1 or data.get('family') not in FAMILIES:
                raise SystemExit('Unexpected catalog: ' + name)
            catalogs[data['family']] = data
        elif name.startswith('dtc-guide-'):
            data = read(name)
            if data.get('schemaVersion') != 3 or data.get('family') not in FAMILIES:
                raise SystemExit('Unexpected guide index: ' + name)
            guides.setdefault(data['family'], []).append(data)
        elif name.startswith('dtc-library-'):
            data = read(name)
            if data.get('schemaVersion') != 3 or data.get('family') not in FAMILIES:
                raise SystemExit('Unexpected library: ' + name)
            libraries[data['family']] = data
        elif PROC_NAME.match(name):
            body = path.read_bytes()
            if hashlib.sha256(body).hexdigest()[:16] != name[4:20]:
                raise SystemExit('Procedure checksum differs from its name: ' + name)
            data = json.loads(body)
            if data.get('schemaVersion') != 3 or not data.get('steps'):
                raise SystemExit('Unexpected procedure: ' + name)
            procedures[name] = data
    if not catalogs:
        raise SystemExit('No catalogs in ' + str(folder))
    return catalogs, guides, libraries, procedures


def build(folder):
    catalogs, guides, libraries, procedures = load(Path(folder))
    strings = Strings()
    fmt = Formatter()

    def requests():
        for family in FAMILIES:
            for index in guides.get(family, []):
                for v in index['variants']:
                    yield 'title', v['variant']
            for v in (libraries.get(family) or {}).get('variants', []):
                yield 'title', v['variant']
                for a in v.get('aliases') or []:
                    yield 'title', a
        for p in procedures.values():
            yield 'title', p.get('title') or ''
            yield 'conditions', [p.get('conditions') or '', p.get('title') or '']
            yield 'causes', list(p.get('possibleCauses') or [])
            for s in p['steps']:
                yield 'step', s['text']
                for c in s['choices']:
                    yield 'title', c['label']
                    yield 'result', c.get('text') or ''
    for kind, value in requests():
        fmt.want(kind, value)
    fmt.run()

    def text(kind, value):
        return strings.add(fmt[fmt.want(kind, value)])
    proc_names = sorted(procedures)
    proc_index = {name: i for i, name in enumerate(proc_names)}
    if len(proc_names) > 65535:
        raise SystemExit('Too many procedures')
    stats = {'records': 0, 'guides': 0, 'library': 0, 'procedures': len(proc_names), 'steps': 0, 'choices': 0}

    families_blob, records_blob, guides_blob, library_blob = bytearray(), bytearray(), bytearray(), bytearray()
    family_rows = []
    sources = set()
    for family in FAMILIES:
        catalog = catalogs.get(family, {'records': []})
        if catalog.get('source', {}).get('title'):
            sources.add(catalog['source']['title'])
        rows = []
        for r in catalog['records']:
            code = code_key(r.get('code'))
            if code is None:
                raise SystemExit('Unexpected code in %s catalog: %r' % (family, r.get('code')))
            sub = r.get('subFault')
            has_sub = isinstance(sub, int) and 0 <= sub <= 255
            rows.append((code, sub if has_sub else 0, 1 if has_sub else 0, int(r.get('pdfPage') or 0),
                         strings.add(r.get('label')), strings.add(r.get('meaning')),
                         strings.add(r.get('definitionMeaning')), strings.add('\n'.join(r.get('notes') or []))))
        rows.sort(key=lambda row: (row[0], row[1]))
        record_offset = len(records_blob)
        for row in rows:
            records_blob += RECORD.pack(*row)
        g_rows = []
        for index in guides.get(family, []):
            code = code_key(index['code'])
            if code is None:
                raise SystemExit('Unexpected guide code: %r' % index['code'])
            for v in index['variants']:
                if v['file'] not in proc_index:
                    raise SystemExit('Guide names a missing procedure: ' + v['file'])
                sel = v.get('selector') or {}
                kind = {'cr2-mask': 1, 'egs-symptom': 2}.get(sel.get('kind'), 0)
                values = [x for x in sel.get('values') or [] if isinstance(x, int) and 0 <= x <= 255][:8]
                flags = (1 if sel.get('verified') is True and kind else 0) | (2 if v.get('issues') else 0)
                g_rows.append((code, kind, flags, bytes(values).ljust(8, b'\0'), len(values), 0,
                               proc_index[v['file']], text('title', v['variant'])))
        g_rows.sort(key=lambda row: (row[0], row[7]))
        guide_offset = len(guides_blob)
        for row in g_rows:
            guides_blob += GUIDE.pack(row[0], row[1], row[2], row[4], 0, row[3], row[6], 0, row[7])
        l_rows = []
        for v in (libraries.get(family) or {}).get('variants', []):
            if v['file'] not in proc_index:
                raise SystemExit('Library names a missing procedure: ' + v['file'])
            aliases = [fmt[fmt.want('title', a)] for a in v.get('aliases') or [] if a != v['variant']]
            l_rows.append((text('title', v['variant']), strings.add('\n'.join(aliases)), proc_index[v['file']],
                           2 if v.get('issues') else 0, 0))
        library_offset = len(library_blob)
        for row in l_rows:
            library_blob += LIBRARY.pack(*row)
        if len(rows) > 65535 or len(g_rows) > 65535 or len(l_rows) > 65535:
            raise SystemExit('Family table too large: ' + family)
        family_rows.append((family, strings.add(LABELS[family]), record_offset, len(rows), len(g_rows),
                            guide_offset, len(l_rows), library_offset))
        stats['records'] += len(rows)
        stats['guides'] += len(g_rows)
        stats['library'] += len(l_rows)

    proc_blob, step_blob, choice_blob = bytearray(), bytearray(), bytearray()
    proc_rows = []
    for name in proc_names:
        p = procedures[name]
        numbers = {s['number'] for s in p['steps']}
        if p['entryStep'] not in numbers:
            raise SystemExit('Entry step missing in ' + name)
        step_offset = len(step_blob)
        for s in p['steps']:
            choice_offset = len(choice_blob)
            for c in s['choices']:
                target = c.get('target') or 0
                if target and target not in numbers:
                    raise SystemExit('Route to a missing step in ' + name)
                choice_blob += CHOICE.pack(text('title', c['label']), text('result', c.get('text') or ''), target,
                                           1 if c.get('unresolved') else 0, 0)
                stats['choices'] += 1
            if len(s['choices']) > 16:
                raise SystemExit('Too many choices in ' + name)
            step_blob += STEP.pack(s['number'], 1 if s['kind'] == 'terminal_action' else 0,
                                   1 if s['status'] == 'manual_review' else 0, text('step', s['text']),
                                   0, strings.add(' / '.join(s.get('reviewReasons') or [])),
                                   strings.add(pages_text(s.get('sourcePages'))), len(s['choices']), choice_offset)
            stats['steps'] += 1
        src = p.get('source') or {}
        proc_rows.append((text('title', p.get('title') or ''),
                          text('conditions', [p.get('conditions') or '', p.get('title') or '']),
                          text('causes', list(p.get('possibleCauses') or [])), strings.add(src.get('file')),
                          strings.add(p.get('sourceId')), strings.add(pages_text(src.get('pages'))),
                          p['entryStep'], len(p['steps']), step_offset))

    source = strings.add(' / '.join(sorted(sources)) or 'Imported reference')
    # Assemble: header, families, records, guides, library, procedures, steps, choices, strings.
    offset = HEADER.size

    def place(blob):
        nonlocal offset
        at = offset
        offset += len(blob) + (-len(blob)) % 4
        return at

    fam_at = offset
    fam_size = FAMILY.size * len(family_rows)
    offset += fam_size
    rec_at = place(records_blob)
    gui_at = place(guides_blob)
    lib_at = place(library_blob)
    proc_at = offset
    offset += PROC.size * len(proc_rows)
    step_at = place(step_blob)
    cho_at = place(choice_blob)
    str_at = place(strings.data)
    total = offset

    for row in family_rows:
        families_blob += FAMILY.pack(row[0].encode().ljust(8, b'\0'), row[1], rec_at + row[2], row[3], row[4],
                                     gui_at + row[5], row[6], 0, lib_at + row[7])
    for row in proc_rows:
        proc_blob += PROC.pack(*row[:8], step_at + row[8])
    # Steps and choices point at absolute offsets too.
    fixed_steps = bytearray()
    for i in range(0, len(step_blob), STEP.size):
        f = list(STEP.unpack_from(step_blob, i))
        f[-1] += cho_at
        fixed_steps += STEP.pack(*f)
    out = bytearray(total)
    out[fam_at:fam_at + fam_size] = families_blob
    out[rec_at:rec_at + len(records_blob)] = records_blob
    out[gui_at:gui_at + len(guides_blob)] = guides_blob
    out[lib_at:lib_at + len(library_blob)] = library_blob
    out[proc_at:proc_at + len(proc_blob)] = proc_blob
    out[step_at:step_at + len(fixed_steps)] = fixed_steps
    out[cho_at:cho_at + len(choice_blob)] = choice_blob
    out[str_at:str_at + len(strings.data)] = strings.data
    # String fields are offsets into the string table.
    checksum = fnv1a(out[HEADER.size:])
    out[:HEADER.size] = HEADER.pack(MAGIC, VERSION, total, checksum, str_at, len(strings.data), fam_at,
                                    len(family_rows), proc_at, len(proc_rows), source, 0)
    stats['bytes'] = total
    stats['strings'] = len(strings.data)
    return bytes(out), stats


def fnv1a(data):
    h = 2166136261
    for b in data:
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h


def upload(base, pack, chunk=16384):
    """Send the pack in small requests so the scanner's main loop keeps its K-line sessions."""
    import urllib.request
    import uuid
    digest = hashlib.sha256(pack).hexdigest()

    def post(path, data=b'', content=None):
        req = urllib.request.Request(base.rstrip('/') + path, data=data, method='POST',
                                     headers={'Content-Type': content} if content else {})
        with urllib.request.urlopen(req, timeout=30) as res:
            return res.read().decode('utf-8', 'replace')

    print(post('/api/dtc-pack/begin?size=%d&sha256=%s' % (len(pack), digest)))
    for at in range(0, len(pack), chunk):
        part = pack[at:at + chunk]
        boundary = 't1n' + uuid.uuid4().hex
        body = (('--' + boundary + '\r\nContent-Disposition: form-data; name="chunk"; filename="pack.part"\r\n'
                 'Content-Type: application/octet-stream\r\n\r\n').encode() + part +
                ('\r\n--' + boundary + '--\r\n').encode())
        for attempt in range(4):
            try:
                post('/api/dtc-pack/chunk?offset=%d' % at, body, 'multipart/form-data; boundary=' + boundary)
                break
            except Exception as exc:  # retry: the scanner may be mid K-line request
                if attempt == 3:
                    raise
                print('retry', at, exc)
                time.sleep(1 + attempt)
        print('sent', at + len(part), 'of', len(pack), end='\r')
        time.sleep(0.05)
    print()
    print(post('/api/dtc-pack/commit'))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--source', required=True, type=Path, help='imported reference folder')
    ap.add_argument('--out', required=True, type=Path, help='pack file to write (keep it out of git)')
    ap.add_argument('--upload', metavar='BASE', help='scanner base URL, e.g. http://192.168.8.233')
    args = ap.parse_args()
    pack, stats = build(args.source)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(pack)
    print(json.dumps(dict(stats, sha256=hashlib.sha256(pack).hexdigest()), indent=1))
    if args.upload:
        upload(args.upload, pack)


if __name__ == '__main__':
    sys.exit(main())
