#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the early Macintosh SCI application interface through real input.

Requires installed game data and a fresh owned test root. No game resources,
original screenshots or reference fixtures are included. Uses the bounded native
adapter only for observations; menu actions still execute through game scripts.
"""
import argparse
import configparser
import hashlib
import json
from pathlib import Path
import time

from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exe', required=True, type=Path)
    parser.add_argument('--data', required=True, type=Path)
    parser.add_argument('--root', required=True, type=Path)
    parser.add_argument('--game', required=True, choices=['hoyle1', 'hoyle2', 'sq3'])
    parser.add_argument('--mode', choices=['default', 'macintoshbw'], default='default')
    args = parser.parse_args()
    if args.root.exists() and (not args.root.is_dir() or any(args.root.iterdir())):
        parser.error('--root must be a fresh empty directory')
    extra = Path(__file__).resolve().parents[2] / 'dists/engine-data'
    exe, data, root = args.exe.resolve(), args.data.resolve(), args.root.resolve()
    if args.mode != 'default':
        bootstrap = Client(exe, root, extra, transcript=root.parent / (root.name + '-bootstrap.jsonl'))
        try:
            bootstrap.launch(data, 'macintosh', game=args.game, engine='sci')
            time.sleep(2)
            bootstrap.close()
        except BaseException:
            bootstrap.abort()
            raise
        ini = configparser.ConfigParser(interpolation=None)
        ini.read(root / 'profile.ini')
        ini.set('cli-game', 'render_mode', args.mode)
        with (root / 'profile.ini').open('w') as output:
            ini.write(output)

    client = Client(exe, root, extra)

    def state():
        return client.command('inspect')['adapter']

    def key(code, flags=0, ascii_value=None):
        for phase in ['down', 'up']:
            client.command('input', kind='key', key=code,
                           ascii=code if ascii_value is None else ascii_value,
                           flags=flags, phase=phase)
            time.sleep(.15)

    def move(x, y):
        client.command('input', kind='mouse_move', x=x, y=y)
        time.sleep(.15)

    def button(x, y, phase):
        client.command('input', kind='mouse_button', x=x, y=y, button=1, phase=phase)
        time.sleep(.15)

    def screenshot():
        # Let the normal screenshot notification from the preceding image expire.
        time.sleep(2.5)
        client.command('screenshot')

    result = dict(game=args.game, mode=args.mode,
                  candidate_sha256=hashlib.sha256(exe.read_bytes()).hexdigest())
    try:
        client.launch(data, 'macintosh', game=args.game, engine='sci')
        time.sleep(6)
        key(13)
        time.sleep(2)
        if args.game == 'hoyle1':
            key(13)
            time.sleep(2)
        before = state()
        ui = before['mac_application']
        assert before['color_count'] == (2 if args.mode == 'macintoshbw' else 16)
        assert (before['display_width'], before['display_height']) == (480, 300)
        assert before['map_query_mismatches'] == 0
        assert len(ui['menus']) == (5 if args.game == 'hoyle1' else 6)
        assert all(not item['enabled'] for menu in ui['menus'] if menu['title'] == 'Edit'
                   for item in menu['items'])
        screenshot()

        apple = ui['menus'][0]
        index = next(i for i, item in enumerate(apple['items']) if 'about' in item['text'].lower())
        x = (apple['left'] + apple['right']) // 2
        y = 21 + index * ui['menu_item_height'] + ui['menu_item_height'] // 2
        move(x, 8)
        button(x, 8, 'down')
        move(x, y)
        button(x, y, 'up')
        time.sleep(1)
        about = state()
        assert any(any(word in text.upper() for word in ['PROGRAM', 'VERSION', 'WILLIAMS'])
                   for text in about['text_draws']), about['text_draws']
        screenshot()
        pages = []
        for _ in range(3 if args.game == 'hoyle2' else 2 if args.game == 'hoyle1' else 1):
            key(13)
            time.sleep(.7)
            pages.append(state())
        screenshot()

        # Activate the first Apple command using keyboard tracking, not only
        # cancellation. The ordinary script handler must open the dialog again.
        key(27)
        key(13)
        time.sleep(.7)
        keyboard_about = state()
        assert not keyboard_about['mac_application']['menus'][0]['enabled']
        for _ in range(3 if args.game == 'hoyle2' else 2 if args.game == 'hoyle1' else 1):
            key(13)
            time.sleep(.7)

        origin = state()['mac_application']
        x, y = origin['content_x'] + 240, origin['content_y'] - 10
        move(x, y)
        button(x, y, 'down')
        move(x + 8, y + 8)
        button(x + 8, y + 8, 'up')
        dragged = state()
        new_origin = dragged['mac_application']
        assert (origin['content_x'], origin['content_y']) != (new_origin['content_x'], new_origin['content_y'])
        assert dragged['map_query_mismatches'] == 0
        # Keyboard tracking and cancellation must leave the game in its room.
        key(27)
        key(275, ascii_value=0)
        key(274, ascii_value=0)
        key(27)
        cancelled = state()
        assert cancelled['room'] == dragged['room']
        screenshot()
        client.close()
        result.update(before=before, about=about, pages=pages, keyboard_about=keyboard_about, dragged=dragged,
                      cancelled=cancelled, exit_code=client.process.returncode)
        (root.parent / (root.name + '-receipt.json')).write_text(json.dumps(result, indent=2))
        print(json.dumps({key: result[key] for key in ['game', 'mode', 'candidate_sha256', 'exit_code']}))
    except BaseException:
        client.abort()
        raise


if __name__ == '__main__':
    main()
