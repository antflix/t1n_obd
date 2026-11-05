#!/usr/bin/env python3
"""Read-only, bounded download of ESP32 history journals for offline analysis.

Never connects an ECU, changes modes, writes SD, or resets the scanner. Downloads
64 records per GET with a short pause. Files contain vehicle data; keep private.
"""
import argparse, datetime, hashlib, json, pathlib, time, urllib.error, urllib.request


def export(base, output):
    output.mkdir(parents=True, exist_ok=True)
    manifest = {'downloadedUtc': datetime.datetime.now(datetime.timezone.utc).isoformat(), 'journals': {}}
    for tier in ['recent', '15m', 'daily']:
        data = bytearray()
        offset, total, serials = 0, None, set()
        while total is None or offset < total:
            for attempt in range(12):
                try:
                    url = base.rstrip('/') + '/api/history/export?tier=' + tier + '&offset=' + str(offset)
                    with urllib.request.urlopen(url, timeout=8) as response:
                        page, headers = response.read(2049), dict(response.headers)
                    break
                except urllib.error.HTTPError as error:
                    if error.code != 503:
                        raise
                time.sleep(.5)
            else:
                raise RuntimeError('Export remained busy; no mode changes were attempted')
            if headers.get('X-History-Format') != 'fnv1a-le32-v1':
                raise ValueError('Unsupported history record format')
            total = int(headers['X-History-Records'])
            if total > 32000 or int(headers['X-History-Offset']) != offset:
                raise ValueError('Invalid history page metadata')
            expected = min(64, total - offset)
            if len(page) != expected * 32:
                raise ValueError('Incomplete or excessive history page')
            serials.add(int(headers['X-History-Next-Serial']))
            data.extend(page)
            offset += expected
            time.sleep(.05)
        path = output / ('hist_' + tier + '.dat')
        path.write_bytes(data)
        manifest['journals'][tier] = {'path': str(path), 'records': total, 'bytes': len(data),
            'nextSerials': sorted(serials), 'stableSerial': len(serials) == 1,
            'sha256': hashlib.sha256(data).hexdigest()}
        print(tier, total, 'records;', 'stable' if len(serials) == 1 else 'changed during export')
    (output / 'journal-manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    return manifest


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base', default='http://192.168.8.111')
    parser.add_argument('--output', required=True, type=pathlib.Path)
    args = parser.parse_args()
    export(args.base, args.output)
