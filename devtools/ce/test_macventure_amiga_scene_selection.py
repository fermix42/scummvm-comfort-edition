#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check rendered Amiga selection feedback at native object hit points.

Requires Pillow, installed game data and a fresh isolated root. Uses ordinary
clicks and Shift-clicks; diagnostic selection alone is insufficient to pass.
This bounded CE regression does not establish original-interpreter equivalence.
"""

import argparse
import configparser
import hashlib
import json
from pathlib import Path
import time

from PIL import Image

from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'data', 'root'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--game', required=True,
                        choices=('deja_vu', 'deja_vu2', 'shadowgate', 'uninvited'))
    parser.add_argument('--round-trip-exit', type=int,
                        help='Exercise an ordinary paired doorway and saved scene pixels')
    parser.add_argument('--expect-scene-shift', action='store_true',
                        help='Require a changed viewport after the normal round trip')
    parser.add_argument('--open-doorway', action='store_true',
                        help='Open the outbound doorway and close it after returning')
    args = parser.parse_args()
    if args.expect_scene_shift and args.round_trip_exit is None:
        parser.error('--expect-scene-shift requires --round-trip-exit')
    if args.root.exists() and any(args.root.iterdir()):
        parser.error('--root must be fresh and empty')
    exe = args.exe.resolve()
    client = Client(exe, args.root, Path(__file__).resolve().parents[2] / 'dists/engine-data')
    profile = configparser.ConfigParser()
    profile['scummvm'] = dict(autosave_period='0', confirm_exit='false',
                              enable_unsupported_game_warning='false',
                              disable_saved_screenshot_osd='true')
    profile['cli-game'] = dict(engineid='macventure', gameid=args.game, platform='amiga',
                               check_gamedata='false', path=str(args.data.resolve()))
    with (client.root / 'profile.ini').open('w', encoding='utf-8') as config:
        profile.write(config)
    result = dict(game=args.game, exe_sha256=hashlib.sha256(exe.read_bytes()).hexdigest(),
                  scope='Bounded native CE hit-point and rendered selection regression',
                  result='RUNNING', checks=[], frames=[])

    def state():
        return client.command('inspect')['adapter']

    def mouse(x, y, phase=None):
        client.command('input', kind='mouse_move', x=x, y=y)
        if phase:
            client.command('input', kind='mouse_button', x=x, y=y,
                           button=1, phase=phase)
        time.sleep(.1)

    def click(point):
        mouse(*point, 'down')
        mouse(*point, 'up')

    def capture(label):
        mouse(0, 0)
        before = set((client.root / 'screenshots').glob('*.png'))
        client.command('screenshot', label=label)
        added = set((client.root / 'screenshots').glob('*.png')) - before
        if len(added) != 1:
            raise AssertionError('Expected one captured frame')
        path = added.pop()
        result['frames'].append(dict(label=label, file=path.name,
                                     sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
        with Image.open(path) as image:
            return image.convert('RGB').resize((320, 200), Image.Resampling.NEAREST)

    def settle():
        deadline = time.monotonic() + 60
        while True:
            current = state()
            if current['save_allowed']:
                return current
            if time.monotonic() >= deadline:
                raise AssertionError('Game did not settle')
            if current['click_to_continue']:
                for phase in ('down', 'up'):
                    client.command('input', kind='key', key=13, ascii=13, phase=phase)
            time.sleep(.2)

    def control(title):
        button = next(button for button in state()['interface']['controls']
                      if button['title'] == title)
        left, top, right, bottom = button['bounds']
        click(((left + right) // 2, (top + bottom) // 2))

    def choose_exit(object_id):
        current = state()
        attributes = current['object_attributes_signed16'][object_id]
        if attributes[0] != current['room'] or not attributes[8] or attributes[11]:
            raise AssertionError(('Requested doorway is not visible in this room',
                                  object_id, current['room'], attributes[0]))
        window = next(window for window in current['interface']['windows']
                      if window['reference'] == 132)
        left, top, _, _ = window['bounds']
        click((left + 20, top + 4))
        left, top, _, _ = window['inner_bounds']
        click((left + attributes[9] + 2, top + attributes[10] + 2))

    def scene_rectangle():
        return tuple(next(window for window in state()['interface']['windows']
                          if window['reference'] == 129)['inner_bounds'])

    try:
        client.launch(args.data, 'amiga', args.game, engine='macventure')
        time.sleep(4)
        deadline = time.monotonic() + 60
        while True:
            current = state()
            if current['save_allowed']:
                break
            if time.monotonic() >= deadline:
                raise AssertionError('Opening did not settle')
            if current['click_to_continue']:
                for phase in ('down', 'up'):
                    client.command('input', kind='key', key=13, ascii=13, phase=phase)
            time.sleep(.2)
        main_window = next(window for window in current['interface']['windows']
                           if window['reference'] == 129)
        left, top, _, _ = main_window['bounds']
        click((left + 20, top + 4))
        current = state()
        main_window = next(window for window in current['interface']['windows']
                           if window['reference'] == 129)
        children = [child for child in main_window['children']
                    if child.get('visible') and child.get('clickable') and child.get('hit')][:6]
        if not children:
            raise AssertionError('No visible scene objects to exercise')
        for child in children:
            point = tuple(child['hit'])
            before = capture('before-selection')
            click(point)
            time.sleep(.25)
            selected = child['id'] in state()['selection']
            after = capture('selected')
            result['checks'].append(dict(object=child['id'], point=point, selected=selected,
                                         pixel_changed=before.getpixel(point) != after.getpixel(point)))
            client.command('input', kind='key', key=304, ascii=0, flags=4, phase='down')
            try:
                click(point)
            finally:
                client.command('input', kind='key', key=304, ascii=0, flags=0, phase='up')
            if state()['selection']:
                raise AssertionError('Normal Shift-click did not clear selection')
        if not all(check['selected'] and check['pixel_changed'] for check in result['checks']):
            raise AssertionError('A native hit point lacks rendered selection feedback')
        if args.round_trip_exit is not None:
            initial = settle()
            initial_room = initial['room']
            doorway = args.round_trip_exit
            paired = initial['object_attributes_signed16'][doorway][12]
            if not paired:
                raise AssertionError('Round trip requires a paired doorway')
            rectangle = scene_rectangle()
            initial_pixels = capture('initial-scene').crop(rectangle).tobytes()
            client.command('save', slot=1, description='Initial scene regression')
            if args.open_doorway:
                control('Open')
                choose_exit(doorway)
                settle()
            control('Go')
            choose_exit(doorway)
            if settle()['room'] == initial_room:
                raise AssertionError('Normal doorway travel did not leave the room')
            capture('destination-scene')
            control('Go')
            choose_exit(paired)
            if settle()['room'] != initial_room:
                raise AssertionError('Normal return did not reach the starting room')
            if args.open_doorway:
                control('Close')
                choose_exit(doorway)
                settle()
            returned_pixels = capture('returned-scene').crop(rectangle).tobytes()
            client.command('save', slot=2, description='Returned scene regression')
            for slot, expected in ((1, initial_pixels), (2, returned_pixels)):
                client.command('load', slot=slot)
                settle()
                if capture('restored-scene').crop(rectangle).tobytes() != expected:
                    raise AssertionError('Restoring the scene changed its rendered pixels')
            result['round_trip'] = dict(exit=doorway, paired_exit=paired,
                                        starting_room=initial_room,
                                        returned_scene_differs=initial_pixels != returned_pixels,
                                        saved_scene_pixels_preserved=True)
            if args.expect_scene_shift and initial_pixels == returned_pixels:
                raise AssertionError('The initial viewport persisted after normal travel')
        result['result'] = 'PASS'
    except BaseException as error:
        result.update(result='FAIL', error=repr(error))
        raise
    finally:
        if client.process.poll() is None:
            client.close()
        (client.root / 'scene-selection-result.json').write_text(
            json.dumps(result, indent=2) + '\n', encoding='utf-8')
        print(result['result'], result.get('error', ''), flush=True)


if __name__ == '__main__':
    main()
