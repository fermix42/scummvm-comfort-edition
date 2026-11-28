#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Execute original 16-color sprite priority/control paths versus compiled CE.

Synthetic one-pixel RLE cel, no game-data edits or helper stubs. Compare color,
priority-plane writes and ego visibility across depth/control/bottom boundaries.
"""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import struct

from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game


def capture(prg, cases):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7, UC_M68K_REG_PC
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x100000)
    u.mem_write(0, prg[28:28 + text + data])
    u.mem_write(0x902c, struct.pack('>III', 0x40000, 0x50000, 0x50000 + 26880))
    u.mem_write(0x8d9a, struct.pack('>168H', *(160 * y for y in range(168))))
    results = []
    for case in cases:
        y = 167 if case['bottom'] else 100
        u.mem_write(0x20000, bytes([1, 1, 5 if case['transparent'] else 0, 0x51, 0]))
        obj = bytearray(66)
        struct.pack_into('>HHH', obj, 2, 0 if case['ego'] else 1, 8, y)
        struct.pack_into('>I', obj, 0x1a, 0x20000)
        struct.pack_into('>H', obj, 0x3a, case['priority'])
        u.mem_write(0x26000, bytes(obj))
        u.mem_write(0x40000 + y * 160 + 8, bytes(8))
        u.mem_write(0x50000, bytes([case['background_priority']]) * 26880)
        if y < 167 and case['solid_below'] >= 0:
            u.mem_write(0x50000 + (y + 1) * 160 + 8, bytes([case['solid_below']]))
        u.mem_write(0x848a, bytes([128]))
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0xf0000)
        u.mem_write(0xf0000, struct.pack('>II', 0xeff00, 0x26000))
        u.emu_start(0x758c, 0xeff00, count=10000)
        assert u.reg_read(UC_M68K_REG_PC) == 0xeff00
        planes = struct.unpack('>4H', bytes(u.mem_read(0x40000 + y * 160 + 8, 8)))
        color = sum(((word >> 15) & 1) << n for n, word in enumerate(planes))
        duplicate = sum(((word >> 14) & 1) << n for n, word in enumerate(planes))
        assert color == duplicate
        results.append({'visual': color, 'priority': u.mem_read(0x50000 + y * 160 + 8, 1)[0],
                        'invisible': u.mem_read(0x848a, 1)[0]})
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
    cases = [{'kind': 'sprite_priority', 'priority': priority, 'background_priority': background,
              'solid_below': below, 'bottom': bottom, 'transparent': transparent, 'ego': ego}
             for priority, background, below, bottom, transparent, ego in itertools.product(
                 range(16), range(16), (-1, 3, 4, 14, 15), (0, 1), (0, 1), (0, 1))]
    expected = capture(prg, cases)
    (args.artifacts / 'original.json').write_text(json.dumps(
        {'original_interpreter_sha256': IDENTITY, 'cases': cases, 'results': expected,
         'routines': ['0x758c'], 'stubbed_helpers': []}, indent=2) + '\n')
    if args.original_only:
        print(json.dumps({'original_cases': len(cases)}))
        return
    assert args.exe
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    actual = []
    try:
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        for start in range(0, len(cases), 128):
            actual.extend(c.command('agi_fixtures', cases=cases[start:start + 128])['results'])
        c.close()
    except BaseException:
        c.abort()
        raise
    assert len(actual) == len(expected) == len(cases), "Incomplete fixture response"
    comparisons = [{'input': case, 'original': want, 'ce': {key: got[key] for key in want},
                    'equal': all(got[key] == value for key, value in want.items())}
                   for case, want, got in zip(cases, expected, actual)]
    failures = [r for r in comparisons if not r['equal']]
    report = {'result': 'MISMATCH' if failures else 'PASS', 'cases': len(cases),
              'mismatches': len(failures), 'first_divergence': failures[0] if failures else None,
              'original_interpreter_sha256': IDENTITY,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'comparisons': comparisons,
              'limitations': ['Synthetic one-pixel cel isolates blitter priority and visibility semantics',
                              'Fixed x8/y100 or167; no full-scene sorting/overlap/restoration qualification']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'comparisons'}))
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
