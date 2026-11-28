#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Bounded original warm replacement/mute/stop register-sequence oracle."""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY
from agi_atarist_sound_differential import resources
from test_cli_client import Client
from test_kq2_atarist import enter_game


def capture(prg, sounds, case):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
                                   UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0)
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, prg[28:28+text+data])
    for index, nr in enumerate((case['resource'], case['other'])):
        address = 0x20000 + index * 0x4000
        u.mem_write(address, sounds[nr])
        u.mem_write(0x86ba+index*8, struct.pack('>BBIH', index, 0, address, len(sounds[nr])))
    u.mem_write(0x8704, b'\0\2')
    u.mem_write(0x8c0a, b'\1')
    regs, trace, tick = [0]*16, bytearray(), 0

    def hook(cpu, pc, size, unused):
        if pc != 0x4a38:
            return
        sp = cpu.reg_read(UC_M68K_REG_A7)
        ret, reg, value = struct.unpack('>IHH', cpu.mem_read(sp, 8))
        if reg & 128:
            regs[reg & 15] = value & 255
            trace.extend(struct.pack('>IBB', tick, reg & 15, value & 255))
        else:
            cpu.reg_write(UC_M68K_REG_D0, regs[reg & 15])
        cpu.reg_write(UC_M68K_REG_A7, sp+4)
        cpu.reg_write(UC_M68K_REG_PC, ret)

    u.hook_add(UC_HOOK_CODE, hook)

    def call(pc, args=b''):
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>I', 0x2ff00)+args)
        u.emu_start(pc, 0x2ff00, count=100000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00

    call(0x6652, struct.pack('>HH', 0, 20))
    for tick in range(1, case['warm']+1):
        call(0x66fc if u.mem_read(0x91f6, 1)[0] == 1 else 0x3a14)
    call(0x6652, struct.pack('>HH', 1, 21))
    completion = 0
    for relative in range(1, 30000):
        tick = case['warm']+relative
        enabled = not (case['mode'] == 1 and 4 <= relative <= 8)
        u.mem_write(0x8c0a, bytes([enabled]))
        if case['mode'] == 2 and relative == 17:
            call(0x6770)
        call(0x66fc if u.mem_read(0x91f6, 1)[0] == 1 else 0x3a14)
        if u.mem_read(0x8485+21, 1)[0] and not completion:
            completion = tick
        if not u.mem_read(0x91f6, 1)[0]:
            break
    else:
        raise AssertionError('Original warm sound exceeded finite tick budget')
    return dict(trace=trace.hex(), registers=bytes(regs[:14]).hex(),
                completion_tick=completion, silence_tick=tick)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('interpreter', 'game', 'artifacts'):
        ap.add_argument('--'+name, type=Path, required=True)
    for name in ('exe', 'extra', 'reuse-original'):
        ap.add_argument('--'+name, type=Path)
    a = ap.parse_args()
    a.artifacts.mkdir(parents=True, exist_ok=False)
    prg = a.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    sounds = resources(a.game)
    cases = [dict(resource=first, other=second, warm=warm, mode=mode)
             for (first, second), warm, mode in itertools.product(
                 ((0, 1), (1, 0), (30, 0)), (2, 17), range(3))]
    result = dict(original_interpreter_sha256=IDENTITY, cases=cases,
                  results=[capture(prg, sounds, case) for case in cases] if not a.reuse_original else [],
                  limitations=['Actual6652/6770/66fc/3a14; only GIaccess hardware boundary supplied',
                               '18 sequences, warm replacement, midstream mute4..8, explicit stop17',
                               'No host timer/PCM equivalence; completion notification separately F48'])
    if a.reuse_original:
        result = json.loads(a.reuse_original.read_text())
        assert result['cases'] == cases and result['original_interpreter_sha256'] == IDENTITY
    (a.artifacts/'original.json').write_text(json.dumps(result, indent=2)+'\n')
    if not a.exe:
        print('Original warm sound sequences', len(cases))
        return
    assert a.extra
    c = Client(a.exe.resolve(), a.artifacts/'run', a.extra.resolve())
    actual = []
    try:
        c.launch(a.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        for case in cases:
            pair = ((0, 1), (1, 0), (30, 0)).index((case['resource'], case['other']))
            actual.extend(c.command('agi_fixtures', cases=[dict(kind='sound_warm',
                resource=pair, value=case['warm'], value2=case['mode'])])['results'])
        c.close()
    except BaseException:
        c.abort()
        raise
    rows = []
    for case, expected, got in zip(cases, result['results'], actual):
        expected = {k: expected[k] for k in ('trace', 'registers', 'silence_tick')}
        rows.append(dict(input=case, original=expected, ce={k: got[k] for k in expected},
                         equal=all(got[k] == v for k, v in expected.items())))
    failed = [row for row in rows if not row['equal']]
    report = dict(result='MISMATCH' if failed else 'PASS', cases=len(rows),
                  mismatches=len(failed), comparisons=rows,
                  exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),
                  limitations=result['limitations'])
    (a.artifacts/'summary.json').write_text(json.dumps(report, indent=2)+'\n')
    print(report['result'], len(rows), len(failed))
    if failed:
        print('First divergence', failed[0]['input'])
        raise SystemExit(1)


if __name__ == '__main__':
    main()
