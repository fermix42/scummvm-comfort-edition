#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare preserved parsed-word spelling and unknown tokens with original CPU.

The original formatter runs; only its character-output sink is intercepted.
This does not compare character rasterization, line wrapping or command windows.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from audit_agi_atarist import IDENTITY, init_resource
from test_cli_client import Client
from test_kq2_atarist import enter_game


def capture(prg, dictionary, inputs, templates=(), multiline=False):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, prg[28:28 + text + data])
    u.mem_write(0x22000, dictionary)
    output = bytearray()

    def hook(cpu, address, size, context):
        if multiline and address in (0x6c2a, 0x4c28):
            sp = cpu.reg_read(UC_M68K_REG_A7)
            ret = struct.unpack('>I', bytes(cpu.mem_read(sp, 4)))[0]
            cpu.reg_write(UC_M68K_REG_A7, sp + 4)
            cpu.reg_write(UC_M68K_REG_PC, ret)
            return
        if address != 0x570a:
            return
        sp = cpu.reg_read(UC_M68K_REG_A7)
        ret, char = struct.unpack('>IH', bytes(cpu.mem_read(sp, 6)))
        output.append(char & 255)
        cpu.reg_write(UC_M68K_REG_A7, sp + 4)
        cpu.reg_write(UC_M68K_REG_PC, ret)
    u.hook_add(UC_HOOK_CODE, hook)
    u.reg_write(UC_M68K_REG_SR, 0x2000)
    results = []
    for value in inputs:
        output.clear()
        u.mem_write(0x8485, bytes(256))
        u.mem_write(0x9200, value.encode('ascii') + bytes(128 - len(value)))
        u.mem_write(0x91fa, struct.pack('>I', 0x22000))
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
        u.emu_start(0x4362, 0x2ff00, count=100000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
        count = u.mem_read(0x848e, 1)[0]
        assert count <= 5
        ids = list(struct.unpack('>5H', bytes(u.mem_read(0x90d6, 10))))[:count]
        words = []
        for n in range(count):
            ptr = struct.unpack('>I', bytes(u.mem_read(0x90e2 + 4 * n, 4)))[0]
            words.append(bytes(u.mem_read(ptr, 128)).split(b'\x00')[0].decode('ascii'))
        message = output.decode('ascii')
        if message:
            assert message.startswith('I don\'t understand "') and message.endswith('".\r'), message
            unknown = message[len('I don\'t understand "'):-len('".\r')]
        else:
            unknown = ''
        result = {'ids': ids, 'word_count': count, 'accepted': bool(count),
                  'words': words, 'unknown': unknown, 'original_message': message}
        if templates:
            substitutions = []
            for template in templates:
                output.clear()
                u.mem_write(0x24000, template.encode('latin1') + b'\x00' * 128)
                u.reg_write(UC_M68K_REG_A7, 0x30000)
                u.mem_write(0x30000, struct.pack('>II', 0x2ff00, 0x24000))
                u.emu_start(0x4aaa if multiline else 0x4ae0, 0x2ff00, count=1000000)
                assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
                if not multiline:
                    assert u.reg_read(UC_M68K_REG_D0) == 0, 'Fixed message must fit a single original line'
                substitutions.append(output.decode('latin1'))
            result['substitutions'] = substitutions
        results.append(result)
    return results


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('extra', 'game', 'interpreter', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    ap.add_argument('--exe', type=Path)
    ap.add_argument('--original-only', action='store_true')
    ap.add_argument('--length-boundaries', action='store_true', help='Only new original normal-prompt length boundaries through79 bytes')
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
    assert len(words) == 477
    inputs = {'quux', 'quux door', 'look quux door', 'LOOK QUUX DOOR', 'look, door',
              '  look   quux  door  ', 'look north', 'LOOK NORTH', '', '   '}
    for word in words:
        inputs.update((word, word.upper(), word.title(), 'look ' + word,
                       word + ' quux', 'QuUx ' + word, '  ' + word + '  '))
    if args.length_boundaries:
        inputs = {'x'*n for n in (37,38,39,45,78,79)}
        inputs.update((' '*79, 'the '*18+'look', 'look '*15, 'look tree door key boat '+'x'*56,
                       ' '*70+'LOOK TREE', 'look '+' '*70+'tree', 'look tree '+'the '*17, 'look tree '+'xyzzy'*13))
    inputs = sorted(value for value in inputs if len(value) <= (79 if args.length_boundaries else 38))
    expected = capture(prg, dictionary, inputs)
    (args.artifacts / 'original.json').write_text(json.dumps({'inputs': inputs, 'results': expected,
        'original_interpreter_sha256': IDENTITY,
        'stubbed_boundary': 'character output $570a only; formatter $4c52 executes'}, indent=2) + '\n')
    if args.original_only:
        print(json.dumps({'parser_text_cases': len(inputs)}))
        return
    assert args.exe
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    actual = []
    try:
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        for start in range(0, len(inputs), 128):
            actual.extend(c.command('agi_fixtures', cases=[{'kind': 'parser', 'input': text}
                          for text in inputs[start:start + 128]])['results'])
        c.close()
    except BaseException:
        c.abort()
        raise
    assert len(actual) == len(expected) == len(inputs)
    comparisons = []
    for text, want, got in zip(inputs, expected, actual):
        fields = {k: v for k, v in want.items() if k != 'original_message'}
        comparisons.append({'input': text, 'original': want, 'ce': {k: got[k] for k in fields},
                            'equal': all(got[k] == v for k, v in fields.items())})
    failures = [r for r in comparisons if not r['equal']]
    report = {'result': 'MISMATCH' if failures else 'PASS', 'cases': len(inputs), 'mismatches': len(failures),
              'first_divergence': failures[0] if failures else None, 'comparisons': comparisons,
              'original_interpreter_sha256': IDENTITY,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'limitations': ['Compare preserved parsed words/unknown token plus prior parser state',
                              'Original formatter captured; CE full message rendering/layout not compared',
                              'ASCII inputs up to79 characters in length-boundaries mode, otherwise38; initialization dictionary2/477-entry guard']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'comparisons'}))
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
