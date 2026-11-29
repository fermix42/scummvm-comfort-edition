#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original controller19 custom prompt editing, capacity and cancellation."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import time
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game, key, state, wait_for


def capture(prg):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
        UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0)
    text, data = struct.unpack_from('>II', prg, 2)
    sequences = [[13], list(b'Royal')+[13], list(b'x'*29)+[13], list(b'x'*35)+[13],
                 list(b'AB')+[8, ord('C'), 13], list(b'Changed')+[27]]
    rows = []
    for keys in sequences:
        u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
        u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
        u.mem_map(0, 0x40000)
        u.mem_write(0, prg[28:28+text+data])
        u.mem_write(0x9003, bytes([1])*7)
        u.mem_write(0x911f, b'\1')
        u.mem_write(0x8467, b'>\0'+bytes(28))
        sentinel = bytes(u.mem_read(0x8485, 256))
        pending, chars = list(keys), []

        def hook(cpu, pc, size, unused):
            if pc not in (0x2738, 0x570a):
                return
            sp = cpu.reg_read(UC_M68K_REG_A7)
            ret = int.from_bytes(cpu.mem_read(sp, 4), 'big')
            if pc == 0x2738:
                assert pending, 'Original requested another dialog key'
                cpu.reg_write(UC_M68K_REG_D0, pending.pop(0))
            else:
                chars.append(int.from_bytes(cpu.mem_read(sp+4, 2), 'big') & 255)
            cpu.reg_write(UC_M68K_REG_A7, sp+4)
            cpu.reg_write(UC_M68K_REG_PC, ret)

        u.hook_add(UC_HOOK_CODE, hook)
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
        u.emu_start(0x2bd4, 0x2ff00, count=100000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00 and not pending
        assert bytes(u.mem_read(0x8485, 256)) == sentinel
        prompt = bytes(u.mem_read(0x8467, 30)).split(b'\0', 1)[0]
        rows.append(dict(keys=keys, prompt=prompt.decode('latin1'),
                         console=bytes(chars).decode('latin1'), adjacent_variables_preserved=True))
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('interpreter', 'artifacts'):
        ap.add_argument('--'+name, type=Path, required=True)
    for name in ('exe', 'extra', 'game', 'reuse-original'):
        ap.add_argument('--'+name, type=Path)
    ap.add_argument('--lifecycle-only', action='store_true')
    ap.add_argument('--keyboard-lifecycle', action='store_true')
    a = ap.parse_args()
    prg = a.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    a.artifacts.mkdir(parents=True, exist_ok=False)
    result = dict(original_interpreter_sha256=IDENTITY, rows=capture(prg) if not a.reuse_original else [],
                  limitations=['Actual2bd4/2cda/2af8/2362/4c52 and cursor helpers',
                               '2738 supplies fixed logical dialog keys;570a character sink; no physical key translation/raster claim'])
    if a.reuse_original:
        result = json.loads(a.reuse_original.read_text())
        assert result['original_interpreter_sha256'] == IDENTITY
    (a.artifacts/'original.json').write_text(json.dumps(result, indent=2)+'\n')
    if not a.exe:
        print([(len(row['keys']), row['prompt']) for row in result['rows']])
        return
    assert a.game and a.extra
    if a.lifecycle_only:
        c = Client(a.exe.resolve(), a.artifacts/'run', a.extra.resolve())
        try:
            c.launch(a.game.resolve(), 'atari', 'kq2', 'agi')
            enter_game(c)

            def change(value):
                key(c, 112, 16)
                wait_for(c, lambda s: s['inner_loop'] == 0)
                for char in value:
                    key(c, ord(char), ord(char))
                key(c, 13, 13)
                wait_for(c, lambda s: s['inner_loop'] == -1 and s['st_prompt'] == value)
                c.command('advance', frames=2)

            change('Royal')
            if a.keyboard_lifecycle:
                key(c, 116, 20)
                wait_for(c, lambda s: s['st_keyboard_debug'] == 1)
                c.command('advance', frames=2)
            c.command('save', slot=3, description='Prompt preference outside game payload')
            change('AC')
            if a.keyboard_lifecycle:
                key(c, 116, 20)
                wait_for(c, lambda s: s['st_keyboard_debug'] == 0)
                c.command('advance', frames=2)
            c.command('load', slot=3)
            warm = state(c)
            assert warm['st_prompt'] == 'AC'
            if a.keyboard_lifecycle:
                assert warm['st_keyboard_debug'] == 1
            c.close()
            c = Client(a.exe.resolve(), a.artifacts/'run', a.extra.resolve(),
                       transcript=a.artifacts/'cold.jsonl')
            c.launch(a.game.resolve(), 'atari', 'kq2', 'agi')
            enter_game(c)
            assert state(c)['st_prompt'] == '>'
            if a.keyboard_lifecycle:
                assert state(c)['st_keyboard_debug'] == 0
            c.command('load', slot=3)
            cold = state(c)
            assert cold['st_prompt'] == '>'
            if a.keyboard_lifecycle:
                assert cold['st_keyboard_debug'] == 1
            c.close()
        except BaseException:
            c.abort()
            raise
        report = dict(result='PASS', exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),
                      warm_prefix=warm['st_prompt'], cold_prefix=cold['st_prompt'],
                      keyboard_lifecycle=a.keyboard_lifecycle,
                      warm_keyboard_mode=warm.get('st_keyboard_debug'), cold_keyboard_mode=cold.get('st_keyboard_debug'),
                      contract='Current-session prompt is outside saved game payload; new process defaults to >')
        (a.artifacts/'summary.json').write_text(json.dumps(report, indent=2)+'\n')
        print('PASS prompt preference warm/cold save lifecycle')
        return
    c = Client(a.exe.resolve(), a.artifacts/'run', a.extra.resolve())
    rows, previous = [], '>'
    try:
        c.launch(a.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        for original in result['rows']:
            key(c, 112, 16)
            deadline = time.monotonic()+2
            while time.monotonic() < deadline:
                observed = state(c)
                if observed['inner_loop'] == 0:
                    break
                time.sleep(.05)
            opened = observed['inner_loop'] == 0
            if not opened:
                rows.append(dict(keys=original['keys'], opened=False, equal=False))
                break
            assert observed['last_print'] == 'New prompt:'
            for value in original['keys']:
                key(c, value, value)
            observed = wait_for(c, lambda s: s['inner_loop'] == -1)
            expected = previous if original['keys'][-1] == 27 else original['prompt']
            actual = observed.get('st_prompt')
            rows.append(dict(keys=original['keys'], original_prompt=original['prompt'],
                             initial_native_prompt=previous, expected=expected,
                             actual=actual, equal=actual == expected))
            previous = expected
            c.command('advance', frames=2)
        c.command('screenshot')
        c.close()
    except BaseException:
        c.abort()
        raise
    failed = [row for row in rows if not row['equal']]
    report = dict(result='MISMATCH' if failed else 'PASS', cases=len(rows),
                  mismatches=len(failed), comparisons=rows,
                  exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),
                  limitations=result['limitations']+['Native real keys and read-only prefix diagnostic; cancellation compares unchanged-current-prefix relation, not independently reset original initial values'])
    (a.artifacts/'summary.json').write_text(json.dumps(report, indent=2)+'\n')
    print(report['result'], len(rows), len(failed))
    if failed:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
