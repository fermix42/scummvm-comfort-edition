#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check chapel paging and door-command echo using legitimate ST game data.

Requires Pillow. Only normal native CLI keyboard input/inspection is used.
"""
import argparse
import hashlib
import json
import time
from pathlib import Path
from test_cli_client import Client
from test_kq2_atarist import enter_game, key, say, ego, state, wait_for
from test_kq2_atarist_prompt import capture, shape


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'artifacts'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    run = args.artifacts / 'run'
    c = Client(args.exe, run, args.extra)
    shots = {}
    try:
        c.launch(args.game, 'atari', 'kq2', 'agi')
        enter_game(c)
        say(c, 'fast')
        key(c, 274)
        wait_for(c, lambda s: ego(s)['y'] >= 165)
        key(c, 274)
        key(c, 275)
        wait_for(c, lambda s: s['room'] == 6 and s['v1_variables'][13] == 0, seconds=65)
        if state(c)['v1_variables'][12] == 3:
            key(c, 275)
        c.command('advance', frames=2)
        if ego(state(c))['x'] < 64:
            key(c, 275)
            wait_for(c, lambda s: ego(s)['x'] >= 64)
            key(c, 275)
        key(c, 273)
        wait_for(c, lambda s: ego(s)['y'] <= 148)
        key(c, 273)
        c.type_text('open door')
        shots['typed'], typed = capture(c, run / 'screenshots')
        letter_r = shape(typed, 10, 21)
        assert letter_r
        key(c, 13, 13)
        c.command('advance', frames=1)
        shots['echo'], echo = capture(c, run / 'screenshots')
        assert shape(echo, 10, 21) == letter_r, 'Final r lost from command echo'
        wait_for(c, lambda s: s['room'] == 71, seconds=20)
        if state(c)['v1_variables'][12] == 1:
            key(c, 273)
        c.command('advance', frames=2)
        say(c, 'look')
        first = wait_for(c, lambda s: s['last_print'].startswith('The chapel of the monastery')
                         and s['cycles_started'] > s['cycles_completed'])
        shots['first_page'], page = capture(c, run / 'screenshots')
        time.sleep(1.2)
        shots['held_page'], held = capture(c, run / 'screenshots')
        assert page.crop((0, 168, 320, 200)).tobytes() == held.crop((0, 168, 320, 200)).tobytes()
        assert state(c)['cycles_completed'] == first['cycles_completed'], 'Page advanced without acknowledgement'
        key(c, 32, 32)
        time.sleep(.2)
        assert state(c)['cycles_completed'] == first['cycles_completed'], 'Original text pages ignore Space'
        key(c, 13, 13)
        wait_for(c, lambda s: s['cycles_completed'] > first['cycles_completed'])
        shots['acknowledged'], final = capture(c, run / 'screenshots')
        assert page.crop((0, 168, 320, 200)).tobytes() != final.crop((0, 168, 320, 200)).tobytes()
        assert shape(final, 0, 24), 'Prompt missing after acknowledgement'
        c.close()
    except BaseException:
        c.abort()
        raise
    report = {'result': 'PASS', 'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'description': first['last_print'], 'screenshots': {k: str(v) for k, v in shots.items()}}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print('PASS: complete open-door echo and chapel page held until acknowledgement')


if __name__ == '__main__':
    main()
