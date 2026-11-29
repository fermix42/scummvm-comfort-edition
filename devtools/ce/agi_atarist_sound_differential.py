#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare original ST sound-driver register events, not synthesized PCM."""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from audit_agi_atarist import IDENTITY, resources as disk_resources
from test_cli_client import Client
from test_kq2_atarist import enter_game


def resources(game):
    disks = [(game / ('kq2st%d.img' % n)).read_bytes() for n in (1, 2)]
    sounds = dict(disk_resources(disks, 6))
    assert len(sounds) == 27, 'Expected pinned KQ2 ST sound corpus'
    return sounds


def capture(prg, data, enabled, stop_tick, completion_flag=20):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
                                   UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0)
    text, initialized = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, prg[28:28 + text + initialized])
    u.reg_write(UC_M68K_REG_SR, 0x2000)
    u.mem_write(0x86ba, struct.pack('>BBIH', 0, 0, 0x20000, len(data)))
    u.mem_write(0x8704, b'\x00\x01')
    u.mem_write(0x20000, data)
    u.mem_write(0x8c0a, bytes([enabled]))
    regs = [0] * 16
    trace = bytearray()
    tick = 0

    def hook(cpu, address, size, context):
        if address != 0x4a38:
            return
        sp = cpu.reg_read(UC_M68K_REG_A7)
        ret, reg, value = struct.unpack('>IHH', bytes(cpu.mem_read(sp, 8)))
        if reg & 128:
            regs[reg & 15] = value & 255
            trace.extend(struct.pack('>IBB', tick, reg & 15, value & 255))
        else:
            cpu.reg_write(UC_M68K_REG_D0, regs[reg & 15])
        cpu.reg_write(UC_M68K_REG_A7, sp + 4)
        cpu.reg_write(UC_M68K_REG_PC, ret)
    u.hook_add(UC_HOOK_CODE, hook)

    def call(address, args=b''):
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>I', 0x2ff00) + args)
        u.emu_start(address, 0x2ff00, count=100000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00

    if completion_flag != 20:
        assert completion_flag in (250,252,254)
        for index,value in ((250,2),(252,7),(254,2)):
            u.mem_write(0x8485+index,bytes([value]))
    call(0x6652, struct.pack('>HH', 0, completion_flag))
    started = [u.mem_read(0x8485+index,1)[0] for index in (250,252,254)]
    completion = 0
    for tick in range(1, 30000):
        if stop_tick == tick:
            call(0x6770)
        state = u.mem_read(0x91f6, 1)[0]
        call(0x66fc if state == 1 else 0x3a14)
        if u.mem_read(0x8485 + completion_flag, 1)[0] and not completion:
            completion = tick
        if u.mem_read(0x91f6, 1)[0] == 0:
            break
    else:
        raise AssertionError('Original driver did not finish')
    result = {'completion_tick': completion, 'silence_tick': tick, 'trace': trace.hex(),
              'registers': bytes(regs[:14]).hex()}
    if completion_flag != 20:
        result.update(started=started,finished=[u.mem_read(0x8485+index,1)[0] for index in (250,252,254)])
    return result


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('extra', 'game', 'interpreter', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    ap.add_argument('--exe', type=Path)
    ap.add_argument('--original-only', action='store_true')
    ap.add_argument('--reuse-original', type=Path)
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    sounds = resources(args.game)
    cases = [{'kind': 'sound_driver', 'resource': nr, 'value': enabled, 'value2': stop}
             for nr in sounds for enabled, stop in ((1, 0), (0, 0), (1, 2), (1, 17))]
    if args.reuse_original:
        original = json.loads(args.reuse_original.read_text())
        assert original['original_interpreter_sha256'] == IDENTITY and original['cases'] == cases
        expected = original['results']
    else:
        expected = [capture(prg, sounds[c['resource']], c['value'], c['value2']) for c in cases]
        original = {'cases': cases, 'results': expected, 'original_interpreter_sha256': IDENTITY,
            'hardware_boundary_stub': 'GIaccess at $4a38; register file reads/writes only'}
    (args.artifacts / 'original.json').write_text(json.dumps(original, indent=2) + '\n')
    if args.original_only:
        print(json.dumps({'resources': len(sounds), 'scenarios': len(cases),
                          'register_writes': sum(len(x['trace']) // 12 for x in expected)}))
        return
    assert args.exe
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    actual = []
    try:
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        for case in cases:
            actual.extend(c.command('agi_fixtures', cases=[case])['results'])
        c.close()
    except BaseException:
        c.abort()
        raise
    assert len(actual) == len(expected) == len(cases)
    comparisons = []
    for case, want, got in zip(cases, expected, actual):
        keys = [key for key in want if key != 'completion_tick' or not case['value2']]
        comparisons.append({'input': case, 'original': want,
                            'ce': {key: got[key] for key in want},
                            'compared_fields': keys,
                            'equal': all(got[key] == want[key] for key in keys)})
    failures = [r for r in comparisons if not r['equal']]
    report = {'result': 'MISMATCH' if failures else 'PASS', 'scenarios': len(cases),
              'resources': len(sounds), 'mismatches': len(failures), 'comparisons': comparisons,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'original_interpreter_sha256': IDENTITY,
              'limitations': ['Cold driver state per resource/scenario; initial chip registers zero',
                              'GIaccess hardware boundary modeled; no PCM or host timer cadence comparison',
                              'Explicit-stop completion flag excluded: it belongs to SoundMgr integration, not this driver fixture',
                              'No successive sound replacement or mid-stream mute toggling']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'comparisons'}))
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
