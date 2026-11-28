#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Observe original F7/Return restart through the native Hatari CLI only.

Original F7 maps controller7/restart; CE intentionally keeps owner-requested F9.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

from audit_agi_atarist import IDENTITY


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'tos', 'disk-a', 'disk-b', 'interpreter', 'hatari-tools', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    ap.add_argument('--skip-intro', action='store_true')
    args = ap.parse_args()
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    text, data = struct.unpack_from('>II', prg, 2)
    initialized = prg[28:28 + text + data]
    before = {str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in (args.disk_a, args.disk_b)}
    sys.path.insert(0, str(args.hatari_tools.resolve()))
    from client import HatariClient
    c = HatariClient(args.exe.resolve(), args.artifacts.resolve(), args.tos.resolve(), args.disk_a.resolve(), r'A:\KQ.PRG')
    report = {'original_interpreter_sha256': IDENTITY, 'source_disks_sha256': before,
              'tos_sha256': hashlib.sha256(args.tos.read_bytes()).hexdigest(),
              'hatari_cli_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'machine': 'ST1MB/RGB/low, write-protected STX, EmuTOS, dummy AV, fast-forward',
              'method': 'Original execution only; IKBD scancodes and paused RAM reads; no memory writes'}
    report['intro_skipped'] = args.skip_intro
    report['original_restart_key'] = 'F7'
    report['original_restart_scancode'] = 65
    try:
        c.step(2400)
        needle = b'If you have two floppy disk drives'
        found = c.command('find ' + needle.hex())
        assert found['matches'] == 1
        program = found['addresses'][0] - initialized.index(needle)
        report['program_ram_base'] = program
        c.key(28)
        c.step(1200)
        c.key(28)
        c.step(600)
        handled = 0

        def disks():
            nonlocal handled
            log = (c.root / 'stderr.log').read_text(encoding='utf-8', errors='replace')
            prompts = re.findall(r'Please insert disk ([12])', log)
            if len(prompts) > handled:
                c.command('disk a ' + str((args.disk_a if prompts[-1] == '1' else args.disk_b).resolve()))
                c.step(30)
                c.key(28)
                handled = len(prompts)

        def snapshot():
            variables = list(c.peek(program + 0x8485, 32))
            ptr = int.from_bytes(c.peek(program + 0x919a, 4), 'big')
            ego = None
            if 0 < ptr < 1024 * 1024 - 66:
                raw = c.peek(ptr, 66)
                ego = {'x': int.from_bytes(raw[4:6], 'big', signed=True),
                       'y': int.from_bytes(raw[6:8], 'big', signed=True),
                       'direction': int.from_bytes(raw[0x34:0x36], 'big')}
            count = int.from_bytes(c.peek(program + 0x86fc, 2), 'big')
            pointers = struct.unpack('>8I', c.peek(program + 0x8712, 32))
            slots, registered = [], []
            for pointer in pointers:
                if not pointer:
                    slots.append(None)
                elif 0 < pointer < 1024 * 1024 - 66:
                    raw = c.peek(pointer, 66)
                    nr = int.from_bytes(raw[2:4], 'big')
                    slots.append(nr)
                    registered.append(dict(id=nr, flags=int.from_bytes(raw[0x3c:0x3e], 'big'),
                        direction=int.from_bytes(raw[0x34:0x36], 'big'),
                        motion=int.from_bytes(raw[0x36:0x38], 'big'),
                        cycle=int.from_bytes(raw[0x38:0x3a], 'big')))
                else:
                    slots.append('invalid:' + hex(pointer))
            status = c.command('status')
            return {'frame': status['frames'], 'pc': status['pc'], 'variables': variables,
                    'room': variables[1], 'restart_flag': variables[15], 'ego': ego,
                    'registration': dict(active_count=count, slots=slots, objects=registered)}

        states, rooms, settled, skipped = [], set(), 0, False
        for _ in range(300):
            disks()
            c.step(120)
            state = snapshot()
            states.append(state)
            if state['room'] not in rooms:
                rooms.add(state['room'])
                print('Original room', state['room'], 'frame', state['frame'], flush=True)
            if args.skip_intro and not skipped and state['room'] == 97:
                c.key(28)
                skipped = True
            settled = settled + 1 if state['room'] == 1 else 0
            if settled >= 8:
                break
        else:
            raise AssertionError('Original did not reach settled beach')
        assert ({97, 1} if args.skip_intro else {97, 104, 1}).issubset(rooms), rooms
        report['startup_states'] = states
        report['beach_before_move'] = snapshot()
        c.command('keydown 72')
        c.step(30)
        c.command('keyup 72')
        c.step(6)
        report['before_restart'] = snapshot()
        c.key(72)  # Stop the latched upward direction before opening a dialog.
        c.step(12)
        stopped = snapshot()
        assert stopped['ego'] and stopped['ego']['direction'] == 0, stopped
        report['before_restart'] = stopped
        c.key(65)  # Original Atari F7 -> controller7 -> restart command.
        c.step(60)
        report['confirmation'] = snapshot()
        c.screenshot('restart-confirmation')
        c.command('keydown 28')
        samples = []
        for index in range(120):
            if index == 3:
                c.command('keyup 28')
            disks()
            c.step(1 if index < 30 else 3)
            samples.append(snapshot())
        settled = 0
        for _ in range(300):
            disks()
            c.step(120)
            state = snapshot()
            samples.append(state)
            ready = state['room'] == 1 and state['variables'][13] == 0 and state['restart_flag'] == 0
            settled = settled + 1 if ready else 0
            if settled >= 3:
                break
        else:
            raise AssertionError('Original restart did not finish its new-room/restart cycle')
        report['restart_states'] = samples
        report['after_restart'] = samples[-1]
        c.screenshot('after-restart')
        # Record observed route/position; do not assume the CE expectation.
        assert report['after_restart']['room'] == 1
        assert report['after_restart']['variables'][13] == report['after_restart']['restart_flag'] == 0
        assert report['after_restart']['ego'] and report['after_restart']['ego']['direction'] == 0
        assert report['after_restart']['ego'] != report['before_restart']['ego'], 'No observable restart reset from stopped state'
        report['result'] = 'PASS'
        c.close()
    except BaseException as error:
        report.update(result='FAIL', error=str(error))
        (c.root / 'summary.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
        c.abort()
        raise
    after = {str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in (args.disk_a, args.disk_b)}
    assert after == before
    report['source_disks_unchanged'] = True
    (c.root / 'summary.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({'result': report['result'], 'before': report['before_restart']['ego'],
                      'after': report['after_restart']['ego'],
                      'rooms_after_confirmation': sorted({s['room'] for s in samples}),
                      'restart_flag_values': sorted({s['restart_flag'] for s in samples})}))


if __name__ == '__main__':
    main()
