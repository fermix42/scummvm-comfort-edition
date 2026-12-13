#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise Amiga console controls using normal native input and captured pixels.

Requires Pillow, installed game data and a fresh test root. Captures remain in
that root for readability review. A pass checks the listed CE interactions;
it does not establish original equivalence or complete text visibility.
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
    parser.add_argument('--check-exits', action='store_true',
                        help='Also check opening exit selection and captured marker feedback')
    args = parser.parse_args()
    if args.root.exists() and any(args.root.iterdir()):
        parser.error('--root must be fresh and empty')
    exe = args.exe.resolve()
    extra = Path(__file__).resolve().parents[2] / 'dists/engine-data'
    client = Client(exe, args.root, extra)
    (client.root / 'profile.ini').write_text(
        '[scummvm]\ndisable_saved_screenshot_osd=true\nautosave_period=0\n'
        'confirm_exit=false\nenable_unsupported_game_warning=false\n\n'
        '[cli-game]\nengineid=macventure\ngameid=' + args.game + '\n'
        'platform=amiga\ncheck_gamedata=false\npath=' + str(args.data.resolve()) + '\n',
        encoding='utf-8')
    frames = []
    pixel_failures = {}
    lines = [line.strip() for line in (args.data / 'resources').read_text().splitlines()
             if line.strip()]
    palette_start = 2 if lines[1].isdigit() else 1
    components = [int(value) * 17 for line in lines[palette_start:palette_start + 2]
                  for value in line.split()]
    if len(components) != 48:
        raise ValueError('Invalid CE Amiga palette configuration')
    palette = [tuple(components[index:index + 3]) for index in range(0, 48, 3)]

    def expect_pixel(image, x, y, expected, label):
        point = (int((x + 0.5) * image.width / 320),
                 int((y + 0.5) * image.height / 200))
        actual = image.getpixel(point)
        if max(abs(value - wanted) for value, wanted in zip(actual, expected)) > 8:
            pixel_failures[label] = pixel_failures.get(label, 0) + 1

    def check_marker(image, left, top, selected):
        for y in range(6):
            for x in range(6):
                border = x in (0, 5) or y in (0, 5)
                color = (3 if selected else 1) if border else (2 if selected else 0)
                expect_pixel(image, left + x, top + y, palette[color],
                             ('selected' if selected else 'idle') + ' exit marker')

    def state():
        return client.command('inspect')['adapter']

    def mouse(x, y, phase=None):
        client.command('input', kind='mouse_move', x=x, y=y)
        if phase:
            client.command('input', kind='mouse_button', x=x, y=y,
                           button=1, phase=phase)
        time.sleep(0.08)

    def click(x, y):
        mouse(x, y, 'down')
        mouse(x, y, 'up')
        time.sleep(0.25)

    def capture(label):
        current = state()
        directory = client.root / 'screenshots'
        before = set(directory.glob('*.png'))
        client.command('screenshot', label=label)
        added = set(directory.glob('*.png')) - before
        if len(added) != 1:
            raise AssertionError('Expected one new captured frame')
        path = added.pop()
        frames.append({'label': label, 'screenshot': path.name,
                       'scroll': current['interface']['console_scroll'],
                       'continuation': current['click_to_continue']})
        return current, path

    try:
        client.launch(args.data, 'amiga', args.game, engine='macventure')
        time.sleep(4)
        deadline = time.monotonic() + 60
        while time.monotonic() < deadline:
            current, opening_path = capture('opening')
            if current['click_to_continue']:
                for phase in ('down', 'up'):
                    client.command('input', kind='key', key=13, ascii=13, phase=phase)
            elif (not current['waiting_for_sound'] and not current['sound_playing']
                  and not current['pending_text_count']):
                break
            time.sleep(0.4)
        else:
            raise AssertionError('Opening did not settle')

        console = next(w for w in current['interface']['windows'] if w['reference'] == 130)
        commands = next(w for w in current['interface']['windows'] if w['reference'] == 128)
        with Image.open(opening_path) as opening:
            opening = opening.convert('RGB')
            left, top, right, bottom = commands['bounds']
            for y in range(top + 10, bottom - 2):
                for x in (left + 1, right - 2):
                    expect_pixel(opening, x, y, palette[1], 'command side border')
            right = console['bounds'][2]
            for y in range(console['inner_bounds'][1], console['bounds'][3] - 10):
                for x in (right - 14, right - 13):
                    expect_pixel(opening, x, y, palette[1], 'console text gutter')
        _, _, right, bottom = console['bounds']
        _, top, _, _ = console['inner_bounds']
        first_row = current['interface']['console_scroll']
        if first_row <= 0:
            raise AssertionError('Opening supplies no console scrolling coverage')
        x = right - 5
        click(x, top + 1)
        current, _ = capture('track-click')
        if current['interface']['console_scroll'] >= first_row:
            raise AssertionError('Track click did not scroll upward')

        mouse(x, top + 1, 'down')
        time.sleep(0.8)
        held_row = state()['interface']['console_scroll']
        time.sleep(0.5)
        if state()['interface']['console_scroll'] != held_row:
            raise AssertionError('Console track repeated while held')
        mouse(x, top + 1, 'up')
        capture('track-release')
        for _ in range(32):
            if state()['interface']['console_scroll'] == 0:
                break
            click(x, top + 1)
        if state()['interface']['console_scroll'] != 0:
            raise AssertionError('Top of console is inaccessible')
        _, path = capture('scroll-top')

        # Find the thumb in actual output. Backend aspect correction may give
        # horizontal and vertical pixels different scale factors.
        with Image.open(path) as image:
            image = image.convert('RGB')
            pixel_x = int(x * image.width / 320)
            runs = []
            start = None
            for y in range(top + 1, bottom - 10):
                bright = min(image.getpixel((pixel_x, int(y * image.height / 200)))) > 180
                if bright and start is None:
                    start = y
                if not bright and start is not None:
                    runs.append((start, y))
                    start = None
            if start is not None:
                runs.append((start, bottom - 10))
        if not runs:
            raise AssertionError('Scrollbar has no visible thumb')
        start, end = max(runs, key=lambda run: run[1] - run[0])
        mouse(x, (start + end) // 2, 'down')
        if state()['interface']['console_scroll'] != 0:
            raise AssertionError('Thumb press moved the document')
        mouse(x, bottom - 11)
        current, _ = capture('thumb-drag-held')
        if current['interface']['console_scroll'] != 0:
            raise AssertionError('Document moved before thumb release')
        mouse(x, bottom - 11, 'up')
        current, _ = capture('thumb-release')
        if current['interface']['console_scroll'] <= 0:
            raise AssertionError('Thumb release did not scroll the document')
        checks = ['track click', 'held track', 'top boundary',
                  'visible thumb', 'deferred thumb drag']
        if args.check_exits:
            exits = [(index, attributes) for index, attributes
                     in enumerate(current['object_attributes_signed16'])
                     if attributes[0] == current['room'] and attributes[8]
                     and not attributes[11]]
            if not exits:
                raise AssertionError('Opening supplies no exit selection coverage')
            window = next(w for w in current['interface']['windows'] if w['reference'] == 132)
            obj, attributes = exits[0]
            x = window['inner_bounds'][0] + attributes[9] + 3
            y = window['inner_bounds'][1] + attributes[10] + 3
            _, before_path = capture('exit-before')
            click(x, y)
            mouse(2, 195)
            current, after_path = capture('exit-selected-pointer-away')
            if obj not in current['selection']:
                raise AssertionError('Exit click did not select its object')
            with Image.open(before_path) as before, Image.open(after_path) as after:
                before = before.convert('RGB')
                after = after.convert('RGB')
                check_marker(before, x - 3, y - 3, False)
                check_marker(after, x - 3, y - 3, args.game != 'deja_vu2')
                point = (int(x * after.width / 320), int(y * after.height / 200))
                before_pixel = before.getpixel(point)
                after_pixel = after.getpixel(point)
            if args.game == 'deja_vu2':
                if before_pixel != after_pixel:
                    raise AssertionError('Deja Vu II exit marker changed on selection')
            elif not (after_pixel[0] > 200 and after_pixel[1] < 80 and after_pixel[2] < 80):
                raise AssertionError('Selected exit marker is not visibly red')
            checks += ['exit object selection', 'captured marker feedback',
                       'idle and selected exit marker pixels']
        if pixel_failures:
            raise AssertionError(('Rendered UI pixel checks failed', pixel_failures))
        checks += ['command side borders', 'console text gutter']
        result = {'result': 'PASS', 'game': args.game,
                  'exe_sha256': hashlib.sha256(exe.read_bytes()).hexdigest(),
                  'checks': checks,
                  'limit': 'Captured text still requires readability review',
                  'frames': frames}
        (client.root / 'scrolling-result.json').write_text(json.dumps(result, indent=2),
                                                        encoding='utf-8')
        print(json.dumps(result))
    finally:
        client.abort()


if __name__ == '__main__':
    main()
