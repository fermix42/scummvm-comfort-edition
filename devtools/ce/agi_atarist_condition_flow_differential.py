#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare fixed IF expressions and next-PC positions with original execution."""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game

PATTERNS = (
    [1, 20, 0], [253, 1, 20, 0], [253, 253, 1, 20, 0],
    [253, 253, 253, 1, 20, 0], [2, 20, 21, 3, 20, 250],
    [252, 1, 20, 0, 2, 20, 21, 252],
    [252, 253, 1, 20, 0, 3, 20, 250, 252, 6, 20, 21],
    [252, 252], [252, 1, 20, 0, 252, 252, 2, 20, 21, 252],
    [253, 252, 1, 20, 0, 2, 20, 21, 252],
    [7, 20], [1, 20, 0, 7, 21, 4, 20, 21])
OFFSETS = (-32768, -123, -20, -2, -1, 0, 1, 3, 250, 32767)


def capture(prg, cases):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
                                   UC_M68K_REG_A7, UC_M68K_REG_A6, UC_M68K_REG_A0)
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, prg[28:28 + text + data])
    observed = {}

    def hook(cpu, address, size, context):
        if address == 0x5664:
            observed['fetches'] += 1
            if observed['fetches'] == 2:
                observed['ip'] = cpu.reg_read(UC_M68K_REG_A0) - 0x18000
                cpu.emu_stop()
        elif address == 0x56e2:
            observed['result'] = True
        elif address == 0x567a:
            observed['result'] = False
    u.hook_add(UC_HOOK_CODE, hook)
    results = []
    for case in cases:
        flows = []
        for n, pattern in enumerate(PATTERNS):
            for offset in OFFSETS:
                base = 32768 if offset < -64 else 64
                program = bytearray(65552)
                program[base:base + len(pattern) + 4] = bytes([255] + pattern + [255]) + struct.pack('<h', offset)
                u.mem_write(0x18000, bytes(program))
                variables = bytearray(256)
                variables[20:22] = bytes([case['value'], case['value2']])
                u.mem_write(0x8485, bytes(variables))
                u.mem_write(0x909a, struct.pack('>I', 0x18000 + base))
                u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
                u.reg_write(UC_M68K_REG_SR, 0x2000)
                u.reg_write(UC_M68K_REG_A7, 0x30000)
                u.reg_write(UC_M68K_REG_A6, 0)
                observed.clear()
                observed['fetches'] = 0
                u.emu_start(0x564c, 0x2ff00, count=100000)
                assert observed['fetches'] == 2 and 'result' in observed, (case, n, offset, observed)
                flows.append({'pattern': n, 'offset': offset, 'ip': observed['ip'], 'result': observed['result']})
        results.append(flows)
    return results


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('extra', 'game', 'interpreter', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    ap.add_argument('--exe', type=Path)
    ap.add_argument('--original-only', action='store_true')
    ap.add_argument('--markers', action='store_true')
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    global PATTERNS
    if args.markers:
        PATTERNS = tuple([1, 20, 0, 1, 21, v] for v in (252, 253, 254, 255)) + tuple(
            [252, 1, 20, 0, 1, 21, v, 252] for v in (252, 253, 254, 255))
    values = (0, 1, 2, 20, 21, 127, 249, 250, 251, 254, 255) + ((252, 253) if args.markers else ())
    cases = [{'kind': 'condition_markers' if args.markers else 'condition_flow', 'value': a, 'value2': b} for a in values for b in values]
    per_case = len(PATTERNS) * len(OFFSETS)
    expected = capture(prg, cases)
    (args.artifacts / 'original.json').write_text(json.dumps({'cases': cases, 'flows': expected,
        'original_interpreter_sha256': IDENTITY, 'stubbed_helpers': []}, indent=2) + '\n')
    if args.original_only:
        print(json.dumps({'original_flows': len(cases) * per_case}))
        return
    assert args.exe
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    actual = []
    try:
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        for start in range(0, len(cases), 8):
            actual.extend(c.command('agi_fixtures', cases=cases[start:start + 8])['results'])
        c.close()
    except BaseException:
        c.abort()
        raise
    assert len(actual) == len(expected) == len(cases)
    assert all(len(item['flows']) == per_case for item in actual)
    comparisons = [{'input': case, 'original': want, 'ce': got, 'equal': want == got}
                   for case, wants, result in zip(cases, expected, actual)
                   for want, got in zip(wants, result['flows'])]
    failures = [item for item in comparisons if not item['equal']]
    report = {'result': 'MISMATCH' if failures else 'PASS', 'comparisons': comparisons,
              'flow_cases': len(comparisons), 'mismatches': len(failures),
              'first_divergence': failures[0] if failures else None,
              'original_interpreter_sha256': IDENTITY,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'limitations': ['Fixed predicate programs; next instruction is observed before execution',
                              'No qualification of branch bodies, calls, returns or scheduling',
                              'Fixed marker-byte operands' if args.markers else 'Condition operands exclude reserved control marker bytes']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'comparisons'}))
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
