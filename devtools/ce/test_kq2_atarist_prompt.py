#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify the V1 prompt and console against an original-emulator screenshot.

Requires Pillow and legitimate extracted game data. Uses native CLI only.
"""
import argparse
import json
from pathlib import Path
import time
from PIL import Image

from test_cli_client import Client
from test_kq2_atarist import enter_game, key, state, wait_for


def capture(client, directory):
    before = set(directory.glob('*.png'))
    client.command('screenshot')
    added = set(directory.glob('*.png')) - before
    assert len(added) == 1, added
    path = added.pop()
    image = Image.open(path).convert('RGB')
    assert image.size in ((320, 200), (640, 480)), image.size
    image = image.resize((320, 200), Image.Resampling.NEAREST)
    return path, image


def shape(image, column, row):
    cell = image.crop((column * 8, row * 8, column * 8 + 8, row * 8 + 8))
    pixels = {(x, y) for y in range(8) for x in range(8)
              if min(cell.getpixel((x, y))) > 180}
    if not pixels:
        return pixels
    left = min(x for x, y in pixels)
    top = min(y for x, y in pixels)
    return {(x - left, y - top) for x, y in pixels}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'artifacts', 'reference'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    reference = Image.open(args.reference).convert('RGB').resize((320, 200), Image.Resampling.NEAREST)
    arrow, cursor = shape(reference, 0, 21), shape(reference, 2, 21)
    assert arrow and cursor, 'Reference must show the original idle > _ prompt'
    # CE's font uses an eight-pixel underscore; the ST ROM uses seven.
    def is_cursor(image, row):
        pixels = shape(image, 2, row)
        return pixels in ({(x, 0) for x in range(7)}, {(x, 0) for x in range(8)})
    run = args.artifacts / 'run'
    c = Client(args.exe, run, args.extra)
    shots = {}
    try:
        c.launch(args.game, 'atari', 'kq2', 'agi')
        enter_game(c)
        c.command('advance', frames=2)
        directory = run / 'screenshots'
        shots['idle'], idle = capture(c, directory)
        assert shape(idle, 0, 21) == arrow
        assert not shape(idle, 1, 21)
        assert is_cursor(idle, 21)
        started = time.monotonic()
        c.command('advance', frames=30, timeout=15)
        elapsed = time.monotonic() - started
        assert 3.25 < elapsed < 5, elapsed  # Original Normal: 30 * 120 ms.
        c.type_text('look')
        shots['typed'], typed = capture(c, directory)
        assert shape(typed, 0, 21) == arrow and shape(typed, 2, 21) != cursor
        serial = state(c)['print_serial']
        key(c, 13, 13)
        wait_for(c, lambda s: s['print_serial'] > serial and s['last_print'] == 'You see nothing special.')
        shots['reply'], reply = capture(c, directory)
        assert shape(reply, 0, 23) == arrow and is_cursor(reply, 23)
        c.type_text('a')
        shots['next_key'], next_key = capture(c, directory)
        assert reply.crop((0, 168, 320, 184)).tobytes() == next_key.crop((0, 168, 320, 184)).tobytes()
        key(c, 8, 8)
        c.command('advance', frames=1)
        for _ in range(3):
            serial = state(c)['print_serial']
            c.type_text('look')
            key(c, 13, 13)
            wait_for(c, lambda s: s['print_serial'] > serial)
        shots['scrolled'], scrolled = capture(c, directory)
        assert shape(scrolled, 0, 24) == arrow and is_cursor(scrolled, 24)
        key(c, 275)
        wait_for(c, lambda s: s['room'] == 2 and s['inner_loop'] == -1, seconds=20)
        key(c, 275)
        c.command('advance', frames=2)
        shots['new_room'], new_room = capture(c, directory)
        assert shape(new_room, 0, 21) == arrow and is_cursor(new_room, 21)
        assert not any(shape(new_room, x, y) for y in range(22, 25) for x in range(40))
        c.close()
    except BaseException:
        c.abort()
        raise
    report = {'result': 'PASS', 'reference': str(args.reference),
              'thirty_cycle_seconds': elapsed, 'screenshots': {k: str(v) for k, v in shots.items()}}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print('PASS: original prompt glyphs, editing, command/reply history, scrolling, room reset and Normal timing')


if __name__ == '__main__':
    main()


