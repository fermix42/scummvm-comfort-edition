#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise scoped Macintosh SCI0 save policy through production entry points.

Requires installed data, a fresh isolated root, and (for SQ3) a real stationary
gameplay checkpoint. No fixture bytes or game assets are included.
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
    p = argparse.ArgumentParser(description=__doc__)
    for name in ['exe', 'data', 'root']:
        p.add_argument('--' + name, required=True, type=Path)
    p.add_argument('--game', required=True, choices=['hoyle1', 'hoyle2', 'sq3'])
    p.add_argument('--checkpoint', type=Path)
    a = p.parse_args()
    if a.root.exists() and (not a.root.is_dir() or any(a.root.iterdir())):
        p.error('--root must be a fresh empty directory')
    if a.game == 'sq3' and not a.checkpoint:
        p.error('SQ3 requires --checkpoint')
    root = a.root.resolve()
    extra = Path(__file__).resolve().parents[2] / 'dists/engine-data'
    sha = lambda path: hashlib.sha256(path.read_bytes()).hexdigest()
    checkpoint_hash = sha(a.checkpoint) if a.checkpoint else None
    bootstrap = Client(a.exe.resolve(), root, extra)
    try:
        bootstrap.launch(a.data.resolve(), 'macintosh', game=a.game, engine='sci')
        time.sleep(2)
        bootstrap.close()
    except BaseException:
        bootstrap.abort()
        raise
    ini = configparser.ConfigParser(interpolation=None)
    ini.read(root / 'profile.ini')
    ini.set('scummvm', 'autosave_period', '1')
    ini.set('scummvm', 'gmm_save_enabled', 'true')
    with (root / 'profile.ini').open('w') as output:
        ini.write(output)
    if a.checkpoint:
        shutil.copy2(a.checkpoint, root / 'saves/cli-game.010')
    c = Client(a.exe.resolve(), root, extra)
    result = dict(game=a.game, exe_sha256=sha(a.exe), rejected=[])

    def state():
        return c.command('inspect')['adapter']

    def files():
        return {f.name: sha(f) for f in (root / 'saves').iterdir() if f.is_file()}

    def probe(operation, slot):
        return c.command('input', kind='logical', action='save_policy_probe',
                         operation=operation, slot=slot, check=False)

    def reject(operation, slot):
        before = files()
        response = probe(operation, slot)
        assert not response['ok'], (operation, slot, response)
        assert files() == before, ('rejected operation modified saves', operation, slot)
        result['rejected'].append(dict(operation=operation, slot=slot, response=response))

    def key(code, flags=0):
        for phase in ['down', 'up']:
            c.command('input', kind='key', key=code, ascii=code, flags=flags, phase=phase)
            time.sleep(.15)

    def click(x, y):
        c.command('input', kind='mouse_move', x=x, y=y)
        for phase in ['down', 'up']:
            c.command('input', kind='mouse_button', x=x, y=y, button=1, phase=phase)
            time.sleep(.15)

    def ego(s):
        return [(actor['x'], actor['y'], actor['view']) for actor in s['actors'] if actor['name'] == 'ego']

    try:
        c.launch(a.data.resolve(), 'macintosh', game=a.game, engine='sci')
        time.sleep(4)
        if a.game == 'sq3':
            c.command('load', slot=10)
            time.sleep(2)
        else:
            key(13)
            time.sleep(1)
            if a.game == 'hoyle1':
                key(13)
                time.sleep(1)
        initial = state()
        result['initial'] = initial
        assert initial['save_policy']['autosave_slot'] == -1
        permissions = {v['slot']: v['manual_allowed'] for v in initial['save_policy']['slots']}
        assert permissions == {-1: False, 0: a.game == 'sq3', 1: a.game == 'sq3',
                               99: a.game == 'sq3', 100: False}, permissions
        initial_saves = c.command('saves')['saves']
        assert not any(s['chooser_slot'] == 0 for s in initial_saves), initial_saves
        for slot in [-1, 0, 1, 99, 100]:
            reject('automatic', slot)
            if a.game != 'sq3' or slot in [-1, 100]:
                reject('manual', slot)
                reject('script', slot)
        for slot in [-1, 100]:
            reject('load', slot)
        reject('load', 0)  # nonexistent rows must not be loadable
        time.sleep(3)  # configured periodic autosave must remain disabled
        assert not (root / 'saves/cli-game.000').exists()
        if a.game == 'sq3':
            session_a = c.command('session_create', title='Mac policy A')['session']
            c.command('save', slot=0, description='Manual zero')
            assert probe('script', 1)['ok']
            c.command('save', slot=99, description='Manual upper bound')
            real = c.command('saves')['saves']
            for slot in [0, 1, 99]:
                row = next(row for row in real if row['chooser_slot'] == slot)
                assert row['manual_allowed'] and not row['write_protected'] and row['deletable']
                assert not row['autosave'] and row['session'] == session_a, row
            result['created'] = real
            for slot in [0, 1, 99]:
                reject('automatic', slot)  # occupied slots are equally protected
            saved = files()
            result['saved_ego'] = ego(state())
            c.command('session_create', title='Mac policy B')
            c.command('load', slot=0)
            time.sleep(1)
            assert c.command('inspect')['session'] == session_a
            assert ego(state()) == result['saved_ego']
            c.command('load', slot=10)
            time.sleep(1)
            assert c.command('inspect')['session'] == '', 'legacy load inherited a tracked session'
            c.command('load', slot=0)
            time.sleep(1)
            assert c.command('inspect')['session'] == session_a
            # Metadata/ownership may change on restore; existing save payloads may not.
            for name, digest in saved.items():
                if name.startswith('cli-game.') and name[-3:].isdigit():
                    assert sha(root / 'saves' / name) == digest
            key(105, 1)
            time.sleep(1)
            assert not state()['save_policy']['can_save']
            before = files()
            assert not c.command('save', slot=1, description='Forbidden inventory save', check=False)['ok']
            assert files() == before
            ui = state()['mac_application']
            click(ui['content_x'] + 273, ui['content_y'] + 148)
            time.sleep(.7)
            assert state()['save_policy']['can_save']
            c.close()
            c = Client(a.exe.resolve(), root, extra, transcript=root.parent / (root.name + '-cold.jsonl'))
            c.launch(a.data.resolve(), 'macintosh', game=a.game, engine='sci')
            time.sleep(3)
            c.command('load', slot=0)
            time.sleep(2)
            result['cold'] = state()
            assert ego(result['cold']) == result['saved_ego']
            assert c.command('inspect')['session'] == session_a
            for name, digest in saved.items():
                if name.startswith('cli-game.') and name[-3:].isdigit():
                    assert sha(root / 'saves' / name) == digest
        else:
            assert not list((root / 'saves').glob('cli-game.[0-9][0-9][0-9]'))
        c.command('screenshot')
        c.close()
        if a.checkpoint:
            assert sha(a.checkpoint) == checkpoint_hash
            assert sha(root / 'saves/cli-game.010') == checkpoint_hash
        result.update(exit_code=c.process.returncode, result='PASS')
        (root.parent / (root.name + '-receipt.json')).write_text(json.dumps(result, indent=2))
        print(json.dumps(dict(game=a.game, result='PASS', rejected=len(result['rejected']))))
    except BaseException:
        (root.parent / (root.name + '-failed.json')).write_text(json.dumps(result, indent=2))
        c.abort()
        raise


if __name__ == '__main__':
    main()
