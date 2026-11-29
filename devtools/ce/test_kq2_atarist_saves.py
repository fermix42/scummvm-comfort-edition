#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise ST CE keys, periodic autosave, reserved slot and cold loading."""
import argparse
import hashlib
import json
import time
from pathlib import Path
from test_cli_client import Client
from test_kq2_atarist import enter_game, key, say, text, state, wait_for, ego


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'artifacts'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    run = args.artifacts / 'run'
    c = Client(args.exe, run, args.extra)
    profile = ('[scummvm]\noriginalsaveload=true\nautosave_period={period}\nconfirm_exit=false\n'
               'enable_unsupported_game_warning=false\n[cli-game]\nengineid=agi\ngameid=kq2\n'
               f'platform=atari\npath={args.game.resolve()}\ncheck_gamedata=false\n')
    (run / 'profile.ini').write_text(profile.format(period=2))
    try:
        c.launch(args.game, 'atari', 'kq2', 'agi')
        title = wait_for(c, lambda s: s['room'] == 97)
        assert not title['can_save'] and not title['can_load']
        assert not c.command('save', slot=1, description='Unsafe intro', check=False)['ok']
        enter_game(c)
        ready = wait_for(c, lambda s: s['can_save'] and s['can_load'])
        auto = run / 'saves' / 'cli-game.000'
        deadline = time.monotonic() + 8
        while not auto.exists() and time.monotonic() < deadline:
            time.sleep(.1)
        assert auto.exists(), 'Periodic autosave did not create slot 0'
        # Finish the real periodic writer before comparing immutable bytes.
        # Otherwise a legitimate two-second autosave can change the hash
        # between the read and a rejected manual request. Keep the same owned
        # profile/saves and disable only the periodic writer for this phase.
        c.close()
        (run / 'profile.ini').write_text(profile.format(period=0))
        c = Client(args.exe, run, args.extra, transcript=args.artifacts / 'protection.jsonl')
        c.launch(args.game, 'atari', 'kq2', 'agi')
        enter_game(c)
        wait_for(c, lambda s: s['can_save'] and s['can_load'])
        before = hashlib.sha256(auto.read_bytes()).hexdigest()
        assert not c.command('save', slot=0, description='Manual overwrite', check=False)['ok']
        assert hashlib.sha256(auto.read_bytes()).hexdigest() == before
        assert not c.command('save', slot=-1, description='Invalid', check=False)['ok']
        # F2 recalls the last command; Enter must execute it again.
        say(c, 'look')
        wait_for(c, lambda s: s['last_print'] == 'You see nothing special.')
        serial = state(c)['print_serial']
        key(c, 283)
        key(c, 13, 13)
        wait_for(c, lambda s: s['print_serial'] > serial)
        # F5 opens the original manual chooser, whose first writable slot is 1.
        key(c, 286)
        wait_for(c, lambda s: s['inner_loop'] == 5)
        assert not state(c)['can_save'] and not state(c)['can_load']
        c.command('screenshot')
        key(c, 13, 13)
        wait_for(c, lambda s: s['inner_loop'] == 0)
        text(c, 'F5 manual')
        key(c, 13, 13)
        wait_for(c, lambda s: s['inner_loop'] == 6)
        key(c, 13, 13)
        wait_for(c, lambda s: s['can_save'])
        saves = c.command('saves')['saves']
        assert any(s['chooser_slot'] == 1 and s['description'] == 'F5 manual' for s in saves), saves
        assert any(s['chooser_slot'] == 0 and s['description'].startswith('Autosave') for s in saves), saves
        # Reserved in Save, but an existing autosave can be removed in Load,
        # matching Snatcher's established metadata policy.
        auto_meta = next(s for s in saves if s['chooser_slot'] == 0)
        assert not auto_meta['manual_allowed'] and auto_meta['write_protected']
        assert auto_meta['autosave'] and auto_meta['deletable']
        # F7 restore and F9 restart must open their own dialogs, not save.
        key(c, 288)
        wait_for(c, lambda s: s['inner_loop'] == 5)
        key(c, 27, 27)
        wait_for(c, lambda s: s['can_save'])
        key(c, 290)
        wait_for(c, lambda s: s['inner_loop'] == 6)
        key(c, 27, 27)
        wait_for(c, lambda s: s['can_save'])
        key(c, 275)
        c.command('advance', frames=8)
        key(c, 275)
        expected = ego(state(c))
        c.command('save', slot=2, description='API manual')
        c.close()
        (run / 'profile.ini').write_text(profile.format(period=0))
        c = Client(args.exe, run, args.extra, transcript=args.artifacts / 'cold.jsonl')
        c.launch(args.game, 'atari', 'kq2', 'agi')
        enter_game(c)
        wait_for(c, lambda s: s['can_load'])
        c.command('load', slot=2)
        actual = ego(wait_for(c, lambda s: s['can_save']))
        assert (actual['x'], actual['y']) == (expected['x'], expected['y']), (expected, actual)
        c.command('load', slot=0)
        restored_auto = wait_for(c, lambda s: s['room'] == 1 and s['can_save'])
        c.close()
    except BaseException:
        c.abort()
        raise
    report = {'result': 'PASS', 'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'periodic_autosave_slot': 0, 'manual_slot': 1, 'api_slot': 2,
              'reserved_slot_write_rejected': True, 'intro_blocked': True,
              'keys': {'F2': 'recall', 'F5': 'save', 'F7': 'restore', 'F9': 'restart'},
              'cold_restored_manual': actual, 'cold_restored_autosave_room': restored_auto['room']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print('PASS: F2/F5/F7/F9, periodic slot-0 autosave, manual protection and cold restores')


if __name__ == '__main__':
    main()
