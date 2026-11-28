#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare inventory, controller and position conditions with original CPU.

Canonical byte inventory states; signed-word positions. No keyboard event or
collision loop is exercised. Original predicates/get/drop run without stubs.
"""
import argparse
import collections
import hashlib
import itertools
import json
from pathlib import Path
import struct

from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game

RECTANGLES = ((0, 0, 159, 167), (0, 0, 255, 255), (1, 1, 254, 254),
              (0, 0, 0, 0), (255, 255, 255, 255), (10, 20, 10, 20),
              (5, 7, 15, 17), (10, 20, 9, 19), (0, 100, 159, 167),
              (150, 0, 159, 167), (200, 200, 250, 250), (0, 0, 0, 255),
              (0, 0, 255, 0), (128, 128, 255, 255), (127, 127, 128, 128))


def make_cases(groups):
    cases = []
    if 'inventory' in groups:
        cases.extend({'kind': 'inventory_conditions', 'value': loc, 'value2': room}
                     for loc, room in itertools.product(range(256), repeat=2))
        cases.extend({'kind': 'inventory_commands', 'value': loc} for loc in range(256))
    if 'controller' in groups:
        cases.extend({'kind': 'controller_condition', 'resource': slot, 'value': value}
                     for slot, value in itertools.product(range(20), range(2)))
    if 'position' in groups:
        other = (0, 1, 10, 20, 127, 128, 159, 167, 254, 255)
        pairs = {(a, b) for a in range(256) for b in other}
        pairs.update((b, a) for a in range(256) for b in other)
        words = (-32768, -257, -256, -12, -1, 0, 1, 127, 128, 159, 167, 255, 256, 257, 300, 32767)
        pairs.update(itertools.product(words, repeat=2))
        cases.extend({'kind': 'position_condition', 'x_word': x, 'y_word': y} for x, y in sorted(pairs))
    return cases


def capture(prg, cases):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7,
                                   UC_M68K_REG_PC, UC_M68K_REG_A0, UC_M68K_REG_D0)
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, prg[28:28 + text + data])
    u.mem_write(0x90fe, struct.pack('>I', 0x22000))
    u.mem_write(0x919a, struct.pack('>I', 0x20000))
    u.mem_write(0x91f8, struct.pack('>H', 1))
    u.reg_write(UC_M68K_REG_SR, 0x2000)

    def call(address):
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
        u.emu_start(address, 0x2ff00, count=10000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00

    def condition(op, operands):
        u.mem_write(0x26000, bytes(operands))
        u.reg_write(UC_M68K_REG_A0, 0x26000)
        u.reg_write(UC_M68K_REG_D0, op)
        call(0x1e20)
        assert u.reg_read(UC_M68K_REG_A0) == 0x26000 + len(operands)
        return bool(u.reg_read(UC_M68K_REG_D0) & 255)

    results = []
    for case in cases:
        kind = case['kind']
        if kind.startswith('inventory_'):
            inventory = struct.pack('>4H', 0x1234, case['value'], 0x5678, 66)
            u.mem_write(0x22000, inventory)
            u.mem_write(0x8485, bytes(256))
            u.mem_write(0x8485 + 20, bytes([case.get('value2', 0)]))
            if kind == 'inventory_conditions':
                result = {'has': condition(8, [0]), 'in_room': condition(12, [0, 20]),
                          'inventory_unchanged': bytes(u.mem_read(0x22000, 8)) == inventory}
            else:
                locations = []
                untouched = True
                for op in (0x14, 0x15):
                    u.mem_write(0x26000, bytes([op, 0, 0]))
                    u.mem_write(0x30000, struct.pack('>II', 0x2ff00, 0x26000))
                    u.reg_write(UC_M68K_REG_A7, 0x30000)
                    u.emu_start(0x4c, 0x2ff00, count=10000)
                    assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
                    after = bytes(u.mem_read(0x22000, 8))
                    locations.append(int.from_bytes(after[2:4], 'big'))
                    untouched &= after[:2] + after[4:] == inventory[:2] + inventory[4:]
                result = {'get_location': locations[0], 'drop_location': locations[1], 'others_unchanged': untouched}
        elif kind == 'controller_condition':
            u.mem_write(0x910c + case['resource'], bytes([case['value']]))
            result = {'result': condition(11, [case['resource']])}
        else:
            u.mem_write(0x20000, bytes(66))
            u.mem_write(0x20004, struct.pack('>HH', case['x_word'] & 65535, case['y_word'] & 65535))
            result = {'matches': [condition(10, [0, *rectangle]) for rectangle in RECTANGLES]}
        results.append(result)
    return results


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('extra', 'game', 'interpreter', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    ap.add_argument('--exe', type=Path)
    ap.add_argument('--original-only', action='store_true')
    ap.add_argument('--groups', default='inventory,controller,position')
    args = ap.parse_args()
    groups = set(args.groups.split(','))
    assert groups <= {'inventory', 'controller', 'position'}
    args.artifacts.mkdir(parents=True, exist_ok=False)
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    cases = make_cases(groups)
    expected = capture(prg, cases)
    counts = dict(collections.Counter(c['kind'] for c in cases))
    (args.artifacts / 'original.json').write_text(json.dumps({'cases': cases, 'results': expected,
        'rectangles': RECTANGLES, 'original_interpreter_sha256': IDENTITY, 'stubbed_helpers': []}, indent=2) + '\n')
    if args.original_only:
        print(json.dumps({'fixture_cases': len(cases), 'groups': counts}))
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
    comparisons = [{'input': case, 'original': want, 'ce': {key: got[key] for key in want},
                    'equal': all(got[key] == value for key, value in want.items())}
                   for case, want, got in zip(cases, expected, actual)]
    failures = [r for r in comparisons if not r['equal']]
    report = {'result': 'MISMATCH' if failures else 'PASS', 'fixture_cases': len(cases), 'groups': counts,
              'mismatching_fixtures': len(failures), 'first_divergence': failures[0] if failures else None,
              'comparisons': comparisons, 'original_interpreter_sha256': IDENTITY,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'limitations': ['Inventory object0, all canonical byte location/room pairs; get/drop across256 source locations',
                              'Controller slots0..19 with canonical boolean state; TTS disabled, no event dispatch',
                              'Signed-word position matrix,15 fixed rectangles; object0 only',
                              'No high-word inventory states, invalid indices, keyboard queue or collision/scheduler qualification']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'comparisons'}))
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
