#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Native Treasure Hunt save regressions from an isolated real-game checkpoint.

The seed must be a native CLI root containing genuine Disc 1 gameplay saves in
slots 1 and 2 owned by different CE sessions. No game state is synthesized.
"""

import argparse
import configparser
import hashlib
import json
from pathlib import Path
import shutil
import time

from test_cli_client import Client


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def inventory(root):
    return {p.name: digest(p) for p in (root / 'saves').iterdir() if p.is_file()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game_data', 'seed', 'root'):
        parser.add_argument('--' + name.replace('_', '-'), required=True, type=Path)
    args = parser.parse_args()
    seed = args.seed.resolve(strict=True)
    root = args.root.resolve()
    assert (seed / 'ce-test-cli.marker').read_text() == 'ce-test-cli/1\n'
    assert all((seed / 'saves' / f'cli-game.s{slot:02}').is_file() for slot in (1, 2))
    root.mkdir(parents=True, exist_ok=False)
    for name in ('profile.ini', 'ce-test-cli.marker'):
        assert not (seed / name).is_symlink()
        shutil.copyfile(seed / name, root / name)
    (root / 'saves').mkdir()
    for source in (seed / 'saves').iterdir():
        assert source.is_file() and not source.is_symlink()
        if source.name.startswith('cli-game.s00'):
            continue
        shutil.copyfile(source, root / 'saves' / source.name)
    profile = configparser.RawConfigParser()
    profile.optionxform = str
    profile.read(root / 'profile.ini')
    profile.set('scummvm', 'autosave_period', '3')
    with (root / 'profile.ini').open('w') as stream:
        profile.write(stream)
    original = {slot: digest(root / 'saves' / f'cli-game.s{slot:02}') for slot in (1, 2)}
    client = None
    try:
        client = Client(args.exe, root, args.extra, startup_slot=1)
        launch = dict(path=str(args.game_data.resolve()), platform='windows',
                      game='bluestreasurehunt', engine='scumm')
        for invalid in (-1, 1000, 2 ** 40, '1', 1.5):
            result = client.command('launch', **launch, save_slot=invalid, check=False)
            assert result.get('error') == 'invalid_save_slot', result
        client.launch(args.game_data.resolve(), 'windows', game='bluestreasurehunt', engine='scumm')
        state = client.command('wait', field='adapter.can_save', equals=True, timeout_ms=10000)
        room = state['adapter']['room']
        owner = state['session']
        assert state['adapter']['disc'] == 1 and owner
        metadata = client.command('input', kind='logical', action='save_policy_metadata')
        assert metadata['valid'] and metadata['automatic'] and metadata['protected']
        assert metadata['description'] == 'Autosave' and not metadata['deletable']
        before = inventory(root)
        rejected = []
        for operation, slots in [('manual', (-1, 0, 100)), ('automatic', (-1, 1, 99, 100))]:
            for slot in slots:
                result = client.command('input', kind='logical', action='save_policy_probe',
                                        operation=operation, slot=slot, check=False)
                assert result.get('error') == 'save_policy_rejected', result
                rejected.append([operation, slot])
        assert inventory(root) == before
        client.command('save', slot=3, description='Treasure Hunt native regression')
        client.command('input', kind='logical', action='save_policy_probe', operation='manual', slot=99)
        deadline = time.monotonic() + 35
        while not (root / 'saves' / 'cli-game.s00').exists():
            assert time.monotonic() < deadline, 'Periodic Autosave was not created'
            client.command('advance', frames=30)
        metadata = client.command('input', kind='logical', action='save_policy_metadata')
        assert metadata['automatic'] and metadata['protected'] and metadata['deletable']
        assert metadata['description'] == 'Autosave'
        entries = client.command('saves')['saves']
        autosave = next(entry for entry in entries if entry['chooser_slot'] == 0)
        assert autosave['session'] == owner and not autosave['manual_allowed']
        autosave_hash = digest(root / 'saves' / 'cli-game.s00')
        client.command('load', slot=2)
        state = client.command('advance', frames=5)
        assert state['session'] and state['session'] != owner
        client.command('load', slot=0)
        state = client.command('advance', frames=5)
        assert state['session'] == owner and state['adapter']['room'] == room
        assert digest(root / 'saves' / 'cli-game.s00') == autosave_hash
        client.close()
        client = Client(args.exe, root, args.extra, startup_slot=0)
        client.launch(args.game_data.resolve(), 'windows', game='bluestreasurehunt', engine='scumm')
        state = client.command('wait', field='adapter.can_save', equals=True, timeout_ms=10000)
        assert state['session'] == owner and state['adapter']['room'] == room
        assert digest(root / 'saves' / 'cli-game.s00') == autosave_hash
        assert all(digest(root / 'saves' / f'cli-game.s{slot:02}') == value for slot, value in original.items())
        client.close()
        client = None
        report = dict(exe_sha256=digest(args.exe), seed_save_sha256=original,
                      rejected_backend_operations=rejected, room=room,
                      periodic_autosave=True, cold_manual_restore=True,
                      cold_autosave_restore=True, non_destructive_autosave_load=True,
                      cross_session_ownership=True, coverage='Disc 1 seeded native gameplay; no complete playthrough')
        (root.parent / (root.name + '-result.json')).write_text(json.dumps(report, indent=2) + '\n')
        print(json.dumps(report, indent=2))
    finally:
        if client is not None:
            client.abort()


if __name__ == '__main__':
    main()
