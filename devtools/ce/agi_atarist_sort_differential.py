#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare original signed draw-order selection with CE's production sorting."""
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
    u.mem_map(0, 0x40000)
    u.mem_write(0, prg[28:28 + text + data])
    u.reg_write(UC_M68K_REG_SR, 0x2000)
    u.mem_write(0x86fc, struct.pack('>H', 2))
    u.mem_write(0x8712, struct.pack('>II', 0x20000, 0x20100))
    results = []
    for case in cases:
        for n in range(2):
            obj = bytearray(66)
            struct.pack_into('>H', obj, 6, case['y' if n == 0 else 'y2'])
            struct.pack_into('>HH', obj, 0x3a, case['value' if n == 0 else 'value2'],
                             0x11 | (4 if case['flags'] & (1 << n) else 0))
            u.mem_write(0x20000 + 0x100 * n, bytes(obj))
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
        u.emu_start(0x13e8, 0x2ff00, count=10000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
        assert struct.unpack('>H', bytes(u.mem_read(0x90ce, 2)))[0] == 2
        ptrs = struct.unpack('>II', bytes(u.mem_read(0x9122, 8)))
        assert set(ptrs) == {0x20000, 0x20100}
        results.append([(ptr - 0x20000) // 0x100 for ptr in ptrs])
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
    cases = [dict(zip(('value', 'value2', 'flags', 'y', 'y2'), values), kind='sprite_sort')
             for values in itertools.product(range(16), range(16), range(4), (0, 12, 48, 167), (0, 12, 48, 167))]
    expected = capture(prg, cases)
    (args.artifacts / 'original.json').write_text(json.dumps({'cases': cases, 'orders': expected,
        'original_interpreter_sha256': IDENTITY, 'stubbed_helpers': []}, indent=2) + '\n')
    if args.original_only:
        print(json.dumps({'sort_cases': len(cases)}))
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
    assert len(actual) == len(expected) == len(cases)
    comparisons = [{'input': case, 'original': want, 'ce': got['order'], 'equal': want == got['order']}
                   for case, want, got in zip(cases, expected, actual)]
    failures = [item for item in comparisons if not item['equal']]
    report = {'result': 'MISMATCH' if failures else 'PASS', 'cases': len(cases), 'mismatches': len(failures),
              'first_divergence': failures[0] if failures else None, 'comparisons': comparisons,
              'original_interpreter_sha256': IDENTITY,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'limitations': ['Two eligible objects; priorities0..15, four y positions, all fixed-priority combinations',
                              'Default priority bands; stable ties included',
                              'Production entry construction and sorting; full live list filtering/publication separate']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'comparisons'}))
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
