#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare original said conditions, wildcards and raw VM state with compiled CE."""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from audit_agi_atarist import IDENTITY
from extract_kq2_atarist import init_resource
from test_cli_client import Client
from test_kq2_atarist import enter_game


def capture(prg, dictionary, cases):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_A0, UC_M68K_REG_D0
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, prg[28:28 + text + data])
    u.mem_write(0x22000, dictionary)
    u.mem_write(0x91fa, struct.pack('>I', 0x22000))

    def unknown_display(cpu, address, size, unused):
        sp = cpu.reg_read(UC_M68K_REG_A7)
        ret = int.from_bytes(cpu.mem_read(sp, 4), 'big')
        cpu.reg_write(UC_M68K_REG_A7, sp + 4)
        cpu.reg_write(UC_M68K_REG_PC, ret)
    u.hook_add(UC_HOOK_CODE, unknown_display, begin=0x4c52, end=0x4c52)

    def call(address):
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
        u.emu_start(address, 0x2ff00, count=100000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
    results = []
    for case in cases:
        u.mem_write(0x8485, bytes(256))
        u.mem_write(0x9146, bytes(160))
        u.mem_write(0x9200, bytes(128))
        u.mem_write(0x9200, case['input'].encode('ascii') + b'\0')
        call(0x4362)
        ids = list(struct.unpack('>5H', bytes(u.mem_read(0x90d6, 10))))
        if 'word_count' in case:
            u.mem_write(0x848e, bytes([case['word_count']]))
        result = {'word_count': u.mem_read(0x848e, 1)[0], 'matches': []}
        for length, op in ((1, 0x0f), (2, 0x09), (3, 0x0d)):
            for code in range(3 ** length):
                choices, pattern = code, []
                for n in range(length):
                    choice = choices % 3
                    choices //= 3
                    pattern.append(ids[n] if choice == 0 else 1 if choice == 1 else 0xffff)
                operands = struct.pack('<' + 'H' * length, *pattern)
                u.mem_write(0x28000, operands)
                u.mem_write(0x8490, bytes([case['value']]))
                u.reg_write(UC_M68K_REG_A0, 0x28000)
                u.reg_write(UC_M68K_REG_D0, op)
                call(0x1e20)
                result['matches'].append({'length': length, 'pattern': operands.hex(),
                                          'result': bool(u.reg_read(UC_M68K_REG_D0) & 1),
                                          'accepted': u.mem_read(0x8490, 1)[0]})
        results.append(result)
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
    dictionary = init_resource((args.game / 'kq2st1.img').read_bytes(), 2, True)
    words, pos = [], 52
    while dictionary[pos] != 255:
        end = dictionary.index(0, pos)
        words.append(dictionary[pos:end].decode('ascii'))
        pos = end + 3
    assert len(words) == 477 and 'look' in words, 'Unexpected original dictionary'
    cases = []
    for text in ('', 'look', 'LOOK', 'the look', 'look tree', 'look at tree', 'open door', 'get key',
                 'look tree door', 'look tree door key boat', 'xyzzy', 'look xyzzy'):
        for value in (0, 1, 2, 128, 255):
            for count in (None, 0, 1, 5, 255):
                case = {'kind': 'said_vm', 'input': text, 'value': value}
                if count is not None:
                    case['word_count'] = count
                cases.append(case)
    expected = capture(prg, dictionary, cases)
    (args.artifacts / 'original.json').write_text(json.dumps(
        {'original_interpreter_sha256': IDENTITY, 'cases': cases, 'results': expected,
         'stubbed_helpers': ['0x4c52 unknown-word display only']}, indent=2) + '\n')
    if args.original_only:
        print(json.dumps({'fixtures': len(cases), 'condition_cases': len(cases) * 39}))
        return
    assert args.exe
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    actual = []
    try:
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        for start in range(0, len(cases), 16):
            actual.extend(c.command('agi_fixtures', cases=cases[start:start + 16])['results'])
        c.close()
    except BaseException:
        c.abort()
        raise
    assert len(actual) == len(expected) == len(cases), "Incomplete fixture response"
    comparisons = []
    for case, want, got in zip(cases, expected, actual):
        assert want['word_count'] == got['word_count']
        assert len(want['matches']) == len(got['matches']) == 39
        for original, compiled in zip(want['matches'], got['matches']):
            comparisons.append({'input': case, 'original': original, 'ce': compiled, 'equal': original == compiled})
    failures = [r for r in comparisons if not r['equal']]
    report = {'result': 'MISMATCH' if failures else 'PASS', 'fixtures': len(cases), 'cases': len(comparisons),
              'mismatches': len(failures), 'first_divergence': failures[0] if failures else None,
              'original_interpreter_sha256': IDENTITY,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'comparisons': comparisons, 'limitations': ['Original unknown-word display stubbed; parser and conditions execute',
              'Three fixed pattern lengths, exact/wildcard/mismatch combinations, selected accepted/count states',
              'Does not qualify main-loop reset/event ordering or text UI']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'comparisons'}))
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
