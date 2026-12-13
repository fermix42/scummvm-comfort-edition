#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check CE snapshot boundaries with installed Macintosh Shadowgate data.

Uses normal opening-screen input and production save/load APIs. This is a
focused CE integration test, not full-game or interpreter-fidelity qualification.
"""
import argparse
import hashlib
import json
from pathlib import Path
import time

from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'data', 'root'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    root = args.root.resolve()
    if root.exists() and any(root.iterdir()):
        parser.error('--root must be fresh and empty')
    exe = args.exe.resolve()
    extra = Path(__file__).resolve().parents[2] / 'dists/engine-data'
    client = Client(exe, root, extra)

    def state():
        return client.command('inspect')['adapter']

    def click(x, y):
        client.command('input', kind='mouse_move', x=x, y=y)
        for phase in ('down', 'up'):
            client.command('input', kind='mouse_button', x=x, y=y, button=1, phase=phase)
            time.sleep(0.1)
        time.sleep(0.2)

    def digest(path):
        return hashlib.sha256(path.read_bytes()).hexdigest()

    def inventory():
        return {str(path.relative_to(root)): digest(path)
                for path in (root / 'saves').rglob('*') if path.is_file()}

    def world(snapshot):
        return snapshot['globals_signed16'], snapshot['object_attributes_signed16']

    def launch():
        client.launch(args.data.resolve(), 'macintosh', game='shadowgate', engine='macventure')

    try:
        launch()
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline:
            snapshot = state()
            if snapshot.get('click_to_continue') and snapshot.get('scripts', {}).get('recent_calls'):
                break
            time.sleep(0.2)
        else:
            raise AssertionError('Opening output did not reach a pending page')
        assert not snapshot['save_allowed']
        file_menu = next(menu for menu in snapshot['interface']['menus'] if menu['title'] == 'File')
        save_entries = [entry for entry in file_menu['entries']
                        if entry['title'] in ('Save', 'Save as...')]
        assert len(save_entries) == 2 and all(not entry['enabled'] for entry in save_entries)
        for phase in ('down', 'up'):
            client.command('input', kind='key', key=286, ascii=0, phase=phase)  # F5
        assert not client.command('inspect')['scummvm_dialog']
        before = inventory()
        assert not client.command('save', slot=1, description='Pending output', check=False)['ok']
        assert inventory() == before
        for _ in range(12):
            if not state()['click_to_continue']:
                break
            click(250, 42)
        assert state()['save_allowed']
        owner = client.command('session_create', title='Shadowgate save boundaries')['session']
        assert owner
        client.command('save', slot=1, description='Stable checkpoint')
        client.command('save', slot=999, description='Last manual slot')
        before = inventory()
        assert not client.command('save', slot=0, description='Reserved', check=False)['ok']
        assert inventory() == before
        baseline = world(state())
        # Select Examine, then the visible opening inventory object.
        click(167, 34)
        click(25, 81)
        assert world(state()) != baseline
        client.command('load', slot=1)
        time.sleep(1)
        assert world(state()) == baseline
        client.close()

        profile = root / 'profile.ini'
        configuration = profile.read_text()
        assert 'autosave_period=0' in configuration
        profile.write_text(configuration.replace('autosave_period=0', 'autosave_period=4'))
        client = Client(exe, root, extra, startup_slot=1)
        launch()
        time.sleep(1)
        assert world(state()) == baseline
        assert client.command('inspect')['session'] == owner
        deadline = time.monotonic() + 12
        while time.monotonic() < deadline:
            saves = client.command('saves')['saves']
            autosaves = [entry for entry in saves if entry['chooser_slot'] == 0 and entry['autosave']]
            if autosaves:
                assert autosaves[0]['write_protected']
                assert not autosaves[0]['manual_allowed']
                break
            time.sleep(0.2)
        else:
            raise AssertionError('No periodic autosave after cold restoration')
        autosave = root / 'saves' / 'cli-game.000'
        saved_hash = digest(autosave)
        client.command('load', slot=0)
        time.sleep(0.4)
        assert digest(autosave) == saved_hash
        assert world(state()) == baseline
        client.close()
        result = {'result': 'PASS', 'exe_sha256': digest(exe),
                  'scope': 'pending output, manual bounds, cold restore, sessions and periodic autosave'}
        root.with_suffix('.save-boundaries.json').write_text(json.dumps(result, indent=2))
        print(json.dumps(result))
    except BaseException:
        client.abort()
        raise


if __name__ == '__main__':
    main()
