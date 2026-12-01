#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise BRA's game menu and shared list/grid Save/Load chooser.

Requires a real CE BRA checkpoint from test_bra_save_policy.py. Input goes only
through the isolated native CLI; the checkpoint and original data are unchanged.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import time
from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'data', 'checkpoint', 'root'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--platform', choices=('dos', 'amiga'), required=True)
    parser.add_argument('--view', choices=('list', 'grid'), required=True)
    parser.add_argument('--original-preference', action='store_true')
    args = parser.parse_args()
    if args.root.exists() and any(args.root.iterdir()):
        parser.error('--root must be fresh and empty')
    root = args.root.resolve()
    exe = args.exe.resolve()
    extra = Path(__file__).resolve().parents[2] / 'dists/engine-data'
    client = Client(exe, root, extra, offscreen=True)
    shutil.copy2(args.checkpoint, root / 'saves/bra.099')
    sha = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
    source_hash = sha(args.checkpoint)
    (root / 'profile.ini').write_text(
        '[scummvm]\nconfirm_exit=false\nconsole=false\n'
        'enable_unsupported_game_warning=false\nautosave_period=0\n'
        f'gui_saveload_chooser={args.view}\n'
        f'gui_scale={50 if args.view == "grid" else 100}\n'
        f'originalsaveload={str(args.original_preference).lower()}\n'
        f'[cli-game]\nengineid=parallaction\ngameid=bra\nplatform={args.platform}\n'
        f'path={args.data.resolve()}\ncheck_gamedata=false\n')

    def state():
        return client.command('inspect')

    def key(code, ascii_value=None):
        for phase in ('down', 'up'):
            client.command('input', kind='key', key=code,
                           ascii=code if ascii_value is None else ascii_value, phase=phase)
            time.sleep(.05)

    def click(x, y):
        client.command('input', kind='mouse_move', x=x, y=y)
        for phase in ('down', 'up'):
            client.command('input', kind='mouse_button', x=x, y=y, button=1, phase=phase)
            time.sleep(.08)

    def dialog(expected):
        time.sleep(.4)
        assert state()['scummvm_dialog'] == expected, state()

    def open_save():
        click(330, 85)
        dialog(True)
        if args.view == 'list':
            key(278, 0)  # Home: the Save chooser remembers its previous scroll.

    try:
        client.launch(args.data.resolve(), args.platform, 'bra', 'parallaction')
        time.sleep(35)
        client.command('load', slot=99)
        time.sleep(1)
        saved = state()['adapter']
        session = client.command('session_create', title='BRA chooser policy')['session']
        for phase in ('down', 'up'):
            client.command('input', kind='action', map='parallaction', action='MENU', phase=phase)
        time.sleep(.4)
        zero = root / 'saves/bra.001'
        open_save()
        assert not zero.exists()
        click(80, 52) if args.view == 'list' else click(150, 50)
        key(13)
        dialog(True)
        assert not (root / 'saves/bra.000').exists()
        for _ in range(3):
            if not state()['scummvm_dialog']:
                break
            key(27)
        open_save()
        client.command('screenshot')
        click(80, 70) if args.view == 'list' else click(53, 50)
        key(ord('z'))
        key(13)
        dialog(False)
        first_hash = sha(zero)
        row = next(r for r in client.command('saves')['saves'] if r['chooser_slot'] == 1)
        assert row['manual_allowed'] and not row['write_protected'] and not row['autosave']
        assert row['deletable'] and row['session'] == session
        open_save()
        click(80, 70) if args.view == 'list' else click(150, 50)
        if args.view == 'list':
            key(279, 0)
        key(ord('x'))
        key(13)
        dialog(False)
        assert sha(zero) != first_hash
        overwritten_hash = sha(zero)
        open_save()
        for _ in range(3):
            if not state()['scummvm_dialog']:
                break
            key(27)
        dialog(False)
        assert sha(zero) == overwritten_hash
        click(250, 160)
        time.sleep(.4)
        client.command('input', kind='logical', action='save_policy_probe', operation='automatic', slot=0)
        auto = root / 'saves/bra.000'
        auto_hash = sha(auto)
        for phase in ('down', 'up'):
            client.command('input', kind='action', map='parallaction', action='MENU', phase=phase)
        time.sleep(.4)
        open_save()
        click(80, 52) if args.view == 'list' else click(150, 50)
        key(13)
        dialog(True)
        assert sha(auto) == auto_hash
        for _ in range(3):
            if not state()['scummvm_dialog']:
                break
            key(27)
        click(165, 160)
        dialog(True)
        client.command('screenshot')
        click(80, 76) if args.view == 'list' else click(53, 75)
        if args.view == 'list':
            key(13)
        dialog(False)
        time.sleep(.6)
        loaded = state()['adapter']
        for field in ('part', 'location', 'character', 'x', 'y', 'global_flags', 'inventory'):
            assert saved[field] == loaded[field], (field, saved, loaded)
        assert loaded['input_mode'] == 0
        assert sha(zero) == overwritten_hash
        assert sha(root / 'saves/bra.099') == source_hash and sha(args.checkpoint) == source_hash
        client.command('screenshot')
        deleted = False
        if args.view == 'list':
            for phase in ('down', 'up'):
                client.command('input', kind='action', map='parallaction', action='MENU', phase=phase)
            time.sleep(.4)
            click(165, 160)
            dialog(True)
            click(80, 76)
            key(127)  # List widget requests deletion through the normal handler.
            key(13)
            time.sleep(.5)
            assert not auto.exists()
            assert sha(zero) == overwritten_hash
            assert not any(r['chooser_slot'] == 0 for r in client.command('saves')['saves'])
            key(27)
            dialog(False)
            assert sha(root / 'saves/bra.099') == source_hash
            deleted = True
        client.close()
        result = dict(result='PASS', exe_sha256=sha(exe), platform=args.platform,
                      view=args.view, original_preference=args.original_preference,
                      first_save=row, overwrite=True, cancel=True, restore=True,
                      checkpoint_unchanged=True, autosave_deleted=deleted)
        (root.parent / (root.name + '-receipt.json')).write_text(json.dumps(result, indent=2))
        print('PASS:', args.platform, args.view, args.original_preference)
    except BaseException:
        client.abort()
        raise


if __name__ == '__main__':
    main()
