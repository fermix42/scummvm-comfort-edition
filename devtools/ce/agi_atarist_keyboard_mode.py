#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original keyboard debug-mode toggle and canonical numeric/text input classes."""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game, key, state

KEYS = (ord('8'), ord('5'), ord('a'), 0x480000)


def capture(prg, cases):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
        UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0)
    text, data = struct.unpack_from('>II', prg, 2)
    rows = []
    for case in cases:
        u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
        u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
        u.mem_map(0, 0x40000)
        u.mem_write(0, prg[28:28+text+data])
        u.mem_write(0x8c6c, b'\1')
        u.mem_write(0x8582, bytes([case['initial']]))
        u.mem_write(0x8581, b'\0')
        u.mem_write(0x8708, b'\0')
        u.mem_write(0x9003, bytes([1])*7)
        u.mem_write(0x8fee, struct.pack('>II', 0x8f9a, 0x8f9e))
        pending, chars = [], []

        def hook(cpu, pc, size, unused):
            if pc not in (0x3e96, 0x570a):
                return
            sp = cpu.reg_read(UC_M68K_REG_A7)
            ret = int.from_bytes(cpu.mem_read(sp, 4), 'big')
            if pc == 0x3e96:
                assert bytes(cpu.mem_read(sp+4, 6)) == bytes.fromhex('0001000600ff')
                cpu.reg_write(UC_M68K_REG_D0, pending.pop(0) if pending else 0)
            else:
                chars.append(int.from_bytes(cpu.mem_read(sp+4, 2), 'big') & 255)
            cpu.reg_write(UC_M68K_REG_A7, sp+4)
            cpu.reg_write(UC_M68K_REG_PC, ret)

        u.hook_add(UC_HOOK_CODE, hook)

        def service(raw):
            pending[:] = [raw]
            u.reg_write(UC_M68K_REG_SR, 0x2000)
            u.reg_write(UC_M68K_REG_A7, 0x30000)
            u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
            u.emu_start(0x69de, 0x2ff00, count=100000)
            assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00 and not pending

        if case['toggle']:
            service(20)  # CTRL-T, original controller18.
        service(KEYS[case['key']])
        length = int.from_bytes(u.mem_read(0x9106, 2), 'big')
        rows.append(dict(mode=u.mem_read(0x8582, 1)[0],
                         input_direction=u.mem_read(0x8581, 1)[0],
                         key_direction=u.mem_read(0x8708, 1)[0],
                         text=bytes(u.mem_read(0x9200, length)).decode('latin1')))
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('interpreter', 'artifacts'):
        ap.add_argument('--'+name, type=Path, required=True)
    for name in ('game', 'extra', 'exe', 'reuse-original'):
        ap.add_argument('--'+name, type=Path)
    a = ap.parse_args()
    prg = a.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    a.artifacts.mkdir(parents=True, exist_ok=False)
    cases = [dict(initial=initial, toggle=toggle, key=which)
             for initial, toggle, which in itertools.product((0, 1), (0, 1), range(4))]
    if a.reuse_original:
        original = json.loads(a.reuse_original.read_text())
        assert original['original_interpreter_sha256'] == IDENTITY and original['cases'] == cases
    else:
        original = dict(original_interpreter_sha256=IDENTITY, cases=cases, results=capture(prg, cases),
                        limitations=['Actual69de/25dc/3660/373c/2bd4/2d1c/4c52; only console BIOS and570a character sink',
                                     'Raw8582 is variable253; canonical digits8/5,lettera,Up; host normalized diagonal layout separate'])
    (a.artifacts/'original.json').write_text(json.dumps(original, indent=2)+'\n')
    if not a.exe:
        print('Original keyboard-mode cases', len(cases))
        return
    assert a.extra and a.game
    rows = []
    for index, (case, expected) in enumerate(zip(cases, original['results'])):
        c = Client(a.exe.resolve(), a.artifacts/f'case-{index}', a.extra.resolve())
        try:
            c.launch(a.game.resolve(), 'atari', 'kq2', 'agi')
            enter_game(c)
            for _ in range(case['initial']+case['toggle']):
                key(c, 116, 20)
                c.command('advance', frames=2)
            code, ascii = ((56, 56), (53, 53), (97, 97), (273, 0))[case['key']]
            key(c, code, ascii)
            observed = state(c)
            if case['initial']+case['toggle']:
                message = 'Keyboard is in debug mode.' if expected['mode'] else 'Keyboard is not in debug mode.'
                assert observed['last_print'] == message
            actual = dict(mode=observed.get('st_keyboard_debug'),
                          input_direction=observed['st_input_direction'],
                          key_direction=observed['st_key_direction'],
                          text=observed.get('st_prompt_input'))
            rows.append(dict(input=case, original=expected, ce=actual, equal=actual == expected))
            c.close()
        except BaseException:
            c.abort()
            raise
        if not rows[-1]['equal']:
            break
    failed = [row for row in rows if not row['equal']]
    report = dict(result='MISMATCH' if failed else 'PASS', cases=len(rows), mismatches=len(failed),
                  comparisons=rows, exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),
                  limitations=original['limitations']+['Native normal key events/read-only state; fresh process per scenario'])
    (a.artifacts/'summary.json').write_text(json.dumps(report, indent=2)+'\n')
    print(report['result'], len(rows), len(failed))
    if failed:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
