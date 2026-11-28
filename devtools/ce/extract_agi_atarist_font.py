#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Extract the audited emulator's ST 8x8 system font for private CE validation.

Supports only the supplied EmuTOS image identity. Its English RGB-low console
references bitmap $e5be0e in the recorded original-font-pointers run. This does
not identify fonts for other TOS revisions/countries. No ROM/font bytes are
bundled or published; output is the optional agi-font-atarist.bin sidecar.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

TOS_IDENTITY = '154803e3ff4851f3dc358b91b16d6b6110d187a81d8132ecb665af49878939d5'


def extract(data):
    assert hashlib.sha256(data).hexdigest() == TOS_IDENTITY, 'Unsupported TOS identity'
    base = struct.unpack_from('>I', data, 8)[0]
    header = 0x5bdb4
    assert data[header + 4:header + 19] == b'8x8 system font'
    assert struct.unpack_from('>HH', data, header + 36) == (0, 255)
    ink_width, cell_width = struct.unpack_from('>HH', data, header + 50)
    assert 0 < ink_width <= 8 and cell_width == 8
    assert struct.unpack_from('>HH', data, header + 80) == (256, 8)
    assert struct.unpack_from('>H', data, header + 66)[0] & 0x0c == 0x0c
    offsets = struct.unpack_from('>I', data, header + 72)[0] - base
    bitmap = struct.unpack_from('>I', data, header + 76)[0] - base
    assert 0 <= offsets <= len(data) - 514 and 0 <= bitmap <= len(data) - 2048
    assert struct.unpack_from('>257H', data, offsets) == tuple(n * 8 for n in range(257))
    raw = data[bitmap:bitmap + 2048]
    font = bytes(raw[row * 256 + char] for char in range(256) for row in range(8))
    return font, {'tos_sha256': TOS_IDENTITY, 'header_offset': hex(header),
                  'bitmap_offset': hex(bitmap), 'bitmap_pointer': hex(base + bitmap),
                  'font_sha256': hashlib.sha256(font).hexdigest(),
                  'layout': '256 glyphs, 8 byte rows each, MSB left',
                  'scope': 'Supplied audited English RGB-low EmuTOS console only',
                  'redistribution': 'Private validation output; no original bytes in public artifacts'}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--tos', type=Path, required=True)
    ap.add_argument('--output', type=Path, required=True)
    args = ap.parse_args()
    manifest = args.output.with_suffix(args.output.suffix + '.json')
    assert not args.output.exists() and not manifest.exists(), 'Refusing to overwrite evidence'
    font, report = extract(args.tos.read_bytes())
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(font)
    manifest.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
