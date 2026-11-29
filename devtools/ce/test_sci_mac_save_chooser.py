#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Real-input SQ3 Macintosh shared list/grid saves with both dialog preferences."""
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
    for name in ['exe', 'data', 'checkpoint', 'root']:
        p.add_argument('--' + name, required=True, type=Path)
    p.add_argument('--view', choices=['list', 'grid'], default='list')
    p.add_argument('--original-preference', action='store_true')
    a = p.parse_args()
    if a.root.exists() and (not a.root.is_dir() or any(a.root.iterdir())):
        p.error('--root must be fresh and empty')
    root = a.root.resolve()
    extra = Path(__file__).resolve().parents[2] / 'dists/engine-data'
    sha = lambda f: hashlib.sha256(f.read_bytes()).hexdigest()
    source_hash = sha(a.checkpoint)
    c = Client(a.exe.resolve(), root, extra)
    try:
        c.launch(a.data.resolve(), 'macintosh', game='sq3', engine='sci')
        time.sleep(2)
        c.close()
    except BaseException:
        c.abort()
        raise
    ini = configparser.ConfigParser(interpolation=None)
    ini.read(root / 'profile.ini')
    for key, value in dict(originalsaveload=str(a.original_preference).lower(),
                           gui_saveload_chooser=a.view, gui_scale='50' if a.view == 'grid' else '100',
                           gmm_save_enabled='true', autosave_period='1').items():
        ini.set('scummvm', key, value)
    with (root / 'profile.ini').open('w') as f:
        ini.write(f)
    shutil.copy2(a.checkpoint, root / 'saves/cli-game.010')
    c = Client(a.exe.resolve(), root, extra)
    result = dict(exe_sha256=sha(a.exe), view=a.view, original_preference=a.original_preference)

    def key(code, ascii_value=None, flags=0):
        for phase in ['down', 'up']:
            c.command('input', kind='key', key=code, ascii=code if ascii_value is None else ascii_value,
                      flags=flags, phase=phase)
            time.sleep(.15)

    def click(x, y):
        c.command('input', kind='mouse_move', x=x, y=y)
        for phase in ['down', 'up']:
            c.command('input', kind='mouse_button', x=x, y=y, button=1, phase=phase)
            time.sleep(.15)

    def state():
        return c.command('inspect')

    def shot():
        time.sleep(2.5)
        c.command('screenshot')

    def dialog(expected):
        time.sleep(.5)
        assert state()['scummvm_dialog'] == expected, state()

    def text(value):
        for ch in value:
            key(ord(ch))

    def ego(s):
        return [(v['x'], v['y'], v['view']) for v in s['adapter']['actors'] if v['name'] == 'ego']

    try:
        c.launch(a.data.resolve(), 'macintosh', game='sq3', engine='sci')
        time.sleep(3)
        c.command('load', slot=10)
        time.sleep(2)
        c.command('session_create', title='Mac chooser policy')
        result['restored'] = state()
        zero = root / 'saves/cli-game.000'
        key(115, flags=1)
        dialog(True)
        assert not zero.exists(), 'save occurred before chooser confirmation'
        shot()
        if a.view == 'list':
            click(86, 47)
            text('Mouse zero')
            shot()
            click(460, 332)
        else:
            click(53, 50)  # New Save tile; first free writable slot is zero
            text('Grid zero')
            shot()
            key(13)
        dialog(False)
        assert zero.exists()
        first_hash = sha(zero)
        result['first_save'] = c.command('saves')
        row = next(v for v in result['first_save']['saves'] if v['chooser_slot'] == 0)
        assert row['manual_allowed'] and not row['write_protected'] and not row['autosave']
        key(115, flags=1)
        dialog(True)
        shot()
        if a.view == 'list':
            click(86, 47)
            key(279, 0)
        else:
            click(150, 50)  # occupied slot zero follows New Save
        text('x')
        key(13)  # keyboard confirmation must permit this ordinary manual slot
        dialog(False)
        assert sha(zero) != first_hash
        saved_hash = sha(zero)
        result['overwritten'] = c.command('saves')
        key(115, flags=1)
        dialog(True)
        for _ in range(3):
            if not state()['scummvm_dialog']:
                break
            key(27)
        dialog(False)
        assert sha(zero) == saved_hash
        key(276, 0)
        time.sleep(.6)
        key(261, 0)
        assert ego(state()) != ego(result['restored'])
        key(111, flags=1)
        dialog(True)
        shot()
        click(86, 90) if a.view == 'list' else click(53, 75)
        if a.view == 'list':
            key(13)
        dialog(False)
        time.sleep(1)
        result['loaded'] = state()
        assert ego(result['loaded']) == ego(result['restored'])
        assert sha(zero) == saved_hash
        assert sha(root / 'saves/cli-game.010') == source_hash and sha(a.checkpoint) == source_hash
        if a.view == 'list':
            # Delete only the save created by this test, through the shared
            # Load chooser. The supplied legacy checkpoint stays untouched.
            key(111, flags=1)
            dialog(True)
            click(86, 90)
            click(286, 332)
            shot()
            key(13)
            time.sleep(.7)
            assert not zero.exists()
            assert not any(v['chooser_slot'] == 0 for v in c.command('saves')['saves'])
            key(27)
            dialog(False)
            result['manual_zero_deleted'] = True
            assert sha(root / 'saves/cli-game.010') == source_hash
        shot()
        c.close()
        result.update(result='PASS', exit_code=c.process.returncode)
        (root.parent / (root.name + '-receipt.json')).write_text(json.dumps(result, indent=2))
        print(json.dumps(dict(view=a.view, original_preference=a.original_preference, result='PASS')))
    except BaseException:
        (root.parent / (root.name + '-failed.json')).write_text(json.dumps(result, indent=2))
        c.abort()
        raise


if __name__ == '__main__':
    main()
