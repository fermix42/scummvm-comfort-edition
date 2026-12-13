# SPDX-License-Identifier: GPL-3.0-or-later
"""Extract an owned Kickstart's 8-pixel font as private MacVenture runtime data.

No ROM, key, or font bytes are distributed by this tool. The output belongs in
user game data, never in ScummVM's redistributable engine-data archive.
"""
import argparse
from pathlib import Path
import struct


def extract_font(rom, key=None):
    data = rom.read_bytes()
    if data.startswith(b'AMIROMTYPE1'):
        if key is None or not key.is_file():
            raise ValueError('The encrypted ROM needs its owner-supplied key')
        secret = key.read_bytes()
        if not secret:
            raise ValueError('The ROM key is empty')
        data = bytes(value ^ secret[index % len(secret)] for index, value in enumerate(data[11:]))
    if len(data) not in (262144, 524288):
        raise ValueError('Unsupported Kickstart image size')
    base = 0x1000000 - len(data)
    candidates = []
    for offset in range(0, len(data) - 32, 2):
        fields = struct.unpack_from('>HBBHHHHBBIHIII', data, offset)
        height, style, flags, width, baseline, bold, access, lo, hi, bitmap, modulo, locations, spacing, kerning = fields
        if height != 8 or width != 8 or baseline not in (6, 7) or lo != 32 or hi != 255:
            continue
        if not (base <= bitmap < 0x1000000 and base <= locations < 0x1000000 and 0 < modulo <= 4096):
            continue
        count = hi - lo + 2
        areas = [(bitmap, modulo * height), (locations, count * 4),
                 (spacing, count * 2 if spacing else 0), (kerning, count * 2 if kerning else 0)]
        if any(size and (address < base or address + size > base + len(data)) for address, size in areas):
            continue
        body = bytearray(78) + bytearray(data[offset:offset + 32])
        struct.pack_into('>H', body, 78 + 10, 0)
        for position, (address, size) in zip((14, 20, 24, 28), areas):
            struct.pack_into('>I', body, 78 + position, len(body) if size else 0)
            if size:
                body.extend(data[address - base:address - base + size])
        candidates.append(bytes(32) + body)
    if len(candidates) != 1:
        raise ValueError('A unique bounded 8-pixel system font was not found')
    return candidates[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rom', type=Path, required=True)
    parser.add_argument('--key', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    payload = extract_font(args.rom, args.key)
    if args.output.exists():
        raise ValueError('Refusing to overwrite an existing font resource')
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(payload)
    print('Extracted owner-supplied font resource:', len(payload), 'bytes')


if __name__ == '__main__':
    main()
