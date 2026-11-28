#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare original M68000 execution with fixed fixtures in compiled CE.

No CE source model supplies expected outputs. Artifacts contain private game
dictionary inputs and must remain outside public commits. Original parser display
is stubbed; movement and speed CPU routines execute without helper stubs.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from audit_agi_atarist import IDENTITY, parser_contracts
from extract_kq2_atarist import init_resource
from test_cli_client import Client
from test_kq2_atarist import enter_game


def original_scalar(code, case):
    if case['kind'] == 'palette':
        words = struct.unpack_from('>16H', code, 0x8d76)
        return {'rgb3': [component for word in words for component in ((word >> 8) & 7, (word >> 4) & 7, word & 7)]}
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7, UC_M68K_REG_PC
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, code)
    u.mem_write(0x919a, struct.pack('>I', 0x26000))
    u.reg_write(UC_M68K_REG_SR, 0x2000)
    u.reg_write(UC_M68K_REG_A7, 0x30000)
    u.mem_write(0x30000, struct.pack('>II', 0x2ff00, 0x28000))
    if case['kind'] == 'move_step':
        step, value, old = case['step'], case['value'], case['old_step']
        u.mem_write(0x8485 + 20, bytes([100, 80]))
        u.mem_write(0x8485 + step, bytes([value]))
        u.mem_write(0x26042 + 0x2e, struct.pack('>H', old))
        program = bytes([0x43, 1, 20, 21, step, 22, 0])
    elif case['kind'] == 'speed':
        u.mem_write(0x8485 + 20, bytes([case['value']]))
        program = bytes([0x42, 20, 0])
    elif case['kind'] == 'room_entry':
        u.mem_write(0x8486, bytes([3]))
        u.mem_write(0x8488, bytes([case['border']]))
        for offset, field in ((4, 'x'), (6, 'y'), (0x2a, 'width')):
            u.mem_write(0x26000 + offset, struct.pack('>H', case[field]))

        def skip(cpu, address, size, unused):
            if address in (0x6770, 0x3d3a, 0x3b24, 0x6c6c, 0x5882, 0x34f6):
                sp = cpu.reg_read(UC_M68K_REG_A7)
                ret = int.from_bytes(cpu.mem_read(sp, 4), 'big')
                cpu.reg_write(UC_M68K_REG_A7, sp + 4)
                cpu.reg_write(UC_M68K_REG_PC, ret)
        u.hook_add(UC_HOOK_CODE, skip)
        program = bytes([0x0b, 7, 0])
    else:
        for obj, fields in [(0, ('x', 'y', 'width')), (1, ('x2', 'y2', 'width2'))]:
            base = 0x26000 + obj * 66
            for offset, field in zip((4, 6, 0x2a), fields):
                u.mem_write(base + offset, struct.pack('>H', case[field]))
            u.mem_write(base + 0x3c, struct.pack('>H', case['drawn']))
        program = bytes([0x4b, 0, 1, 20, 0])
    u.mem_write(0x28000, program)
    u.emu_start(0x4c, 0x2ff00, count=10000)
    assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
    if case['kind'] == 'move_step':
        return {'step': int.from_bytes(u.mem_read(0x26042 + 0x2e, 2), 'big'),
                'x': u.mem_read(0x26042 + 0x3e, 1)[0], 'y': u.mem_read(0x26042 + 0x3f, 1)[0],
                'completion': u.mem_read(0x8485 + 22, 1)[0]}
    if case['kind'] == 'speed':
        return {'value': int.from_bytes(u.mem_read(0x9198, 2), 'big')}
    if case['kind'] == 'room_entry':
        x, y = struct.unpack('>hh', bytes(u.mem_read(0x26004, 4)))
        return {'x': x, 'y': y}
    return {'value': u.mem_read(0x8485 + 20, 1)[0]}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'interpreter', 'artifacts'):
        ap.add_argument('--' + name, required=True, type=Path)
    ap.add_argument('--groups', default='move_step,parser,distance,speed')
    ap.add_argument('--extended-parser', action='store_true')
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    text, data = struct.unpack_from('>II', prg, 2)
    code = prg[28:28 + text + data]
    groups = set(args.groups.split(','))
    assert groups <= {'move_step', 'parser', 'distance', 'speed', 'room_entry', 'palette'}
    cases, expected = [], []
    if 'palette' in groups:
        case = {'kind': 'palette'}
        cases.append(case)
        expected.append(original_scalar(code, case))
    if 'move_step' in groups:
        for step in (0, 1, 4, 7, 20, 21, 22, 128, 255):
            for value in (0, 1, 7, 255):
                for old in (0, 3, 255):
                    case = {'kind': 'move_step', 'step': step, 'value': value, 'old_step': old}
                    cases.append(case)
                    expected.append(original_scalar(code, case))
    if 'distance' in groups:
        for drawn in (0, 1):
            points = ((0, 0), (0, 255), (255, 0), (255, 255), (100, 167), (159, 100))
            for x, y in points:
                for x2, y2 in points:
                    for width, width2 in ((10, 10), (1, 7), (255, 0)):
                        case = {'kind': 'distance', 'x': x, 'y': y, 'x2': x2, 'y2': y2,
                                'width': width, 'width2': width2, 'drawn': drawn}
                        cases.append(case)
                        expected.append(original_scalar(code, case))
    if 'speed' in groups:
        for value in range(256):
            case = {'kind': 'speed', 'value': value}
            cases.append(case)
            expected.append(original_scalar(code, case))
    if 'room_entry' in groups:
        for border in (0, 1, 2, 3, 4, 255):
            for width in (0, 1, 6, 80, 159, 160, 255):
                for x, y in ((0, 0), (100, 100), (255, 255)):
                    case = {'kind': 'room_entry', 'border': border, 'width': width, 'x': x, 'y': y}
                    cases.append(case)
                    expected.append(original_scalar(code, case))
    if 'parser' in groups:
        disk = (args.game / 'kq2st1.img').read_bytes()
        dictionary = init_resource(disk, 2, True)
        extra = []
        if args.extended_parser:
            pos = 52
            while dictionary[pos] != 255:
                end = dictionary.index(0, pos)
                word = dictionary[pos:end].decode('ascii')
                extra.extend((word + ' xyzzy', 'the ' + word, word + '!', word.replace(' ', '  ')))
                pos = end + 3
            extra.extend(('\tlook', 'look\t tree', 'look tree?', ' look   tree ', 'the the the the look tree'))
        # Reuse the original CPU oracle; deliberately ignore every CE-source
        # prediction in the older audit's report.
        for case in parser_contracts(code, dictionary, extra)['cases']:
            cases.append({'kind': 'parser', 'input': case['input']})
            expected.append({'ids': case['original_ids'], 'word_count': len(case['original_ids']),
                             'accepted': bool(case['original_ids'])})
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    actual = []
    try:
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        assert not c.command('agi_fixtures', cases=[{'kind': 'move_step', 'step': 256}], check=False)['ok']
        assert not c.command('agi_fixtures', cases=[{'kind': 'not-a-fixture'}], check=False)['ok']
        for start in range(0, len(cases), 128):
            actual.extend(c.command('agi_fixtures', cases=cases[start:start + 128])['results'])
        c.close()
    except BaseException:
        c.abort()
        raise
    assert len(actual) == len(expected) == len(cases), "Incomplete fixture response"
    comparisons = []
    for i, (case, want, got) in enumerate(zip(cases, expected, actual)):
        normalized = {key: got[key] for key in want}
        comparisons.append({'index': i, 'input': case, 'original': want, 'ce': normalized,
                            'equal': want == normalized})
    mismatches = [case for case in comparisons if not case['equal']]
    result = {'schema': 'agi-atarist-differential/1', 'result': 'MISMATCH' if mismatches else 'PASS',
              'cases': len(comparisons), 'mismatches': len(mismatches),
              'first_divergence': mismatches[0] if mismatches else None,
              'original_interpreter_sha256': IDENTITY,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'method': 'Actual M68000 routines (original static palette table for palette cases) versus actual compiled CE handlers/parser/backend palette; fixed isolated fixtures',
              'limitations': ['Parser unknown-word display stubbed in original oracle',
                              'Room-entry oracle stubs sound/resource/view/display/input-reset helpers; CE executes production position helper only',
                              'Does not qualify resource, screen, event or scheduler side effects'],
              'comparisons': comparisons}
    (args.artifacts / 'summary.json').write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps({k: result[k] for k in ('result', 'cases', 'mismatches', 'first_divergence')}))
    if mismatches:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
