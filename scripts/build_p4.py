#!/usr/bin/env python3
"""Build the P4 while preserving Arduino's PSRAM, core and USB board flags."""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
FQBN = 'esp32:esp32:esp32p4:UploadSpeed=115200,PSRAM=enabled,FlashSize=32M,ChipVariant=postv3,PartitionScheme=app5M_fat24M_32MB'

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-path', type=Path, default=Path('/tmp/sprinter-operator-build'))
    parser.add_argument('--assets-zip', type=Path)
    parser.add_argument('--cli', default=shutil.which('arduino-cli') or str(Path.home()/'.cache/arduino-cli-bin/arduino-cli'))
    args = parser.parse_args()
    # Override only the compiler's extra flags. Replacing build.extra_flags drops
    # BOARD_HAS_PSRAM and Arduino's normal core/USB settings despite PSRAM=enabled.
    source = (ROOT/'firmware/t1n_obd/t1n_obd.ino').read_text()
    version = re.search(r'#if defined\(CONFIG_IDF_TARGET_ESP32P4\)\s*static const char\* FIRMWARE_VERSION\s*=\s*"([^"]+)"', source)
    if not version: raise RuntimeError('P4 firmware version not found')
    package = [sys.executable, str(ROOT/'scripts/package_web.py'), '--version', version[1]]
    if args.assets_zip: package += ['--zip', str(args.assets_zip.resolve())]
    subprocess.run(package, cwd=ROOT, check=True)
    subprocess.run([args.cli, 'compile', '--fqbn', FQBN,
                    '--build-property', 'compiler.c.extra_flags=-DLV_CONF_INCLUDE_SIMPLE',
                    '--build-property', 'compiler.cpp.extra_flags=-DLV_CONF_INCLUDE_SIMPLE',
                    '--build-path', str(args.build_path.resolve()),
                    str(ROOT/'firmware/t1n_obd')], cwd=ROOT, check=True)
    commands = json.loads((args.build_path/'compile_commands.json').read_text())
    for suffix in ('t1n_obd.ino.cpp', 'esp32-hal-psram.c', 'lv_mem.c'):
        rows = [row for row in commands if row['file'].endswith(suffix)]
        if not rows: raise RuntimeError('Missing compiled source: '+suffix)
        flags = rows[0]['arguments']
        for expected in ('-DBOARD_HAS_PSRAM', '-DLV_CONF_INCLUDE_SIMPLE'):
            if expected not in flags: raise RuntimeError(suffix+' missing '+expected)
    print('P4 board/PSRAM flags verified for sketch, core and LVGL.')

if __name__ == '__main__':
    main()
