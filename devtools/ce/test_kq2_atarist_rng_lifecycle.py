#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Observe native cold restore/restart RNG persistence against original CPU draws.

Uses ordinary startup, save/load APIs and F9 confirmation. No live seed setter.
The fixed fixture endpoint is not used to advance the live RNG.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game, key, state, wait_for


def original_advance(prg, seed, count):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7, UC_M68K_REG_PC
    assert 0 <= count <= 10000
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, prg[28:28 + text + data])
    u.mem_write(0x9048, struct.pack('>H', seed))
    for _ in range(count):
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
        u.emu_start(0x4daa, 0x2ff00, count=1000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
    return int.from_bytes(u.mem_read(0x9048, 2), 'big')


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'interpreter', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    ap.add_argument('--original-restart-report', type=Path, required=True)
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    original_restart = json.loads(args.original_restart_report.read_text(encoding='utf-8'))
    assert not any((args.original_restart_report.parent / name).exists() for name in ('INVALID.txt', 'INCOMPLETE.txt'))
    assert original_restart['result'] == 'PASS' and original_restart['original_interpreter_sha256'] == IDENTITY
    assert any(s['restart_flag'] == 1 for s in original_restart['restart_states']), 'Original restart action was not observed'
    target = original_restart['after_restart']
    assert target['restart_flag'] == target['variables'][13] == 0
    run = args.artifacts / 'run'
    c = Client(args.exe.resolve(), run, args.extra.resolve())
    report = {'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'original_interpreter_sha256': IDENTITY,
              'original_restart_report_sha256': hashlib.sha256(args.original_restart_report.read_bytes()).hexdigest(),
              'original_restart_target': {'room': target['room'], 'ego': target['ego']}}

    def retained(before, after):
        delta = after['st_rng_draws'] - before['st_rng_draws']
        expected = original_advance(prg, before['st_rng_seed'], delta)
        assert after['st_rng_seed'] == expected, (before, after, expected)
        return {'before': before['st_rng_seed'], 'after': after['st_rng_seed'],
                'intervening_draws': delta, 'original_expected': expected}

    try:
        (run / 'profile.ini').write_text(
            '[scummvm]\noriginalsaveload=true\nautosave_period=0\nconfirm_exit=false\n'
            'enable_unsupported_game_warning=false\n[cli-game]\nengineid=agi\ngameid=kq2\n'
            f'platform=atari\npath={args.game.resolve()}\ncheck_gamedata=false\n')
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        wait_for(c, lambda s: s['can_save'])
        c.command('save', slot=2, description='RNG persistence')
        saved = state(c)
        c.close()
        for attempt in range(3):
            c = Client(args.exe.resolve(), run, args.extra.resolve(), transcript=args.artifacts / f'cold-{attempt}.jsonl')
            c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
            enter_game(c)
            fresh = wait_for(c, lambda s: s['can_load'])
            if fresh['st_rng_seed'] != saved['st_rng_seed']:
                break
            c.close()
        else:
            raise AssertionError('Three fresh host seeds collided; cold-restore test inconclusive')
        c.command('load', slot=2)
        restored = wait_for(c, lambda s: s['can_save'] and s['room'] == 1)
        report['cold_restore_retains_current_rng'] = retained(fresh, restored)
        report['saved_seed'] = saved['st_rng_seed']
        key(c, 290)
        wait_for(c, lambda s: s['inner_loop'] == 6)
        before_restart = state(c)
        key(c, 13, 13)
        def restart_ready(s):
            ego = next((o for o in s['objects'] if o['id'] == 0), None)
            return (s['room'] == target['room'] and s['inner_loop'] == -1 and s['can_save']
                    and s['cycles_started'] > before_restart['cycles_started'] and ego
                    and (ego['x'], ego['y']) == (target['ego']['x'], target['ego']['y']))
        restarted = wait_for(c, restart_ready)
        report['restart_retains_current_rng'] = retained(before_restart, restarted)
        c.close()
        report['result'] = 'PASS'
    except BaseException as error:
        report.update(result='FAIL', error=str(error))
        (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
        c.abort()
        raise
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
