#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise reserved slot 0 in the production modern list save chooser."""
import argparse
import hashlib
import json
import time
from pathlib import Path
from test_cli_client import Client
from test_kq2_atarist import enter_game, key


def wait_dialog(c, active):
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        if c.command('inspect')['scummvm_dialog'] == active:
            return
        time.sleep(.05)
    raise AssertionError('Modern chooser did not reach expected state')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'artifacts'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    for existing in (False, True):
        run = args.artifacts / ('occupied' if existing else 'empty')
        c = Client(args.exe, run, args.extra)
        (run / 'profile.ini').write_text(
            '[scummvm]\noriginalsaveload=false\ngui_saveload_chooser=list\n'
            f'autosave_period={2 if existing else 0}\nconfirm_exit=false\n'
            'enable_unsupported_game_warning=false\n[cli-game]\nengineid=agi\ngameid=kq2\n'
            f'platform=atari\npath={args.game.resolve()}\ncheck_gamedata=false\n')
        auto = run / 'saves' / 'cli-game.000'
        try:
            c.launch(args.game, 'atari', 'kq2', 'agi')
            enter_game(c)
            if existing:
                deadline = time.monotonic() + 8
                while not auto.exists() and time.monotonic() < deadline:
                    time.sleep(.05)
                assert auto.exists()
            key(c, 286)  # F5: production modern save chooser.
            wait_dialog(c, True)
            key(c, 278)  # Home selects slot 0 in the list.
            time.sleep(.15)
            c.command('screenshot')
            before = auto.read_bytes() if auto.exists() else None
            key(c, 13, 13)
            time.sleep(.2)
            assert c.command('inspect')['scummvm_dialog'], 'Reserved slot activated'
            assert (auto.read_bytes() if auto.exists() else None) == before
            c.command('screenshot')
            # Escape leaves list edit mode before it dismisses the dialog.
            key(c, 27, 27)
            key(c, 274)  # Writable slot 1, directly below reserved slot 0.
            key(c, 13, 13)
            for char in 'Manual slot 1':
                key(c, ord(char.lower()), ord(char))
            c.command('screenshot')
            key(c, 13, 13)
            wait_dialog(c, False)
            assert (run / 'saves' / 'cli-game.001').exists(), 'Modern manual save failed'
            assert not auto.exists() if not existing else auto.read_bytes() == before
            c.command('load', slot=1)
            c.close()
        except BaseException:
            c.abort()
            raise
    (args.artifacts / 'summary.json').write_text(json.dumps({
        'result': 'PASS', 'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
        'chooser': 'modern list', 'empty_slot_0_blocked': True,
        'occupied_autosave_0_blocked': True, 'manual_slot_1_saved_and_loaded': True,
        'evidence': 'empty/screenshots and occupied/screenshots'}, indent=2) + '\n')
    print('PASS: modern chooser blocks empty/occupied slot 0; manual slot 1 works')


if __name__ == '__main__':
    main()
