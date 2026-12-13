#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check Amiga text-requester pixels and ordinary caret input.

Requires Pillow, installed game data and a fresh isolated root. The captured
checks cover this requester only, not general platform equivalence.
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
    args = parser.parse_args()
    if args.root.exists() and any(args.root.iterdir()):
        parser.error('--root must be fresh and empty')
    extra = Path(__file__).resolve().parents[2] / 'dists/engine-data'
    client = Client(args.exe.resolve(), args.root, extra)
    (client.root / 'profile.ini').write_text(
        '[scummvm]\ndisable_saved_screenshot_osd=true\nautosave_period=0\n'
        'confirm_exit=false\nenable_unsupported_game_warning=false\n\n'
        '[cli-game]\nengineid=macventure\ngameid=' + args.game + '\n'
        'platform=amiga\ncheck_gamedata=false\npath=' + str(args.data.resolve()) + '\n',
        encoding='utf-8')
    failures = []
    captures = []
    result = {'game': args.game, 'scope': 'Focused native CE requester checks',
              'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest()}
    lines = [line.strip() for line in (args.data / 'resources').read_text().splitlines()
             if line.strip()]
    start = 2 if lines[1].isdigit() else 1
    components = [int(value) * 17 for line in lines[start:start + 2]
                  for value in line.split()]
    if len(components) != 48:
        raise ValueError('Invalid Amiga palette configuration')
    palette = [tuple(components[index:index + 3]) for index in range(0, 48, 3)]

    def state():
        return client.command('inspect')['adapter']

    def click(x, y):
        client.command('input', kind='mouse_move', x=x, y=y)
        for phase in ('down', 'up'):
            client.command('input', kind='mouse_button', button=1, phase=phase, x=x, y=y)
        time.sleep(.15)

    def key(code):
        for phase in ('down', 'up'):
            client.command('input', kind='key', key=code, ascii=code, phase=phase)
        time.sleep(.1)

    def window(reference):
        return next(item for item in state()['interface']['windows']
                    if item['reference'] == reference and item['visible'])

    def activate(reference):
        left, top, right, bottom = window(reference)['bounds']
        click(left + 16, top + 4)

    def capture(label):
        client.command('input', kind='mouse_move', x=319, y=0)
        before = set((client.root / 'screenshots').glob('*.png'))
        client.command('screenshot', label=label)
        files = set((client.root / 'screenshots').glob('*.png')) - before
        assert len(files) == 1, 'Expected one captured frame'
        path = files.pop()
        captures.append(path.name)
        with Image.open(path) as source:
            return source.convert('RGB').resize((320, 200), Image.Resampling.NEAREST)

    def white_mask(image, bounds):
        return tuple(min(image.getpixel((x, y))) > 220
                     for y in range(bounds[1], bounds[3])
                     for x in range(bounds[0], bounds[2]))

    def check(condition, description):
        if not condition:
            failures.append(description)

    def pixel(image, x, y, pen, description):
        actual = image.getpixel((x, y))
        check(max(abs(a - b) for a, b in zip(actual, palette[pen])) <= 8,
              description + ': ' + str(actual))

    try:
        client.launch(args.data, 'amiga', args.game, engine='macventure')
        deadline = time.monotonic() + 60
        while True:
            current = state()
            assert not current.get('script_error'), current.get('script_error')
            if current['save_allowed']:
                break
            assert time.monotonic() < deadline, 'No idle startup boundary'
            if current.get('click_to_continue'):
                key(13)
            time.sleep(.1)
        assert not current['selection'], 'Unexpected startup selection'
        activate(128)
        button = next(item for item in state()['interface']['controls']
                      if item['title'] == 'Speak')
        left, top, right, bottom = button['bounds']
        click((left + right) // 2, (top + bottom) // 2)
        activate(131)
        left, top, right, bottom = window(131)['inner_bounds']
        click((left + right) // 2, (top + bottom) // 2)
        assert state()['interface']['dialog_open'], 'Speak did not open a requester'
        initial = capture('requester-empty')
        for x, y, pen, description in (
                (220, 62, 1, 'upper header stripe'),
                (220, 63, 1, 'upper header stripe thickness'),
                (220, 65, 4, 'header stripe gap'),
                (220, 66, 1, 'lower header stripe'),
                (220, 67, 1, 'lower header stripe thickness'),
                (8, 69, 4, 'header bottom'), (8, 70, 0, 'body top'),
                (8, 122, 0, 'body bottom'), (8, 123, 4, 'outer bottom'),
                (28, 114, 3, 'Cancel background'),
                (10, 74, 0, 'prompt left inset'), (11, 74, 1, 'prompt first ink')):
            pixel(initial, x, y, pen, description)
        ink = [x for x in range(28, 92)
               if any(min(initial.getpixel((x, y))) > 220 for y in range(113, 121))]
        check(ink and (min(ink), max(ink)) == (36, 82), 'Cancel label placement')

        click(150, 102)
        positions = []
        for character in 'ABCD':
            key(ord(character))
            image = capture('requester-' + character)
            ink = [x for x in range(11, 300)
                   if any(min(image.getpixel((x, y))) > 220 for y in range(98, 106))]
            assert ink, 'Typed text was not rendered'
            positions.append(min(ink))
        check(positions[0] == positions[1] and positions[2] == positions[3]
              and positions[0] - positions[2] == 8, 'Paired character centering')
        check(positions == [147, 147, 139, 139], 'Entered-text left insets')
        before_insert = image
        click(147, 102)
        key(ord('X'))
        inserted = capture('requester-insert-before-B')
        check(white_mask(inserted, (147, 98, 171, 106))
              == white_mask(before_insert, (147, 98, 171, 106)),
              'Mouse caret did not insert before B')
        key(8)
        removed = capture('requester-delete-insertion')
        check(white_mask(removed, (11, 98, 300, 106))
              == white_mask(before_insert, (11, 98, 300, 106)),
              'Backspace did not restore the rendered text')
        click(296, 102)
        for unused in range(4):
            key(8)
        for character in '33-24-36':
            key(ord(character))
        eight_digits = capture('requester-eight-digits')
        ink = [x for x in range(11, 300)
               if any(min(eight_digits.getpixel((x, y))) > 220 for y in range(98, 106))]
        check(ink and min(ink) == 124, 'Eight-character centering')
        click(60, 117)
        assert not state()['interface']['dialog_open'], 'Cancel did not dismiss the requester'
        client.close()
        result.update(result='FAIL' if failures else 'PASS', normal_quit=True,
                      entered_text_positions=positions)
    finally:
        client.abort()
        result.update(failures=failures, captures=captures)
        (args.root / 'requester-result.json').write_text(json.dumps(result, indent=2) + '\n')
    assert not failures, failures


if __name__ == '__main__':
    main()
