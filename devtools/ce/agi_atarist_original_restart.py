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


def main(session_setup=None, lifecycle=None):
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'tos', 'disk-a', 'disk-b', 'interpreter', 'hatari-tools', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    ap.add_argument('--skip-intro', action='store_true')
    ap.add_argument('--room-route', action='store_true', help='Observe authored beach/forest return route instead of restart')
    ap.add_argument('--north-boundary', action='store_true', help='Observe the authored northern beach boundary before the room route')
    ap.add_argument('--save-image', type=Path, help='Existing private native save image for cold lifecycle verification')
    ap.add_argument('--moving-save', action='store_true', help='Save a normally moving ego in the original lifecycle fixture')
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
        runtime_disks = session_setup(args, c) if session_setup else (args.disk_a, args.disk_b)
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
                c.command('disk a ' + str(runtime_disks[0 if prompts[-1] == '1' else 1].resolve()))
                c.step(30)
                c.key(28)
                handled = len(prompts)

        def snapshot():
            variables = list(c.peek(program + 0x8485, 32))
            ptr = int.from_bytes(c.peek(program + 0x919a, 4), 'big')
            ego = None
            ego_history = None
            if 0 < ptr < 1024 * 1024 - 66:
                raw = c.peek(ptr, 66)
                ego = {'x': int.from_bytes(raw[4:6], 'big', signed=True),
                       'y': int.from_bytes(raw[6:8], 'big', signed=True),
                       'direction': int.from_bytes(raw[0x34:0x36], 'big')}
                ego_history = dict(previous_x=int.from_bytes(raw[0x26:0x28], 'big', signed=True),
                                   previous_y=int.from_bytes(raw[0x28:0x2a], 'big', signed=True),
                                   step=int.from_bytes(raw[0x2e:0x30], 'big'),
                                   period=int.from_bytes(raw[0x30:0x32], 'big'),
                                   count=int.from_bytes(raw[0x32:0x34], 'big'))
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
            view_pointers = b''.join(c.peek(program + 0x8732 + offset, min(256, 1000 - offset))
                                     for offset in range(0, 1000, 256))
            loaded_views = [i for i, (pointer,) in enumerate(struct.iter_unpack('>I', view_pointers)) if pointer]
            logic_count = int.from_bytes(c.peek(program + 0x86fe, 2), 'big')
            assert 0 <= logic_count <= 16
            active_logics = [c.peek(program + 0x8b1a + i * 10 + 8, 1)[0] for i in range(logic_count)]
            return {'frame': status['frames'], 'pc': status['pc'], 'variables': variables,
                    'room': variables[1], 'restart_flag': variables[15], 'ego': ego,
                    'loaded_views': loaded_views, 'active_logics': active_logics,
                    'ego_history': ego_history,
                    'direction_latches': dict(input=c.peek(program + 0x8581,1)[0], key=c.peek(program + 0x8708,1)[0]),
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
        if lifecycle:
            lifecycle(args, c, report, snapshot, disks)
            c.close()
            assert before == {str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in (args.disk_a, args.disk_b)}
            report['source_disks_unchanged'] = True
            (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
            return
        if args.room_route:
            # Real authored scripts, protected original disks and physical IKBD
            # service. Sampling is at VBL boundaries, not interpreter entries.
            # Do not claim exact first-frame entry coordinates from these samples.
            transitions = []
            report['north_boundary_checked'] = args.north_boundary
            def walk_to(scan, axis, target, increasing):
                c.key(scan)
                for _ in range(300):
                    disks()
                    c.step(6)
                    current = snapshot()
                    assert current['room'] == 1, current
                    value = current['ego'][axis]
                    if (value >= target if increasing else value <= target):
                        break
                else:
                    raise AssertionError(('Route staging blocked', axis, target, current))
                c.key(scan)
                c.step(60)
            if args.north_boundary:
                # The authored priority plane has a clear six-pixel northbound
                # corridor at x128. Slow input staging avoids transport overshoot.
                c.type_text('slow\n')
                c.step(60)
                walk_to(77, 'x', 128, True)
                staged = snapshot()
                assert staged['ego']['x'] == 128, staged
                c.type_text('normal\n')
                c.step(60)
                walk_to(72, 'y', 37, False)
                c.key(72)  # Keep attempting north for the observation interval.
                c.step(120)
                boundary = snapshot()
                assert boundary['room'] == 1 and boundary['ego'] == dict(x=128, y=37, direction=1), boundary
                report['north_boundary'] = boundary
                c.key(72)
                c.step(60)
                c.type_text('slow\n')
                c.step(60)
                walk_to(80, 'y', 100, True)
                c.type_text('normal\n')
                c.step(60)
            for scan, destination in ((77, 2), (75, 1)):
                departure = snapshot()
                c.key(scan)
                samples = []
                for _ in range(1000):
                    disks()
                    c.step(6)
                    current = snapshot()
                    samples.append(current)
                    ready = current['registration']['objects'] and current['registration']['objects'][0]['flags'] & 1
                    arrived = current['room'] == destination if destination is not None else current['room'] != departure['room']
                    if arrived and ready and not current['variables'][13]:
                        break
                else:
                    raise AssertionError(('Room route did not arrive', destination, samples[-1]))
                destination = current['room']
                c.key(scan)
                c.step(60)
                arrival = snapshot()
                assert arrival['room'] == destination and arrival['ego']['direction'] == 0, arrival
                assert arrival['variables'][2] == departure['room'], arrival
                assert arrival['registration']['active_count'] >= 1, arrival
                transitions.append(dict(scan=scan, departure=departure, first_observed=samples[-1], settled=arrival,
                                        samples=samples))
                print('Original route', departure['room'], '->', destination, flush=True)
            report['room_transitions'] = transitions
            report['result'] = 'PASS: original authored beach/forest round trip'
            report['limitations'] = ['Original-only gameplay evidence; no CE equivalence claim',
                                     'VBL sampling may observe entry after several script/motion updates',
                                     'Selected authored room transitions; not complete room/resource qualification']
            c.close()
            assert before == {str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in (args.disk_a, args.disk_b)}
            report['source_disks_unchanged'] = True
            (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
            return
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
