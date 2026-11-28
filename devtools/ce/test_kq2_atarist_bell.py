#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Reach the monastery through keyboard input and measure bell cel/sound timing."""
import argparse
import hashlib
import json
from pathlib import Path
import statistics
import time
from test_cli_client import Client
from test_kq2_atarist import enter_game, key, say, ego, state


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'artifacts'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--expected-half-swing', type=float, default=2.88)
    parser.add_argument('--check-save-load', action='store_true')
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    client = Client(args.exe, args.artifacts / 'run', args.extra)
    try:
        client.launch(args.game, 'atari', 'kq2', 'agi')
        enter_game(client)
        say(client, 'fast')
        key(client, 274)
        while ego(state(client))['y'] < 165:
            client.command('advance', frames=2)
        key(client, 274)
        key(client, 275)
        deadline = time.monotonic() + 100
        last_room = None
        last_position = None
        last_motion = time.monotonic()
        detours = 0
        normal_set = False
        while time.monotonic() < deadline:
            current = state(client)
            if current['room'] != last_room:
                print('Room', current['room'], 'ego', ego(current), flush=True)
                last_room = current['room']
            if current['room'] == 5:
                break
            if current['room'] == 4 and not normal_set:
                # Enter the church at Normal, so changing speed after the bell
                # starts cannot introduce an artificial animation/sound offset.
                key(client, 275)
                say(client, 'normal')
                client.command('advance', frames=2)
                key(client, 275)
                normal_set = True
            position = (current['room'], ego(current)['x'], ego(current)['y'])
            if position != last_position:
                last_position, last_motion = position, time.monotonic()
            elif time.monotonic() - last_motion > 2:
                client.command('screenshot')
                assert detours < 3, current
                detours += 1
                key(client, 275)
                key(client, 273)
                client.command('advance', frames=40)
                key(client, 273)
                key(client, 275)
                last_motion = time.monotonic()
            time.sleep(.1)
        else:
            raise AssertionError(current)
        key(client, 275)
        client.command('advance', frames=2)
        client.command('screenshot')
        samples = []
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline:
            current = state(client)
            # Event polling can expose an intermediate cycle (e.g. picture
            # updates). Compare animation and sound only at completed cycles.
            if current['cycles_started'] != current['cycles_completed']:
                time.sleep(.02)
                continue
            bell = next(o for o in current['objects'] if o['id'] == 18)
            samples.append({'time': time.monotonic(), 'cycle': current['cycles_completed'],
                            'bell': bell, 'sound': current['sound'], 'speed': current['time_delay']})
            time.sleep(.02)
        if args.check_save_load:
            deadline = time.monotonic() + 4
            while time.monotonic() < deadline:
                current = state(client)
                if current['sound']['playing'] and 5 <= current['sound']['generator']['ticks'] <= 20:
                    break
                time.sleep(.02)
            else:
                raise AssertionError('No active bell segment for save/load check')
            client.command('save', slot=2, description='Bell restore')
            assert state(client)['v1_variables'][22] == 0, 'Saving interrupted the live bell'
            client.command('load', slot=2)
            deadline = time.monotonic() + 4
            while time.monotonic() < deadline:
                restored = state(client)
                if (restored['sound']['playing'] and restored['sound']['resource'] == 30
                        and restored['sound']['generator']['ticks'] >= 3):
                    break
                time.sleep(.02)
            else:
                raise AssertionError('Restored bell never restarted')
        client.close()
    except BaseException:
        client.abort()
        raise
    changes = [samples[0]]
    for sample in samples[1:]:
        if sample['bell']['cel'] != changes[-1]['bell']['cel']:
            changes.append(sample)
    intervals = [b['time'] - a['time'] for a, b in zip(changes[1:], changes[2:])]
    median_cel = statistics.median(intervals)
    mean_cel = statistics.mean(intervals)
    cycle_intervals = [b['cycle'] - a['cycle'] for a, b in zip(changes[1:], changes[2:])]
    strikes = [b for a, b in zip(samples, samples[1:])
               if b['sound']['generator']['ticks'] < a['sound']['generator']['ticks']]
    strike_cycles = [b['cycle'] - a['cycle'] for a, b in zip(strikes, strikes[1:])]
    summary = {'result': 'OBSERVED', 'median_cel_seconds': median_cel,
               'mean_cel_seconds': mean_cel,
               'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
               'half_swing_seconds': mean_cel * 6, 'cycle_intervals': cycle_intervals,
               'strike_cycle_intervals': strike_cycles,
               'sound_restore_checked': args.check_save_load,
               'strike_cels': [s['bell']['cel'] for s in strikes], 'samples': samples}
    (args.artifacts / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n')
    assert abs(mean_cel * 6 - args.expected_half_swing) < .15, mean_cel
    assert set(cycle_intervals) == {4}, cycle_intervals
    assert all(s['speed'] == 2 for s in samples)
    assert len(strikes) >= 8, strikes
    assert set(strike_cycles) == {24}, strike_cycles
    assert all(s['bell']['cel'] in (0, 6) for s in strikes), summary['strike_cels']
    summary['result'] = 'PASS'
    (args.artifacts / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n')
    print('PASS: measured half swing', mean_cel * 6, flush=True)


if __name__ == '__main__':
    main()

