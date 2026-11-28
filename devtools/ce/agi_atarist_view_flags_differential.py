#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare every cel-header flag byte using an asymmetric synthetic ST view.

Two loops share one RLE cel. Original metadata and blitter execute unchanged;
no original assets are edited and no helpers are stubbed.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game


def capture(prg):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7, UC_M68K_REG_PC
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x100000)
    u.mem_write(0, prg[28:28 + text + data])
    u.mem_write(0x902c, struct.pack('>III', 0x40000, 0x50000, 0x50000 + 26880))
    u.mem_write(0x8d9a, struct.pack('>168H', *(160 * y for y in range(168))))
    u.mem_write(0x8732, struct.pack('>I', 0x20000))
    u.mem_write(0x8706, struct.pack('>H', 36))

    def call(address, args):
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0xf0000)
        u.mem_write(0xf0000, struct.pack('>I', 0xeff00) + args)
        u.emu_start(address, 0xeff00, count=10000)
        assert u.reg_read(UC_M68K_REG_PC) == 0xeff00
    results = []
    for flags in range(256):
        u.mem_write(0x20000, bytes([1, 1, 2, 0, 0, 9, 0, 9, 0, 1, 3, 0, 2, 1, flags, 0x51, 0x61, 0]))
        obj = bytearray(66)
        struct.pack_into('>HHH', obj, 2, 1, 8, 100)
        struct.pack_into('>H', obj, 0x3a, 14)
        u.mem_write(0x26000, bytes(obj))
        call(0x6cb0, struct.pack('>IH', 0x26000, 0))
        samples = []
        for loop in range(2):
            call(0x6e34, struct.pack('>IH', 0x26000, loop))
            for background in (0, 15):
                u.mem_write(0x40000 + 100 * 160 + 8, bytes([0 if background == 0 else 255]) * 8)
                u.mem_write(0x50000 + 100 * 160 + 8, bytes([4, 4]))
                call(0x758c, struct.pack('>I', 0x26000))
                words = struct.unpack('>4H', bytes(u.mem_read(0x40000 + 100 * 160 + 8, 8)))
                visual = bytearray()
                for n in range(2):
                    bit = 15 - n * 2
                    color = sum(((word >> bit) & 1) << plane for plane, word in enumerate(words))
                    assert color == sum(((word >> (bit - 1)) & 1) << plane for plane, word in enumerate(words))
                    visual.append(color)
                samples.append({'loop': loop, 'background': background, 'visual': visual.hex(),
                                'priority': bytes(u.mem_read(0x50000 + 100 * 160 + 8, 2)).hex()})
        results.append(samples)
    return results


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('extra', 'game', 'interpreter', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    ap.add_argument('--exe', type=Path)
    ap.add_argument('--original-only', action='store_true')
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    expected = capture(prg)
    (args.artifacts / 'original.json').write_text(json.dumps(
        {'original_interpreter_sha256': IDENTITY, 'results': expected,
         'routines': ['0x6cb0', '0x6e34', '0x758c'], 'stubbed_helpers': []}, indent=2) + '\n')
    if args.original_only:
        print(json.dumps({'flag_bytes': 256, 'loop_background_cases': 1024}))
        return
    assert args.exe
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    actual = []
    try:
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        for start in range(0, 256, 64):
            actual.extend(c.command('agi_fixtures', cases=[{'kind': 'view_flags', 'flags': flag} for flag in range(start, start + 64)])['results'])
        c.close()
    except BaseException:
        c.abort()
        raise
    assert len(actual) == len(expected) == 256
    assert all(len(result['samples']) == 4 for result in actual)
    comparisons = [{'flags': flags, 'original': want, 'ce': got, 'equal': want == got}
                   for flags, (original, compiled) in enumerate(zip(expected, actual))
                   for want, got in zip(original, compiled['samples'])]
    failures = [r for r in comparisons if not r['equal']]
    report = {'result': 'MISMATCH' if failures else 'PASS', 'cases': len(comparisons),
              'mismatches': len(failures), 'first_divergence': failures[0] if failures else None,
              'original_interpreter_sha256': IDENTITY,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'comparisons': comparisons,
              'limitations': ['Synthetic asymmetric view; all header-byte values, two loops and backgrounds',
                              'No supplied KQ2 cel uses high mirror bits; full-scene composition separate']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'comparisons'}))
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
