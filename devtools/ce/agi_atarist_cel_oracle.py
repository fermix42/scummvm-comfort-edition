#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Execute original view metadata and 16-color sprite blitter for every cel.

Private outputs contain original logical pixels. No OS/display helper is called
or stubbed. Tests use x=8, baseline y=100, priority=14 and flat priority 4;
both black and white backgrounds disambiguate transparent pixels.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from audit_agi_atarist import IDENTITY, resources


def capture(prg, disks, output):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7, UC_M68K_REG_PC
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x100000)
    u.mem_write(0, prg[28:28 + text + data])
    u.mem_write(0x902c, struct.pack('>III', 0x40000, 0x50000, 0x50000 + 26880))
    u.mem_write(0x8d9a, struct.pack('>168H', *(160 * y for y in range(168))))
    u.mem_write(0x8706, struct.pack('>H', 36))
    u.mem_write(0x919a, struct.pack('>I', 0x26000))

    def call(address, args):
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0xf0000)
        u.mem_write(0xf0000, struct.pack('>I', 0xeff00) + args)
        u.emu_start(address, 0xeff00, count=1000000)
        assert u.reg_read(UC_M68K_REG_PC) == 0xeff00, hex(address)

    def word(offset):
        return int.from_bytes(u.mem_read(0x26000 + offset, 2), 'big')

    result = []
    for nr, view in resources(disks, 5):
        u.mem_write(0x20000, view)
        u.mem_write(0x8732 + nr * 4, struct.pack('>I', 0x20000))
        obj = bytearray(66)
        struct.pack_into('>HHH', obj, 2, 1, 8, 100)
        struct.pack_into('>H', obj, 0x3a, 14)
        u.mem_write(0x26000, bytes(obj))
        call(0x6cb0, struct.pack('>IH', 0x26000, nr))
        entry = {'resource': nr, 'resource_sha256': hashlib.sha256(view).hexdigest(),
                 'step': word(0x2e), 'cycle': word(0x30), 'cycle_count': word(0x32), 'loops': []}
        for loop in range(word(0x10)):
            call(0x6e34, struct.pack('>IH', 0x26000, loop))
            cels = []
            for cel in range(word(0x18)):
                call(0x6f42, struct.pack('>IH', 0x26000, cel))
                width, height = word(0x2a), word(0x2c)
                assert 0 < width <= 152 and 0 < height <= 101
                record = {'cel': cel, 'width': width, 'height': height, 'backgrounds': []}
                for background in (0, 15):
                    u.mem_write(0x40000, bytes([0 if background == 0 else 255]) * 26880)
                    u.mem_write(0x50000, bytes([4]) * 26880)
                    call(0x758c, struct.pack('>I', 0x26000))
                    frame = bytes(u.mem_read(0x40000, 26880))
                    pri = bytes(u.mem_read(0x50000, 26880))
                    visual, priority = bytearray(), bytearray()
                    for y in range(101 - height, 101):
                        for x in range(8, 8 + width):
                            at = y * 160 + (x // 8) * 8
                            planes = struct.unpack_from('>4H', frame, at)
                            bit = 15 - (x % 8) * 2
                            color = sum(((plane >> bit) & 1) << i for i, plane in enumerate(planes))
                            duplicate = sum(((plane >> (bit - 1)) & 1) << i for i, plane in enumerate(planes))
                            assert color == duplicate, (nr, loop, cel, x, y)
                            visual.append(color)
                            priority.append(pri[y * 160 + x])
                    prefix = f'{nr:03}.{loop:02}.{cel:02}.{background:02}'
                    hashes = {}
                    for name, pixels in (('visual', visual), ('priority', priority)):
                        (output / f'{prefix}.{name}').write_bytes(pixels)
                        hashes[name + '_sha256'] = hashlib.sha256(pixels).hexdigest()
                    record['backgrounds'].append({'background': background, 'prefix': prefix, **hashes})
                cels.append(record)
            entry['loops'].append({'loop': loop, 'cels': cels})
        result.append(entry)
    return {'original_interpreter_sha256': IDENTITY, 'views': result,
            'routines': ['0x6cb0', '0x6e34', '0x6f42', '0x758c'], 'stubbed_helpers': [],
            'normalization': 'Read four physical ST bitplanes; assert doubled physical pixels identical; retain logical indices',
            'limitations': ['One non-ego sprite; x=8/y=100; flat priority 4 versus object priority 14',
                            'Does not qualify clipping, overlaps, sorting, control pixels, restoration or display timing']}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--interpreter', type=Path, required=True)
    ap.add_argument('--game', type=Path, required=True)
    ap.add_argument('--artifacts', type=Path, required=True)
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    disks = [(args.game / f'kq2st{n}.img').read_bytes() for n in (1, 2)]
    report = capture(prg, disks, args.artifacts)
    report['disk_sha256'] = [hashlib.sha256(d).hexdigest() for d in disks]
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({'views': len(report['views']), 'cels': sum(len(l['cels']) for v in report['views'] for l in v['loops'])}))


if __name__ == '__main__':
    main()
