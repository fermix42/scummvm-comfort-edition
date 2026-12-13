#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check Amiga menu input, captured feedback and native save boundaries.

Requires Pillow, installed game data and a fresh isolated root. Captures support
separate presentation review; this test does not establish original equivalence.
"""

import argparse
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
    parser.add_argument('--expected-resources', type=Path,
                        help='Independent private expectation directory; never mounted by CE')
    args = parser.parse_args()
    expectations = args.expected_resources or args.data
    if args.root.exists() and any(args.root.iterdir()):
        parser.error('--root must be fresh and empty')
    exe = args.exe.resolve()
    client = Client(exe, args.root, Path(__file__).resolve().parents[2] / 'dists/engine-data')
    (client.root / 'profile.ini').write_text(
        '[scummvm]\ndisable_saved_screenshot_osd=true\nautosave_period=0\n'
        'confirm_exit=false\nenable_unsupported_game_warning=false\n\n'
        '[cli-game]\nengineid=macventure\ngameid=' + args.game + '\n'
        'platform=amiga\ncheck_gamedata=false\npath=' + str(args.data.resolve()) + '\n',
        encoding='utf-8')
    frames = []

    def state():
        return client.command('inspect')['adapter']

    def mouse(x, y, phase=None, button=2):
        client.command('input', kind='mouse_move', x=x, y=y)
        if phase:
            client.command('input', kind='mouse_button', x=x, y=y,
                           button=button, phase=phase)
        time.sleep(0.1)

    def capture(label):
        directory = client.root / 'screenshots'
        before = set(directory.glob('*.png'))
        client.command('screenshot', label=label)
        added = set(directory.glob('*.png')) - before
        if len(added) != 1:
            raise AssertionError('Expected one captured frame')
        path = added.pop()
        frames.append({'label': label, 'screenshot': path.name})
        with Image.open(path) as frame:
            return frame.convert('RGB')

    def crop(frame, bounds):
        left, top, right, bottom = bounds
        return frame.crop((int(left * frame.width / 320), int(top * frame.height / 200),
                           int(right * frame.width / 320), int(bottom * frame.height / 200)))

    def snapshot(current):
        return (current['room'], current['object_attributes_signed16'],
                current['globals_signed16'], current['random_seed'], current['console_tail'])

    try:
        client.launch(args.data, 'amiga', args.game, engine='macventure')
        time.sleep(4)
        deadline = time.monotonic() + 60
        while time.monotonic() < deadline:
            current = state()
            scene = next(w for w in current['interface']['windows'] if w['reference'] == 129)
            if scene['object'] and current['click_to_continue']:
                break
            if current['click_to_continue']:
                for phase in ('down', 'up'):
                    client.command('input', kind='key', key=13, ascii=13, phase=phase)
            time.sleep(0.2)
        else:
            raise AssertionError('Opening provides no GUI continuation coverage')
        mouse(160, 100, 'down')
        disabled = capture('continuation-menu-bar')
        # The native SDL capture may retain its software cursor at the corner.
        strip = crop(disabled, (20, 0, 320, 10))
        if any(min(strip.getpixel((x, y))) < 245
               for y in range(strip.height) for x in range(strip.width)):
            raise AssertionError('Continuation menu bar contains active headings')
        mouse(160, 100, 'up')
        deadline = time.monotonic() + 60
        while time.monotonic() < deadline:
            current = state()
            if current['save_allowed']:
                break
            if current['click_to_continue']:
                for phase in ('down', 'up'):
                    client.command('input', kind='key', key=13, ascii=13, phase=phase)
            time.sleep(0.2)
        else:
            raise AssertionError('Opening did not settle')
        client.command('save', slot=101, description='Menu boundary baseline')
        save = client.root / 'saves/cli-game.101'
        saved_hash = hashlib.sha256(save.read_bytes()).hexdigest()
        baseline = snapshot(state())
        mouse(160, 100)
        idle = capture('idle')
        mouse(160, 100, 'down')
        bar = capture('bar-only')
        if crop(idle, (44, 10, 140, 57)).tobytes() != crop(bar, (44, 10, 140, 57)).tobytes():
            raise AssertionError('Right press over gameplay opened a dropdown')
        if state()['save_allowed']:
            raise AssertionError('Save allowed while the menu bar is held')
        if client.command('save', slot=102, description='Must reject', check=False)['ok']:
            raise AssertionError('Menu-time save was accepted')
        if client.command('load', slot=101, check=False)['ok']:
            raise AssertionError('Menu-time load was accepted')
        mouse(70, 4)
        project = capture('project')
        if crop(project, (44, 10, 140, 57)).tobytes() == crop(bar, (44, 10, 140, 57)).tobytes():
            raise AssertionError('Heading hover did not open Project')
        mouse(70, 41)
        capture('save-as-highlight')
        mouse(80, 80, 'down', button=1)
        mouse(80, 80, 'up', button=1)
        if snapshot(state()) != baseline:
            raise AssertionError('Menu-time left input reached gameplay')
        mouse(160, 100, 'up')
        mouse(20, 4, 'down')
        about = capture('about')
        rows = (expectations / 'about-menu').read_text(encoding='latin1').split('---')[0].splitlines()
        mouse(20, 15 + (len(rows) - 1) * 8)
        authors = capture('about-authors')
        area = (49, 9 + len(rows) * 8, 200, min(199, 41 + len(rows) * 8))
        if crop(about, area).tobytes() == crop(authors, area).tobytes():
            raise AssertionError('About submenu did not appear')
        mouse(20, 15)
        collapsed = capture('about-collapsed')
        if crop(authors, area).tobytes() == crop(collapsed, area).tobytes():
            raise AssertionError('About submenu did not collapse')
        mouse(160, 100, 'up')
        if not state()['save_allowed'] or snapshot(state()) != baseline:
            raise AssertionError('Menu cancellation changed gameplay or save availability')
        if hashlib.sha256(save.read_bytes()).hexdigest() != saved_hash:
            raise AssertionError('Menu-time load/save changed the baseline save')
        result = {'result': 'PASS', 'game': args.game,
                  'exe_sha256': hashlib.sha256(exe.read_bytes()).hexdigest(),
                  'checks': ['disabled continuation headings', 'bar-only right press',
                             'heading hover', 'highlight capture', 'About submenu',
                             'menu input isolation', 'save/load rejection', 'cancellation'],
                  'limit': 'Presentation and other requester actions require separate comparison',
                  'frames': frames}
        (client.root / 'menus-result.json').write_text(json.dumps(result, indent=2) + '\n')
        print(json.dumps(result))
    finally:
        client.abort()


if __name__ == '__main__':
    main()
