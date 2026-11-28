#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original controller14 cancel/controller15 recall prompt-buffer contracts."""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import struct
import time
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game, key, say, state, wait_for


def capture(prg):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
                                   UC_M68K_REG_A7, UC_M68K_REG_PC)
    text, data = struct.unpack_from('>II', prg, 2)
    rows = []
    for controller, partial in itertools.product((14, 15), ('', 'lo', 'xy', 'look tree extra')):
        u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
        u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
        u.mem_map(0, 0x40000)
        u.mem_write(0, prg[28:28+text+data])
        u.mem_write(0x9003, bytes([1])*7)
        u.mem_write(0x9106, struct.pack('>H', len(partial)))
        u.mem_write(0x9200, partial.encode()+b'\0')
        u.mem_write(0x9252, b'look tree\0')
        chars, steps = [], []

        def hook(cpu, pc, size, unused):
            if pc != 0x570a:
                return
            sp = cpu.reg_read(UC_M68K_REG_A7)
            ret, char = struct.unpack('>IH', cpu.mem_read(sp, 6))
            chars.append(char & 255)
            cpu.reg_write(UC_M68K_REG_A7, sp+4)
            cpu.reg_write(UC_M68K_REG_PC, ret)

        u.hook_add(UC_HOOK_CODE, hook)
        for pressed in (1, 1, 0, 1):
            u.mem_write(0x910c+controller, bytes([pressed]))
            u.reg_write(UC_M68K_REG_SR, 0x2000)
            u.reg_write(UC_M68K_REG_A7, 0x30000)
            u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
            u.emu_start(0x2bd4, 0x2ff00, count=100000)
            assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
            length = int.from_bytes(u.mem_read(0x9106, 2), 'big')
            steps.append(dict(buffer=bytes(u.mem_read(0x9200, length)).decode('latin1'),
                              length=length, controller=u.mem_read(0x910c+controller, 1)[0],
                              latch=u.mem_read(0x9004+(controller-14), 1)[0]))
        rows.append(dict(controller=controller, partial=partial, previous='look tree',
                         steps=steps, console=bytes(chars).decode('latin1')))
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('interpreter', 'artifacts'):
        ap.add_argument('--'+name, type=Path, required=True)
    for name in ('exe', 'extra', 'game', 'reuse-original'):
        ap.add_argument('--'+name, type=Path)
    a = ap.parse_args()
    prg = a.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    a.artifacts.mkdir(parents=True, exist_ok=False)
    result = dict(original_interpreter_sha256=IDENTITY, rows=capture(prg) if not a.reuse_original else [],
                  limitations=['Actual2bd4/6b62/6b94/6c08/6c2a; only570a character sink',
                               'Direct controller inputs; logical buffer/latch behavior, not raster or key-repeat timing'])
    if a.reuse_original:
        result = json.loads(a.reuse_original.read_text())
        assert result['original_interpreter_sha256'] == IDENTITY
    (a.artifacts/'original.json').write_text(json.dumps(result, indent=2)+'\n')
    if not a.exe:
        print('Original prompt builtin cases', len(result['rows']))
        return
    assert a.extra and a.game
    c = Client(a.exe.resolve(), a.artifacts/'run', a.extra.resolve())
    rows = []
    palms = 'The leaning palm trees sway in the ocean breeze.'
    try:
        c.launch(a.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        for original in result['rows']:
            serial = state(c)['print_serial']
            say(c, 'look tree')
            wait_for(c, lambda s: s['print_serial'] > serial)
            c.command('advance', frames=2)
            if original['partial']:
                c.type_text(original['partial'])
            controller = original['controller']
            key(c, 99 if controller == 14 else 101, 3 if controller == 14 else 5)
            suffix = 'look tree' if controller == 14 else ''
            if suffix:
                c.type_text(suffix)
            expected_buffer = original['steps'][0]['buffer']+suffix
            expected = palms if expected_buffer == 'look tree' else (
                'I don\'t understand "xyok".' if expected_buffer == 'xyok tree'
                else 'I don\'t understand "extra".')
            serial = state(c)['print_serial']
            key(c, 13, 13)
            deadline = time.monotonic()+2
            while time.monotonic() < deadline:
                observed = state(c)
                if observed['print_serial'] > serial:
                    break
                time.sleep(.05)
            actual = observed['last_print'] if observed['print_serial'] > serial else ''
            rows.append(dict(controller=controller, partial=original['partial'],
                             original_buffer=expected_buffer, expected=expected,
                             actual=actual, equal=expected == actual))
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
                  limitations=result['limitations']+['Native normal key input and authored parser response; not direct buffer or console-raster equality'])
    (a.artifacts/'summary.json').write_text(json.dumps(report, indent=2)+'\n')
    print(report['result'], len(rows), len(failed))
    if failed:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
