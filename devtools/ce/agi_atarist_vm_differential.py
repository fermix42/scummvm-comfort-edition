#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare bounded scalar VM contracts using original CPU and compiled CE.

Fixed arithmetic/assignment and comparison suites only. Command comparisons
include all 256 variable bytes; no arbitrary program is sent to CE.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game

COMMANDS = (1, 2, 3, 4, 5, 6, 7, 8, 0x3c, 0x3d, 0x3e, 0x46)


def original_cases(prg, cases):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_A0, UC_M68K_REG_D0
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, prg[28:28 + text + data])
    results = []
    for case in cases:
        result = {}
        for category, operations in (('command', COMMANDS), ('condition', range(1, 8))):
            for op in operations:
                variables = bytearray(256)
                variables[20:22] = bytes([case['value'], case['value2']])
                u.mem_write(0x8485, bytes(variables))
                u.reg_write(UC_M68K_REG_SR, 0x2000)
                u.reg_write(UC_M68K_REG_A7, 0x30000)
                if category == 'command':
                    operand = case['value2'] if op in (3, 5, 7) else 21
                    program = bytes([op, 20] + ([operand] if op in (3, 4, 5, 6, 7, 8, 0x46) else []) + [0])
                    u.mem_write(0x28000, program)
                    u.mem_write(0x30000, struct.pack('>II', 0x2ff00, 0x28000))
                    start = 0x4c
                else:
                    operands = bytes([20] if op == 7 else [20, case['value2'] if op in (1, 3, 5) else 21])
                    u.mem_write(0x28000, operands)
                    u.reg_write(UC_M68K_REG_A0, 0x28000)
                    u.reg_write(UC_M68K_REG_D0, op)
                    u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
                    start = 0x1e20
                u.emu_start(start, 0x2ff00, count=10000)
                assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
                result[f'{category}_{op:02x}'] = (bytes(u.mem_read(0x8485, 256)).hex() if category == 'command'
                                                  else bool(u.reg_read(UC_M68K_REG_D0) & 1))
        results.append(result)
    return results


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'interpreter', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    pairs = {(value, 0) for value in range(256)}
    pairs.update((a, b) for a in (0, 1, 2, 20, 21, 127, 128, 249, 250, 251, 254, 255)
                 for b in (0, 1, 2, 20, 21, 127, 128, 249, 250, 251, 254, 255))
    cases = [{'kind': 'scalar_vm', 'value': a, 'value2': b} for a, b in sorted(pairs)]
    expected = original_cases(prg, cases)
    client = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    actual = []
    try:
        client.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(client)
        for start in range(0, len(cases), 32):
            actual.extend(client.command('agi_fixtures', cases=cases[start:start + 32])['results'])
        client.close()
    except BaseException:
        client.abort()
        raise
    assert len(actual) == len(expected) == len(cases), "Incomplete fixture response"
    comparisons = []
    for case, wanted, got in zip(cases, expected, actual):
        for contract, value in wanted.items():
            comparisons.append({'input': case, 'contract': contract, 'original': value,
                                'ce': got[contract], 'equal': value == got[contract]})
    failures = [c for c in comparisons if not c['equal']]
    report = {'result': 'MISMATCH' if failures else 'PASS', 'cases': len(cases),
              'contracts_per_case': 19, 'comparisons': comparisons,
              'mismatches': len(failures), 'first_divergence': failures[0] if failures else None,
              'original_interpreter_sha256': IDENTITY,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'limitations': ['Fixed operands 20/21; indirect destinations cover all bytes with selected source alias cases',
                              'Full variable state for commands; condition return value only',
                              'Does not qualify script decoding, control flow or scheduling']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'comparisons'}))
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
