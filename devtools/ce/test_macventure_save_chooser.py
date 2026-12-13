#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise shared chooser slot protection with real MacVenture GUI input."""
import argparse
import configparser
import hashlib
import json
from pathlib import Path
import struct
import time

from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'data', 'root'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--game', choices=('deja_vu', 'deja_vu2', 'shadowgate', 'uninvited'), required=True)
    parser.add_argument('--platform', choices=('amiga', 'macintosh'), required=True)
    parser.add_argument('--view', choices=('list', 'grid'), required=True)
    args = parser.parse_args()
    if args.root.exists() and any(args.root.iterdir()):
        parser.error('--root must be fresh and empty')
    root = args.root.resolve()
    c = Client(args.exe.resolve(), root, Path(__file__).resolve().parents[2] / 'dists/engine-data')
    result = dict(candidate_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                  platform=args.platform, game=args.game, view=args.view,
                  scope='Native CE shared save chooser; no original-equivalence or route credit',
                  screenshots=[], result='RUNNING')

    def key(code, ascii_value=0):
        for phase in ('down', 'up'):
            c.command('input', kind='key', key=code, ascii=ascii_value, phase=phase)
            time.sleep(.08)

    def text(value):
        for char in value:
            key(ord(char.lower()), ord(char))

    def click(x, y):
        c.command('input', kind='mouse_move', x=x, y=y)
        for phase in ('down', 'up'):
            c.command('input', kind='mouse_button', x=x, y=y, button=1, phase=phase)
            time.sleep(.12)
        time.sleep(.3)

    def dialog(expected):
        time.sleep(.4)
        assert c.command('inspect')['scummvm_dialog'] == expected

    def screenshot(label):
        c.command('screenshot')
        time.sleep(.15)
        path = sorted((root / 'screenshots').glob('*.png'))[-1]
        width, height = struct.unpack('>II', path.read_bytes()[16:24])
        result['screenshots'].append(dict(label=label, file=path.name,
                                         sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
        return width, height

    def digest(slot):
        return hashlib.sha256((root / 'saves' / f'cli-game.{slot:03}').read_bytes()).hexdigest()

    def dismiss():
        for unused in range(4):
            if not c.command('inspect')['scummvm_dialog']:
                return
            key(27, 27)
            time.sleep(.2)
        dialog(False)

    def open_save():
        key(286)
        dialog(True)
        if args.view == 'list':
            key(278)

    try:
        profile = configparser.ConfigParser()
        compact_grid = args.view == 'grid' and args.platform == 'macintosh'
        profile['scummvm'] = dict(gui_saveload_chooser=args.view, gui_scale='50' if compact_grid else '100',
                                  autosave_period='0', confirm_exit='false',
                                  enable_unsupported_game_warning='false',
                                  ce_achievements_popups_enabled='false')
        profile['cli-game'] = dict(engineid='macventure', gameid=args.game,
                                   platform=args.platform, path=str(args.data.resolve()),
                                   check_gamedata='false')
        with (root / 'profile.ini').open('w') as config:
            profile.write(config)
        c.launch(args.data.resolve(), args.platform, game=args.game, engine='macventure')
        deadline = time.monotonic() + 40
        while True:
            state = c.command('inspect')['adapter']
            if state.get('save_allowed'):
                break
            assert time.monotonic() < deadline, 'No stable save boundary'
            if state.get('click_to_continue'):
                controls = next(window for window in state['interface']['windows']
                                if window['reference'] == 128)
                left, top, right, bottom = controls['inner_bounds']
                click((left + right) // 2, (top + bottom) // 2)
            time.sleep(.1)
        owner_a = c.command('session_create', title='Chooser A')['session']
        for slot in (1, 7):
            c.command('save', slot=slot, description=f'Chooser A {slot}')
        owner_b = c.command('session_create', title='Chooser B')['session']
        c.command('save', slot=8, description='Chooser B 8')
        foreign = {slot: digest(slot) for slot in (1, 7)}
        original_eight = digest(8)

        open_save()
        width, height = screenshot('foreign-slots')
        row_top, row_step = (46, 15) if width < 640 else (52, 18)
        result['overlay_size'] = [width, height]
        c.command('input', kind='mouse_move', x=width - 1, y=height - 1)
        rejected = c.command('input', kind='mouse_move', x=width, y=height - 1, check=False)
        assert rejected.get('error') == 'invalid_coordinates'
        if args.view == 'list':
            click(100, row_top + row_step)
        else:
            click(250, 50) if compact_grid else click(530, 100)
        if args.view == 'list':
            text('Blocked')
            key(13, 13)
        dialog(True)
        screenshot('foreign-activation-rejected')
        assert all(digest(slot) == value for slot, value in foreign.items())
        assert digest(8) == original_eight
        dismiss()

        open_save()
        if args.view == 'list':
            click(100, row_top + 2 * row_step)
        else:
            click(50, 50) if compact_grid else click(100, 100)
        screenshot('new-manual-slot')
        text('UI manual two')
        key(13, 13)
        dialog(False)
        assert (root / 'saves/cli-game.002').exists(), 'New save reused an occupied slot'
        assert all(digest(slot) == value for slot, value in foreign.items())
        first_two = digest(2)

        open_save()
        if args.view == 'list':
            click(100, row_top + 8 * row_step)
        else:
            click(50, 130) if compact_grid else click(530, 270)
        text('x')
        key(13, 13)
        dialog(False)
        assert digest(8) != original_eight, 'Own-slot overwrite did not occur'
        own_eight = digest(8)

        open_save()
        if args.view == 'list':
            click(100, row_top + 3 * row_step)
        else:
            click(50, 50) if compact_grid else click(100, 100)
        text('Cancelled')
        dismiss()
        assert not (root / 'saves/cli-game.003').exists()
        assert digest(2) == first_two and digest(8) == own_eight

        open_save()
        if args.view == 'list':
            click(100, row_top)
            key(13, 13)
        else:
            click(150, 50) if compact_grid else click(310, 100)
        dialog(True)
        screenshot('reserved-zero')
        assert not (root / 'saves/cli-game.000').exists()
        dismiss()
        rows = c.command('saves')['saves']
        for slot, owner in ((1, owner_a), (7, owner_a), (2, owner_b), (8, owner_b)):
            assert next(row for row in rows if row['display_slot'] == slot)['session'] == owner
        assert all(digest(slot) == value for slot, value in foreign.items())
        result.update(result='PASS', foreign_files_unchanged=True, next_free_slot=2,
                      own_overwrite=True, cancel_unchanged=True, reserved_zero_rejected=True,
                      overlay_coordinates_bounded=True, saves=rows)
    except BaseException as error:
        result.update(result='FAIL', error=repr(error))
        raise
    finally:
        if c.process.poll() is None:
            c.close()
        (root.parent / (root.name + '-result.json')).write_text(json.dumps(result, indent=2))
        print(result['result'], result.get('error', ''), flush=True)


if __name__ == '__main__':
    main()
