#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise Uninvited About through normal menu input on a fresh owned root.

This verifies CE presentation lifecycle, not original audio/timing equivalence.
"""
import argparse
import hashlib
import json
from pathlib import Path
import time

from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'data', 'root'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--mode', choices=('full', 'early', 'quit'), default='full')
    args = parser.parse_args()
    client = Client(args.exe.resolve(), args.root,
                    Path(__file__).resolve().parents[2] / 'dists/engine-data', capture_audio=True)

    def state():
        return client.command('inspect')['adapter']

    def mouse(kind, x, y):
        if kind == 'move':
            client.command('input', kind='mouse_move', x=x, y=y)
        else:
            client.command('input', kind='mouse_button', button=1, phase=kind, x=x, y=y)
        time.sleep(0.1)

    def click(x, y):
        for kind in ('move', 'down', 'up'):
            mouse(kind, x, y)

    def center(bounds):
        left, top, right, bottom = bounds
        return (left + right) // 2, (top + bottom) // 2

    def settle():
        deadline = time.monotonic() + 40
        while time.monotonic() < deadline:
            current = state()
            if current['save_allowed']:
                return current
            if current.get('click_to_continue') and current['scripts'].get('recent_calls'):
                window = next(w for w in current['interface']['windows'] if w['reference'] == 128)
                click(*center(window['inner_bounds']))
            time.sleep(0.1)
        raise AssertionError('No coherent boundary after normal input')

    def control(title):
        ui = state()['interface']
        window = next(w for w in ui['windows'] if w['reference'] == 128)
        button = next(c for c in ui['controls'] if c['title'] == title)
        x, y = center(button['bounds'])
        click(window['inner_bounds'][0] + x, window['inner_bounds'][1] + y)

    def world(current):
        return [current[k] for k in ('room', 'globals_signed16', 'object_attributes_signed16', 'console_tail')]

    try:
        client.launch(args.data.resolve(), 'macintosh', game='uninvited', engine='macventure')
        initial = settle()
        room = initial['room']
        exits = [a for a in initial['object_attributes_signed16'] if a[0] == room and a[8] and not a[11]]
        assert len(exits) == 1
        position = exits[0][9:11]
        for title in ('Open', 'Go'):
            control(title)
            window = next(w for w in state()['interface']['windows'] if w['reference'] == 132)
            click(window['inner_bounds'][0] + position[0] + 5,
                  window['inner_bounds'][1] + position[1] + 5)
            settle()
        before = settle()
        assert before['room'] != room
        menu = next(m for m in before['interface']['menus']
                    if any('About Uninvited' in e['title'] for e in m['entries']))
        x, y = center(menu['bounds'])
        mouse('move', x, y)
        mouse('down', x, y)
        current = state()
        menu = next(m for m in current['interface']['menus'] if m['title'] == menu['title'])
        index = next(i for i, e in enumerate(menu['entries']) if 'About Uninvited' in e['title'])
        left, top, right, _ = menu['dropdown_bounds']
        x, y = (left + right) // 2, top + index * menu['row_height'] + menu['row_height'] // 2
        mouse('move', x, y)
        mouse('up', x, y)
        current = state()
        assert current['interface']['about_playing'] and not current['save_allowed']
        result = {'mode': args.mode, 'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest()}
        if args.mode == 'quit':
            client.close()
        else:
            if args.mode == 'early':
                for phase in ('down', 'up'):
                    client.command('input', kind='key', key=27, ascii=27, phase=phase)
            else:
                deadline = time.monotonic() + 35
                while time.monotonic() < deadline:
                    current = state()
                    if current['interface'].get('about', {}).get('confirmation_ready'):
                        break
                    assert current['interface']['about_playing']
                    time.sleep(0.1)
                about = current['interface']['about']
                assert about['confirmation_ready'], about
                result['confirmation'] = about
                client.command('screenshot')
                click(0, 0)
                assert state()['interface']['about']['confirmation_ready']
                click(*center(about['button_bounds']))
            after = settle()
            assert not after['interface']['about_playing']
            assert world(before) == world(after), 'About changed gameplay world or console'
            if args.mode == 'early':
                assert before['random_seed'] == after['random_seed']
            else:
                assert before['random_seed'] != after['random_seed'], 'Animation did not use the interpreter random source'
            client.command('screenshot')
            client.close()
        audio = args.root / 'audio.raw'
        assert audio.is_file() and audio.stat().st_size > 0
        result.update(result='PASS', software_audio_bytes=audio.stat().st_size,
                      scope='Normal CE About menu/full confirmation/early dismissal/quit lifecycle as selected; no original equivalence')
        args.root.with_suffix('.about.json').write_text(json.dumps(result, indent=2))
        print(json.dumps(result))
    except BaseException:
        client.abort()
        raise


if __name__ == '__main__':
    main()
