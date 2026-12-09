#!/usr/bin/env python3
"""Build one matching SD UI bundle and the embedded shared-client recovery asset."""
import gzip, subprocess, sys
import argparse, hashlib, json, pathlib, re, zipfile
ROOT=pathlib.Path(__file__).resolve().parents[1]

def assets(version_override=None):
    contents={}
    for file,function,name in [('50_scanner_ui.ino','scannerPage','index.html'),('40_advanced_ui.ino','advancedPage','advanced.html')]:
        source=(ROOT/'firmware/t1n_obd'/file).read_text()
        match=re.search(r'String '+function+r'\(\)\{return R"HTML\((.*?)\)HTML";\}',source,re.S)
        if not match:raise ValueError('Missing page: '+file)
        contents['www/'+name]=match[1].encode()
    for name in ['operator-tests.json','operator-tests.js','operator-tests.css']:
        contents['www/'+name]=(ROOT/'firmware/sdcard'/name).read_bytes()
    contents['www/pi.html.gz']=gzip.compress((ROOT/'firmware/sdcard/pi_bundle.html').read_bytes(),compresslevel=9,mtime=0)
    contents['www/troubleshoot.html.gz']=gzip.compress((ROOT/'firmware/sdcard/troubleshoot_bundle.html').read_bytes(),compresslevel=9,mtime=0)
    contents['www/t1n-ui.js.gz']=gzip.compress((ROOT/'firmware/sdcard/t1n-ui.bundle.js').read_bytes(),compresslevel=9,mtime=0)
    version=version_override or re.search(r'FIRMWARE_VERSION\s*=\s*"([^"]+)"',(ROOT/'firmware/t1n_obd/t1n_obd.ino').read_text())[1]
    manifest={'version':version,'historySchema':1,'pinout':{'cs':22,'clk':18,'miso':19,'mosi':17},
              'sha256':{name:hashlib.sha256(data).hexdigest() for name,data in sorted(contents.items())}}
    contents['www/manifest.json']=(json.dumps(manifest,indent=2)+'\n').encode()
    return contents

def generate():
    subprocess.run([sys.executable,str(ROOT/'scripts/build_operator_tests.py')],check=True)
    client=(ROOT/'firmware/sdcard/t1n-data.js').read_text()
    assert ')T1NCLIENT"' not in client
    header='#pragma once\n#include <Arduino.h>\nstatic const char T1N_SHARED_CLIENT[] PROGMEM = R"T1NCLIENT('+client+')T1NCLIENT";\n'
    (ROOT/'firmware/t1n_obd/shared_client_generated.h').write_text(header)
    theme=(ROOT/'firmware/sdcard/t1n-ui.css').read_text()
    assert ')T1NTHEME"' not in theme
    (ROOT/'firmware/t1n_obd/shared_theme_generated.h').write_text(
        '#pragma once\n#include <Arduino.h>\nstatic const char T1N_SHARED_THEME[] PROGMEM = R"T1NTHEME('+theme+')T1NTHEME";\n')

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--zip',type=pathlib.Path)
    ap.add_argument('--version',help='Exact firmware version for this offline bundle manifest')
    args=ap.parse_args();generate();contents=assets(args.version)
    if args.zip:
        args.zip.parent.mkdir(parents=True,exist_ok=True)
        with zipfile.ZipFile(args.zip,'w',zipfile.ZIP_DEFLATED) as z:
            for name,data in sorted(contents.items()):z.writestr(name,data)
    print('Shared client and matching SD pages generated:',', '.join(contents))
