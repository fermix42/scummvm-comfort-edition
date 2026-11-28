#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare original candidate-position bounds with the compiled motion helper.

Execute $3ec0 with one drawn/updating, non-animated ego: candidate coordinates
are tested without adding a step. Stub pre/post helpers and permit collision/
priority checks. This isolates clamping and border notifications, not collision.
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
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, prg[28:28 + text + data])
    u.mem_write(0x919a, struct.pack('>I', 0x26000))
    u.mem_write(0x8712, struct.pack('>I', 0x26000))
    u.mem_write(0x86fc, struct.pack('>H', 1))

    def helpers(cpu, address, size, unused):
        if address not in (0x12f6, 0x1376, 0x1d62, 0x1c10):
            return
        sp = cpu.reg_read(UC_M68K_REG_A7)
        ret = int.from_bytes(cpu.mem_read(sp, 4), 'big')
        cpu.reg_write(UC_M68K_REG_D0, 1 if address == 0x1c10 else 0)
        cpu.reg_write(UC_M68K_REG_A7, sp + 4)
        cpu.reg_write(UC_M68K_REG_PC, ret)
    u.hook_add(UC_HOOK_CODE, helpers)
    results = []
    for case in cases:
        obj = bytearray(66)
        struct.pack_into('>hh', obj, 4, case['candidate_x'], case['candidate_y'])
        struct.pack_into('>HH', obj, 0x2a, case['width'], case['height'])
        struct.pack_into('>H', obj, 0x3c, 0x11 | (8 if case['ignore_horizon'] else 0))
        u.mem_write(0x26000, bytes(obj))
        u.mem_write(0x8706, struct.pack('>H', case['horizon']))
        u.mem_write(0x8485, bytes(256))
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
        u.emu_start(0x3ec0, 0x2ff00, count=10000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
        x, y = struct.unpack('>hh', bytes(u.mem_read(0x26004, 4)))
        results.append({'x': x, 'y': y, 'border': u.mem_read(0x8488, 1)[0]})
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
    cases = [{'kind': 'motion_bounds', 'candidate_x': x, 'candidate_y': y,
              'width': width, 'height': height, 'horizon': horizon, 'ignore_horizon': ignore}
             for x, y, (width, height), horizon, ignore in itertools.product(
                 (-1, 0, 1, 110, 152, 153, 154, 158, 159, 160, 255),
                 (-1, 0, 1, 31, 32, 35, 36, 37, 100, 167, 168, 255),
                 ((1, 1), (6, 32), (49, 75)), (0, 36, 167), (0, 1))]
    expected = capture(prg, cases)
    limitations = ['Original pre/post helpers $12f6/$1376 stubbed; collision $1d62 returns false, priority $1c10 returns true',
                   'Original drawn/updating non-animated ego isolates candidate clamping; CE calls shared production helper',
                   'No collision, rollback, fixPosition, step cadence or full motion-loop equivalence claim']
    (args.artifacts / 'original.json').write_text(json.dumps(
        {'original_interpreter_sha256': IDENTITY, 'cases': cases, 'results': expected, 'limitations': limitations}, indent=2) + '\n')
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
              'comparisons': comparisons, 'limitations': limitations}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'comparisons'}))
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
