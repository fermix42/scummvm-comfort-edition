#!/usr/bin/env python3
"""Capture both pickers against copied session saves, preserving every save byte."""
import argparse
import configparser
import hashlib
import json
from pathlib import Path
import shutil
import time

from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser()
    for name in ('exe', 'data', 'extra', 'previous', 'artifacts'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--remember-position', action='store_true')
    parser.add_argument('--mode', choices=('grid', 'list'), required=True)
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    root = args.artifacts.resolve()
    run = root / 'run'
    client = Client(args.exe.resolve(), run, args.extra.resolve(), offscreen=False)

    def key(code):
        for phase in ('down', 'up'):
            client.command('input', kind='key', key=code, ascii=code if code < 128 else 0,
                           phase=phase, map_physical=True)
            time.sleep(.05)

    try:
        shutil.copytree(args.previous / 'run/saves', run / 'saves', dirs_exist_ok=True)
        profile = configparser.ConfigParser(interpolation=None)
        profile.read(args.previous / 'run/profile.ini', encoding='utf-8')
        profile['scummvm']['autosave_period'] = '0'
        profile['scummvm']['gui_saveload_chooser'] = args.mode
        profile['cli-game'].pop('save_slot', None)
        if not args.remember_position:
            profile['cli-game'].pop('gui_saveload_last_pos', None)
        with (run / 'profile.ini').open('w', encoding='utf-8') as output:
            profile.write(output)
        preserved = {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in (run / 'saves').iterdir()
                     if (len(p.suffix) == 4 and p.suffix[1:].isdigit()) or '.ce-achievements.json' in p.name}
        client.launch(args.data.resolve(), 'dos', game='castlemaster', engine='freescape')
        time.sleep(1)
        key(32)
        time.sleep(.3)
        key(13)
        time.sleep(.3)
        key(ord('1'))
        deadline = time.monotonic() + 12
        while not client.command('inspect')['adapter']['playing']:
            assert time.monotonic() < deadline, 'Did not reach gameplay'
            time.sleep(.1)
        rows = client.command('saves')['saves']
        for row in rows:
            assert row['display_slot'] == int(row['file'].rsplit('.', 1)[1]), row
            assert row['chooser_slot'] >= 1000, row
        for slot in (0, 1):
            matches = [r for r in rows if r['display_slot'] == slot]
            assert len({r['session'] for r in matches}) >= 2, matches
            assert len({r['chooser_slot'] for r in matches}) == len(matches)
        key(288)
        time.sleep(.5)
        assert client.command('inspect')['scummvm_dialog']
        if args.mode == 'list':
            client.command('screenshot')  # Capture remembered scroll position before selecting a row.
            time.sleep(2.6)
            y = 100
            for phase in ('down', 'up'):
                client.command('input', kind='mouse_button', x=100, y=y, button=1, phase=phase)
            key(278)  # Home selects the first row and displays its save metadata.
            time.sleep(.2)
        client.command('screenshot')
        key(27)
        assert not client.command('inspect')['scummvm_dialog']
        client.close()
        for name, digest in preserved.items():
            assert hashlib.sha256((run / 'saves' / name).read_bytes()).hexdigest() == digest, name
        result = dict(status='PASS', mode=args.mode, remember_position=args.remember_position, saves=rows, preserved_files=preserved,
                      executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                      checks=['actual slots 0/1 in two sessions', 'distinct file handles retained',
                              'real picker captured', 'all copied saves and sidecars unchanged'])
        (root / 'receipt.json').write_text(json.dumps(result, indent=2))
        print(json.dumps(result, indent=2))
    finally:
        client.abort()


if __name__ == '__main__':
    main()
