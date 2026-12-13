#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise real CE chooser input using an owned Treasure Hunt player-A seed.

The seed has two CE sessions (A first, B second), slots 1/2 and an optional
Autosave. Coordinates describe the native 640x480 overlay, never the desktop.
"""

import argparse
import configparser
import hashlib
import json
from pathlib import Path
import shutil
import time

from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game_data', 'seed', 'root'):
        parser.add_argument('--' + name.replace('_', '-'), required=True, type=Path)
    parser.add_argument('--layout', choices=('list', 'grid'), required=True)
    parser.add_argument('--occupied', action='store_true')
    args = parser.parse_args()
    root = args.root.resolve()
    assert (args.seed / 'ce-test-cli.marker').read_text() == 'ce-test-cli/1\n'
    root.mkdir(parents=True, exist_ok=False)
    for name in ('profile.ini', 'ce-test-cli.marker'):
        shutil.copyfile(args.seed / name, root / name)
    shutil.copytree(args.seed / 'saves', root / 'saves')
    if not args.occupied:
        for path in (root / 'saves').glob('cli-game.s00*'):
            path.unlink()
    profile = configparser.RawConfigParser()
    profile.optionxform = str
    profile.read(root / 'profile.ini')
    profile.set('scummvm', 'autosave_period', '0')
    profile.set('scummvm', 'gui_saveload_chooser', args.layout)
    with (root / 'profile.ini').open('w') as stream:
        profile.write(stream)
    client = Client(args.exe, root, args.extra, startup_slot=1)

    def input_event(**fields):
        client.command('input', **fields)
        # GUI loops do not advance engine frames. Allow their normal event pump.
        time.sleep(0.03)

    def key(code, ascii_code=None):
        for phase in ('down', 'up'):
            input_event(kind='key', key=code, ascii=code if ascii_code is None else ascii_code, phase=phase)

    def click(x, y):
        input_event(kind='mouse_move', x=x, y=y)
        for phase in ('down', 'up'):
            input_event(kind='mouse_button', button=1, x=x, y=y, phase=phase)

    def menu(y):
        for phase in ('down', 'up'):
            input_event(kind='action', map='engine-default', action='MENU', phase=phase)
        client.command('wait', field='scummvm_dialog', equals=True, timeout_ms=10000)
        click(320, y)

    def files():
        return {p.name: p.read_bytes() for p in (root / 'saves').glob('cli-game.s*')}

    def load_session_a():
        menu(180)
        click(320, 44)
        click(180, 30)

    try:
        client.launch(args.game_data.resolve(), 'windows', game='bluestreasurehunt', engine='scumm')
        client.command('wait', field='adapter.can_save', equals=True, timeout_ms=10000)
        before = files()
        menu(208)
        reserved = (320, 100) if args.layout == 'grid' else (70, 52)
        click(*reserved)
        key(13)
        assert client.command('inspect')['scummvm_dialog']
        assert files() == before
        client.command('screenshot', label='reserved-' + args.layout)
        locked = (100, 250) if args.layout == 'grid' else (70, 88)
        click(*locked)
        key(13)
        assert files() == before, 'Another session became writable'
        if args.layout == 'list':
            click(70, 106)
            key(117, 85)
            click(570, 450)
            client.command('wait', field='scummvm_dialog', equals=False, timeout_ms=10000)
            manual = root / 'saves' / 'cli-game.s03'
            assert manual.is_file()
            load_session_a()
            click(70, 153)
            click(310, 450)
            click(260, 255)
            assert not manual.exists()
            if args.occupied:
                autosave = root / 'saves' / 'cli-game.s00'
                saved = autosave.read_bytes()
                click(70, 98)
                click(570, 450)
                client.command('wait', field='scummvm_dialog', equals=False, timeout_ms=10000)
                client.command('advance', frames=5)
                assert autosave.read_bytes() == saved
                load_session_a()
                click(70, 98)
                click(310, 450)
                click(260, 255)
                assert not autosave.exists()
                metadata = client.command('input', kind='logical', action='save_policy_metadata')
                assert metadata['protected'] and not metadata['deletable']
        client.close()
        client = None
        report = dict(exe_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                      layout=args.layout, occupied=args.occupied, reserved_row_protected=True,
                      other_session_protected=True, manual_save_and_delete=args.layout == 'list',
                      autosave_restore_and_delete=args.layout == 'list' and args.occupied)
        (root.parent / (root.name + '-result.json')).write_text(json.dumps(report, indent=2) + '\n')
        print(json.dumps(report, indent=2))
    finally:
        if client is not None:
            client.abort()


if __name__ == '__main__':
    main()
