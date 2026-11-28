#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original built-in pause dispatcher and accepted resume-key translation."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import time
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game, key, say, state, wait_for


def capture(prg, names=None):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
        UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0)
    text, data = struct.unpack_from('>II', prg, 2)
    rows = []
    cases = [('letter', [0x1e0061]), ('arrow-then-letter', [0x480000, 0x1e0061]),
             ('function-then-letter', [0x3b0000, 0x1e0061]),
             ('equals', [0x0d003d]), ('escape', [0x01001b]), ('enter', [0x1c000d]),
             ('cancel-then-letter', [0x2e0003, 0x1e0061]),
             ('recall-then-letter', [0x120005, 0x1e0061]),
             ('sound-then-letter', [0x1f0013, 0x1e0061]),
             ('tab-then-letter', [0x0f0009, 0x1e0061])]
    for name, keys in cases:
        if names is not None and name not in names:
            continue
        u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
        u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
        u.mem_map(0, 0x40000)
        u.mem_write(0, prg[28:28+text+data])
        u.mem_write(0x9003, bytes([1])*7)
        u.mem_write(0x911c, b'\1')
        u.mem_write(0x8fee, struct.pack('>II', 0x8f9e, 0x8f9e))
        # The first zero terminates the genuine input-flush helper. Each later
        # zero ends one hardware-poll batch, making ignored-event behavior visible.
        pending = [0]+[value for key in keys for value in (key, 0)]
        reads, returned = [], []

        def hook(cpu, pc, size, unused):
            if pc == 0x3e96:
                sp = cpu.reg_read(UC_M68K_REG_A7)
                ret = int.from_bytes(cpu.mem_read(sp, 4), 'big')
                assert bytes(cpu.mem_read(sp+4, 6)) == bytes.fromhex('0001000600ff')
                value = pending.pop(0) if pending else 0
                reads.append(value)
                cpu.reg_write(UC_M68K_REG_D0, value)
                cpu.reg_write(UC_M68K_REG_A7, sp+4)
                cpu.reg_write(UC_M68K_REG_PC, ret)
            elif pc == 0x2c44:
                returned.append(cpu.reg_read(UC_M68K_REG_D0) & 65535)

        u.hook_add(UC_HOOK_CODE, hook)
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
        u.emu_start(0x2bd4, 0x2ff00, count=100000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00, name
        rows.append(dict(name=name, raw_keys=keys, bios_reads=reads,
                         resume=returned, controller=u.mem_read(0x911c, 1)[0],
                         repeat_latch=u.mem_read(0x9006, 1)[0]))
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('interpreter', 'artifacts'):
        ap.add_argument('--'+name, type=Path, required=True)
    for name in ('exe', 'extra', 'game', 'reuse-original', 'extend-from'):
        ap.add_argument('--'+name, type=Path)
    a = ap.parse_args()
    prg = a.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    a.artifacts.mkdir(parents=True, exist_ok=False)
    rows = []
    if a.extend_from:
        prior = json.loads(a.extend_from.read_text())
        assert prior['original_interpreter_sha256'] == IDENTITY and len(prior['rows']) == 6
        rows = prior['rows']+capture(prg, {'cancel-then-letter', 'recall-then-letter', 'sound-then-letter', 'tab-then-letter'})
    elif not a.reuse_original:
        rows = capture(prg)
    result = dict(original_interpreter_sha256=IDENTITY, rows=rows,
                  limitations=['Actual2bd4/25b6/34f6/3640/2738/26ea/25dc/3660; only console BIOS boundary supplies fixed raw keys',
                               'CPU wait/resume semantics; no interrupt timing or audio progression claim'])
    if a.reuse_original:
        result = json.loads(a.reuse_original.read_text())
        assert result['original_interpreter_sha256'] == IDENTITY
    (a.artifacts/'original.json').write_text(json.dumps(result, indent=2)+'\n')
    if not a.exe:
        print([(row['name'], row['resume']) for row in result['rows']])
        return
    assert a.game and a.extra
    c = Client(a.exe.resolve(), a.artifacts/'run', a.extra.resolve())
    rows = []
    try:
        c.launch(a.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        say(c, 'fast')
        wait_for(c, lambda s: s['time_delay'] == 1)
        inputs = {'letter': (None, (97, 97)), 'arrow-then-letter': ((273, 0), (97, 97)),
                  'function-then-letter': ((282, 0), (97, 97)), 'equals': (None, (61, 61)),
                  'escape': (None, (27, 27)), 'enter': (None, (13, 13)),
                  'cancel-then-letter': ((99, 3), (97, 97)),
                  'recall-then-letter': ((101, 5), (97, 97)),
                  'sound-then-letter': ((115, 19), (97, 97)),
                  'tab-then-letter': ((9, 9), (97, 97))}
        for original in result['rows']:
            name = original['name']
            ignored, resume = inputs[name]
            key(c, 27, 27)
            before = state(c)
            time.sleep(.3)
            held = state(c)
            equal = held['cycles_completed'] == before['cycles_completed']
            rows.append(dict(name=name, paused_cycles=[before['cycles_completed'], held['cycles_completed']],
                             timer_delta=held['sound']['generator']['timer_ticks']-before['sound']['generator']['timer_ticks'],
                             equal=equal))
            if not equal:
                break
            assert rows[-1]['timer_delta'] >= 3, 'Native pause froze the timer/audio callback'
            if ignored:
                key(c, *ignored)
                time.sleep(.2)
                still = state(c)
                rows[-1]['ignored_cycles'] = [held['cycles_completed'], still['cycles_completed']]
                if (still['cycles_completed'] != held['cycles_completed'] or
                        still['sound_enabled'] != held['sound_enabled']):
                    rows[-1]['equal'] = False
                    break
            key(c, *resume)
            wait_for(c, lambda s: s['cycles_completed'] > held['cycles_completed'], seconds=2)
            c.command('advance', frames=2)
        c.close()
    except BaseException:
        c.abort()
        raise
    failed = [row for row in rows if not row['equal']]
    report = dict(result='MISMATCH' if failed else 'PASS', cases=len(rows),
                  mismatches=len(failed), comparisons=rows,
                  exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),
                  limitations=result['limitations']+['Native steady-clock hold/resume and timer progression; no physical cycle-perfect equivalence'])
    (a.artifacts/'summary.json').write_text(json.dumps(report, indent=2)+'\n')
    print(report['result'], len(rows), len(failed))
    if failed:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
