#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare fixed two-cel overlap and reverse background restoration."""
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
    u.reg_write(UC_M68K_REG_SR, 0x2000)

    def call(address, obj):
        u.reg_write(UC_M68K_REG_A7, 0xf0000)
        u.mem_write(0xf0000, struct.pack('>II', 0xeff00, obj))
        u.emu_start(address, 0xeff00, count=10000)
        assert u.reg_read(UC_M68K_REG_PC) == 0xeff00

    results = []
    for case in cases:
        visual = bytearray(26880)
        words = [0] * 4
        for n, color in enumerate((1, 2, 3, 4, 9, 10, 11, 12)):
            for plane in range(4):
                if color & (1 << plane):
                    words[plane] |= 3 << (14 - 2 * n)
        visual[100 * 160 + 8:100 * 160 + 16] = struct.pack('>4H', *words)
        priority = bytearray([case['flags']] * 26880)
        if case['stationary']:
            priority[101 * 160 + 8:101 * 160 + 11] = bytes([4] * 3)
        u.mem_write(0x40000, bytes(visual))
        u.mem_write(0x50000, bytes(priority))
        for n in range(2):
            cel = 0x20000 + 0x100 * n
            clear = (5 if n == 0 else 7) if case['drawn'] & (1 << n) else 0
            u.mem_write(cel, bytes([2, 1, clear, 0x51 if n == 0 else 0x71, 0x61 if n == 0 else 0x81, 0]))
            obj = bytearray(66)
            struct.pack_into('>HH', obj, 4, 8 + n, 100)
            struct.pack_into('>I', obj, 0x1a, cel)
            struct.pack_into('>I', obj, 0x22, 0x60000 + n * 0x1000)
            struct.pack_into('>H', obj, 0x3a, case['value' if n == 0 else 'value2'])
            u.mem_write(0x26000 + n * 0x100, bytes(obj))
        order = (1, 0) if case['border'] else (0, 1)
        for n in order:
            call(0x7404, 0x26000 + n * 0x100)
            call(0x758c, 0x26000 + n * 0x100)
        words = struct.unpack('>4H', bytes(u.mem_read(0x40000 + 100 * 160 + 8, 8)))
        colors = bytearray()
        for n in range(3):
            bit = 15 - n * 2
            color = sum(((word >> bit) & 1) << plane for plane, word in enumerate(words))
            assert color == sum(((word >> (bit - 1)) & 1) << plane for plane, word in enumerate(words))
            colors.append(color)
        after_priority = bytes(u.mem_read(0x50000 + 100 * 160 + 8, 3))
        for n in reversed(order):
            call(0x748c, 0x26000 + n * 0x100)
        restored = (bytes(u.mem_read(0x40000, 26880)) == bytes(visual)
                    and bytes(u.mem_read(0x50000, 26880)) == bytes(priority))
        assert restored, ('Original background restore', case)
        results.append({'visual': colors.hex(), 'priority': after_priority.hex(), 'restored': restored})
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
    cases = [dict(zip(('value', 'value2', 'flags', 'border', 'drawn', 'stationary'), values), kind='sprite_overlap')
             for values in itertools.product((0, 2, 3, 4, 14, 15), (0, 2, 3, 4, 14, 15),
                                             (0, 1, 2, 3, 4, 14, 15), range(2), range(4), range(2))]
    expected = capture(prg, cases)
    (args.artifacts / 'original.json').write_text(json.dumps({'cases': cases, 'results': expected,
        'original_interpreter_sha256': IDENTITY, 'stubbed_helpers': []}, indent=2) + '\n')
    if args.original_only:
        print(json.dumps({'overlap_cases': len(cases), 'original_restores': len(expected)}))
        return
    assert args.exe
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    actual = []
    try:
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        for start in range(0, len(cases), 64):
            actual.extend(c.command('agi_fixtures', cases=cases[start:start + 64])['results'])
        c.close()
    except BaseException:
        c.abort()
        raise
    assert len(actual) == len(expected) == len(cases)
    comparisons = [{'input': case, 'original': want, 'ce': {key: got[key] for key in want},
                    'equal': all(got[key] == value for key, value in want.items())}
                   for case, want, got in zip(cases, expected, actual)]
    failures = [item for item in comparisons if not item['equal']]
    report = {'result': 'MISMATCH' if failures else 'PASS', 'cases': len(cases), 'mismatches': len(failures),
              'first_divergence': failures[0] if failures else None, 'comparisons': comparisons,
              'original_interpreter_sha256': IDENTITY,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'limitations': ['Fixed two 2x1 cels at x8/x9,y100; specified order, not sorting',
                              'Original whole physical visual/priority buffers restored exactly',
                              'CE whole logical planes restored exactly; no live sprite-list changes',
                              'No animated movement, larger cels, clipping, display publication or list construction']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'comparisons'}))
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
