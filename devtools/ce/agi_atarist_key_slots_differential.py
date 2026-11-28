#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare raw v15 across original key service, restart and cycle clearing.

Native comparison targets production named KEY/RESTART integration, not the
entire have-key predicate or keyboard event dispatcher.
"""
import argparse
import hashlib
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
    code = prg[28:28 + text + data]
    confirm = 0

    def hook(cpu, address, size, context):
        if address not in (0x570a, 0x254e, 0x2798, 0x3d3a, 0x2ea8):
            return
        sp = cpu.reg_read(UC_M68K_REG_A7)
        ret = int.from_bytes(cpu.mem_read(sp, 4), 'big')
        if address == 0x2798:
            cpu.reg_write(UC_M68K_REG_D0, confirm)
        cpu.reg_write(UC_M68K_REG_A7, sp + 4)
        cpu.reg_write(UC_M68K_REG_PC, ret)
    u.hook_add(UC_HOOK_CODE, hook)

    def call(address):
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
        u.emu_start(address, 0x2ff00, count=100000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
    results = []
    for case in cases:
        # Reset initialized globals and BSS so key echo/cursor context is cold.
        u.mem_write(0, code)
        u.mem_write(text + data, bytes(0x9400 - text - data))
        confirm = case['value2']
        u.mem_write(0x8494, bytes([case['value']]))
        u.mem_write(0x8c6c, b'\x01')
        u.mem_write(0x8fee, struct.pack('>II', 0x8f9a, 0x8fa6))
        u.mem_write(0x8f9e, struct.pack('>BBH', 1, 0, 97) + bytes(4))
        call(0x69de)
        assert bytes(u.mem_read(0x9200, 2)) == b'a\x00'
        after_key = u.mem_read(0x8494, 1)[0]
        call(0x4dce)
        after_restart = u.mem_read(0x8494, 1)[0]
        assert u.reg_read(UC_M68K_REG_D0) == confirm
        u.emu_start(0x397c, 0x398a, count=20)
        assert u.reg_read(UC_M68K_REG_PC) == 0x398a
        results.append({'after_key': after_key, 'after_restart': after_restart,
                        'after_cycle': u.mem_read(0x8494, 1)[0]})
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
    cases = [{'kind': 'key_system_slots', 'value': value, 'value2': confirm}
             for value in range(256) for confirm in range(2)]
    expected = capture(prg, cases)
    (args.artifacts / 'original.json').write_text(json.dumps({'cases': cases, 'results': expected,
        'original_interpreter_sha256': IDENTITY,
        'stubbed_helpers': ['character output570a', 'restart prompt254e', 'confirmation2798',
                            'heap arena reset3d3a', 'world/state initialization2ea8']}, indent=2) + '\n')
    if args.original_only:
        print(json.dumps({'key_restart_slot_cases': len(cases)}))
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
    report = {'result': 'MISMATCH' if failures else 'PASS', 'cases': len(cases), 'mismatches': len(failures),
              'first_divergence': failures[0] if failures else None, 'comparisons': comparisons,
              'original_interpreter_sha256': IDENTITY,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'limitations': ['Actual original key service edits input buffer from one queued ASCII key',
                              'Restart confirmation/world reset helpers stubbed; raw v15 write and cycle clear execute',
                              'CE named KEY/RESTART integration only; full have-key/event buffering remains open']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'comparisons'}))
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
