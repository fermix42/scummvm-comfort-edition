#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare original cel-change clipping with the compiled production helper.

Original $6ec8 executes; its $6f42 cel-metadata lookup is stubbed so controlled
width/height can isolate clipping. This is not view decoding or composition.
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
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7, UC_M68K_REG_PC
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, prg[28:28 + text + data])

    def metadata_stub(cpu, address, size, unused):
        sp = cpu.reg_read(UC_M68K_REG_A7)
        ret = int.from_bytes(cpu.mem_read(sp, 4), 'big')
        cpu.reg_write(UC_M68K_REG_A7, sp + 4)
        cpu.reg_write(UC_M68K_REG_PC, ret)
    u.hook_add(UC_HOOK_CODE, metadata_stub, begin=0x6f42, end=0x6f42)
    results = []
    for case in cases:
        obj = bytearray(66)
        struct.pack_into('>HH', obj, 4, case['x'], case['y'])
        struct.pack_into('>HH', obj, 0x2a, case['width'], case['height'])
        struct.pack_into('>H', obj, 0x3c, 8 if case['ignore_horizon'] else 0)
        u.mem_write(0x26000, bytes(obj))
        u.mem_write(0x8706, struct.pack('>H', case['horizon']))
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>IIH', 0x2ff00, 0x26000, 0))
        u.emu_start(0x6ec8, 0x2ff00, count=1000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
        x, y = struct.unpack('>hh', bytes(u.mem_read(0x26004, 4)))
        flags = int.from_bytes(u.mem_read(0x2603c, 2), 'big')
        results.append({'x': x, 'y': y, 'flags': flags})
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
    cases = [{'kind': 'view_clip', 'x': x, 'y': y, 'width': width, 'height': height,
              'horizon': horizon, 'ignore_horizon': ignore}
             for x, y, (width, height), horizon, ignore in itertools.product(
                 (0, 1, 100, 158, 159, 160, 255), (0, 1, 20, 35, 36, 37, 100, 167, 255),
                 ((1, 1), (10, 20), (150, 100), (160, 168)), (0, 36, 167), (0, 1))]
    expected = capture(prg, cases)
    (args.artifacts / 'original.json').write_text(json.dumps(
        {'original_interpreter_sha256': IDENTITY, 'cases': cases, 'results': expected,
         'stubbed_helpers': ['0x6f42 metadata lookup']}, indent=2) + '\n')
    if args.original_only:
        print(json.dumps({'original_cases': len(cases)}))
        return
    assert args.exe
    client = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    actual = []
    try:
        client.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(client)
        for start in range(0, len(cases), 128):
            actual.extend(client.command('agi_fixtures', cases=cases[start:start + 128])['results'])
        client.close()
    except BaseException:
        client.abort()
        raise
    assert len(actual) == len(expected) == len(cases), "Incomplete fixture response"
    comparisons = [{'input': case, 'original': wanted, 'ce': {key: got[key] for key in wanted},
                    'equal': all(got[key] == value for key, value in wanted.items())}
                   for case, wanted, got in zip(cases, expected, actual)]
    failures = [c for c in comparisons if not c['equal']]
    report = {'result': 'MISMATCH' if failures else 'PASS', 'cases': len(cases),
              'mismatches': len(failures), 'first_divergence': failures[0] if failures else None,
              'original_interpreter_sha256': IDENTITY,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'comparisons': comparisons, 'limitations': ['Original cel metadata helper stubbed',
              'Clipping and flags only; decoding, composition, collisions and motion integration not qualified']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'comparisons'}))
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
