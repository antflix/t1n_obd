#!/usr/bin/env python3
"""Upload imported guide JSON through existing SD asset upload/readback checks."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import provision_sd


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--base',required=True)
    ap.add_argument('--folder',required=True,type=Path)
    args=ap.parse_args()
    files=sorted(p for p in args.folder.iterdir() if re.fullmatch(r'dtc-(?:library|library-(?:cr2|cr3|egs|ewm|abs|esp|airbag|alarm|ki|radio|park|wsp|zv|hzr|zhe|zuh)|guide-(?:cr2|cr3|egs|ewm|abs|esp|airbag|alarm|ki|radio|park|wsp|zv|hzr|zhe|zuh)-(?:[PCBU][0-9A-F]{4}|N[0-9A-F]{4}|[0-9A-F]{1,5})|catalog-(?:cr2|cr3|egs|ewm|abs|esp|airbag|alarm|ki|radio|park|wsp|zv|hzr|zhe|zuh)|[a-f0-9]{16})\.json',p.name))
    if not files:raise SystemExit('No imported guide files')
    # Procedures first, per-module indexes next, library directory last.
    files.sort(key=lambda p: (2 if p.name=='dtc-library.json' else 0 if re.fullmatch(r'dtc-[a-f0-9]{16}\.json',p.name) else 1,p.name))
    for p in files:
        body=p.read_bytes()
        if len(body)>131072:raise SystemExit('Guide exceeds size bound: '+p.name)
        data=json.loads(body)
        if data.get('schemaVersion')!=(1 if p.name.startswith('dtc-catalog-') else 3):raise SystemExit('Invalid guide schema: '+p.name)
        if re.fullmatch(r'dtc-[a-f0-9]{16}\.json',p.name) and hashlib.sha256(body).hexdigest()[:16]!=p.name[4:20]:raise SystemExit('Guide checksum differs from filename: '+p.name)
    for p in files:
        status=json.loads(provision_sd.request(args.base,'/api/status'))
        if status['connected'] or status['busy'] or status['polling']:raise SystemExit('Active diagnostics: guide upload stopped without pausing monitoring')
        provision_sd.upload(args.base,p.name,p.read_bytes())
    print('Verified guide assets:',len(files))


if __name__=='__main__':main()
