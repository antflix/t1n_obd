#!/usr/bin/env python3
"""Compare two independently acquired EDC15C6 flash reads.

These checks validate file size and repeatability only. They cannot prove the
address map, source ECU, flash completeness, or ECU-specific checksums.
"""
import argparse
import hashlib
from pathlib import Path

SIZE = 1024 * 1024


def load(path):
    data = path.read_bytes()
    return data, hashlib.sha256(data).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('first', type=Path)
    parser.add_argument('second', type=Path, help='second independent read')
    args = parser.parse_args()
    try:
        first, hash1 = load(args.first)
        second, hash2 = load(args.second)
    except OSError as exc:
        parser.exit(2, f'Unable to read file: {exc}\n')
    print(f'First:  {len(first)} bytes  SHA-256 {hash1}')
    print(f'Second: {len(second)} bytes  SHA-256 {hash2}')
    if len(first) != SIZE or len(second) != SIZE:
        print(f'FAIL: each image must be {SIZE} bytes.')
        return 1
    if first != second:
        count = sum(a != b for a, b in zip(first, second))
        print(f'FAIL: the two reads differ at {count} bytes.')
        return 1
    if first == b'\x00' * SIZE or first == b'\xff' * SIZE:
        print('FAIL: image contains only one blank-fill byte.')
        return 1
    print('PASS: expected size and the two reads match.')
    print('NOT verified: flash mapping, source ECU, or ECU-specific checksums.')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
