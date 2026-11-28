#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original controller17 sound-toggle dispatcher, with only character sink supplied."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import shutil
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game, key, state, wait_for


def capture(prg):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
                                   UC_M68K_REG_A7, UC_M68K_REG_PC)
    text, data = struct.unpack_from('>II', prg, 2)
    rows = []
    for enabled in (0, 1):
        for playing in (0, 1):
            u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
            u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
            u.mem_map(0, 0x40000)
            u.mem_write(0, prg[28:28+text+data])
            for address, value in ((0x8c0a, enabled), (0x91f6, playing), (0x9086, 20)):
                u.mem_write(address, bytes([value]))
            u.mem_write(0x9003, bytes([1])*7)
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
                u.mem_write(0x911d, bytes([pressed]))
                u.reg_write(UC_M68K_REG_SR, 0x2000)
                u.reg_write(UC_M68K_REG_A7, 0x30000)
                u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
                u.emu_start(0x2bd4, 0x2ff00, count=100000)
                assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
                steps.append(dict(sound_enabled=u.mem_read(0x8c0a, 1)[0],
                                  sound_state=u.mem_read(0x91f6, 1)[0],
                                  completion=u.mem_read(0x8499, 1)[0],
                                  controller=u.mem_read(0x911d, 1)[0],
                                  latch=u.mem_read(0x9007, 1)[0]))
            rows.append(dict(enabled=enabled, playing=playing, steps=steps,
                             console=bytes(chars).decode('latin1')))
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--interpreter', type=Path, required=True)
    ap.add_argument('--artifacts', type=Path, required=True)
    for name in ('exe', 'extra', 'game', 'bell-save', 'reuse-original'):
        ap.add_argument('--'+name, type=Path)
    a = ap.parse_args()
    prg = a.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    a.artifacts.mkdir(parents=True, exist_ok=False)
    result = dict(original_interpreter_sha256=IDENTITY, rows=capture(prg) if not a.reuse_original else [],
                  limitations=['Actual2bd4/6c2a/4c52/6770; only570a character sink',
                               'Direct controller17 inputs; no physical key-repeat timing claim'])
    if a.reuse_original:
        result = json.loads(a.reuse_original.read_text())
        assert result['original_interpreter_sha256'] == IDENTITY
    (a.artifacts/'original.json').write_text(json.dumps(result, indent=2)+'\n')
    if not a.exe:
        print(json.dumps(result))
        return
    assert a.extra and a.game and a.bell_save
    # Initialize ownership with the native CLI, then populate before the next
    # process inventories the save directory. Never bypass root preflight.
    initial = Client(a.exe.resolve(), a.artifacts/'run', a.extra.resolve(),
                     transcript=a.artifacts/'initialize.jsonl')
    initial.close()
    shutil.copyfile(a.bell_save, a.artifacts/'run/saves/cli-game.002')
    c = Client(a.exe.resolve(), a.artifacts/'run', a.extra.resolve())
    samples = []
    try:
        c.launch(a.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        for code, ascii, enabled in ((282, 0, False), (282, 0, True),
                                      (115, 19, False), (115, 19, True)):
            key(c, code, ascii)
            observed = wait_for(c, lambda s: s['sound_enabled'] == enabled, seconds=2)
            assert observed['last_print'] == ('Sound is on.' if enabled else 'Sound is off.')
            samples.append(observed)
            c.command('advance', frames=2)  # Absent-controller boundary rearms repeat latch.
        c.command('load', slot=2)
        active = wait_for(c, lambda s: s['room'] == 5 and s['sound']['playing']
                          and 5 <= s['sound']['generator']['ticks'] <= 20, seconds=6)
        assert active['sound_enabled'] and active['v1_variables'][22] == 0
        key(c, 282)
        stopped = wait_for(c, lambda s: not s['sound_enabled'], seconds=2)
        # Normal scripts may consume22 and start the next muted strike before
        # inspection. A reset driver generation proves that authored reaction;
        # requiring the transient flag to remain set would reject correct play.
        stopped_directly = stopped['v1_variables'][22] == 1 and not stopped['sound']['playing']
        next_strike = (stopped['sound']['playing'] and stopped['sound']['resource'] == 30
                       and stopped['sound']['generator']['ticks'] < active['sound']['generator']['ticks'])
        assert stopped_directly or next_strike
        samples.extend([active, stopped])
        # The authored next bell starts even while muted; enabling must retain it.
        muted = wait_for(c, lambda s: not s['sound_enabled'] and s['sound']['playing']
                         and 5 <= s['sound']['generator']['ticks'] <= 20, seconds=8)
        key(c, 282)
        resumed = wait_for(c, lambda s: s['sound_enabled'], seconds=2)
        assert resumed['sound']['playing'] and resumed['v1_variables'][22] == 0
        assert resumed['sound']['generator']['ticks'] >= muted['sound']['generator']['ticks']
        samples.extend([muted, resumed])
        c.command('screenshot')
        c.close()
    except BaseException:
        c.abort()
        raise
    report = dict(result='PASS', exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),
                  bell_save_sha256=hashlib.sha256(a.bell_save.read_bytes()).hexdigest(),
                  scenarios=['silent on/off/F1 and Ctrl-S', 'active sound off completes22 or authored next-strike consumption',
                             'muted active sound on retains22 pending'], samples=samples,
                  limitations=result['limitations']+['Functional console text, not raster equality; original latch audit separate from host repeat cadence'])
    (a.artifacts/'summary.json').write_text(json.dumps(report, indent=2)+'\n')
    print('PASS built-in sound toggle, completion and muted continuation')


if __name__ == '__main__':
    main()
