#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise special-window drop routing through native game input.

Supply a visible draggable object's inventory-local point in a fresh game.
These CE regressions do not establish original-interpreter equivalence.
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
    parser.add_argument('--game', required=True,
                        choices=('shadowgate', 'deja_vu', 'deja_vu2', 'uninvited'))
    parser.add_argument('--source-point', type=int, nargs=2, required=True,
                        metavar=('X', 'Y'))
    args = parser.parse_args()
    if args.root.exists() and any(args.root.iterdir()):
        parser.error('--root must be fresh and empty')
    exe = args.exe.resolve()
    client = Client(exe, args.root, exe.parent)

    def state():
        return client.command('inspect')['adapter']

    def button(x, y, phase):
        client.command('input', kind='mouse_button', x=x, y=y,
                       button=1, phase=phase)
        time.sleep(.05)

    def settle():
        deadline = time.monotonic() + 40
        while time.monotonic() < deadline:
            current = state()
            if current['save_allowed']:
                return current
            if current['click_to_continue']:
                window = next(w for w in current['interface']['windows']
                              if w['reference'] == 128)
                left, top, right, bottom = window['inner_bounds']
                x, y = (left + right) // 2, (top + bottom) // 2
                client.command('input', kind='mouse_move', x=x, y=y)
                button(x, y, 'down')
                button(x, y, 'up')
            time.sleep(.05)
        raise AssertionError('Drop did not return to a coherent boundary')

    checks = []
    try:
        client.launch(args.data.resolve(), 'macintosh', game=args.game, engine='macventure')
        current = settle()
        for reference, target in ((131, 0xfffd), (130, 0xfffe),
                                  (128, 0xffff), (132, 0xfffc)):
            before = current
            windows = current['interface']['windows']
            inventory = next(w for w in windows if w['object'] == 1)
            destination = next(w for w in windows if w['reference'] == reference)
            x, y = inventory['inner_bounds'][:2]
            scroll_x, scroll_y = inventory['scroll_origin']
            x += args.source_point[0] - scroll_x
            y += args.source_point[1] - scroll_y
            left, top, right, bottom = destination['inner_bounds']
            dest_x, dest_y = (left + right) // 2, (top + bottom) // 2
            client.command('input', kind='mouse_move', x=x, y=y)
            button(x, y, 'down')
            time.sleep(.4)
            client.command('input', kind='mouse_move', x=dest_x, y=dest_y)
            time.sleep(.15)
            button(dest_x, dest_y, 'up')
            time.sleep(.4)
            current = settle()
            assert current['interface']['snap_effects'] > before['interface']['snap_effects']
            assert not current['pending_interaction'] and not current['selection']
            texts = current['scripts']['recent_text']
            assert texts and texts[-1]['action'] == 5 and texts[-1]['target'] == target, texts
            source = texts[-1]['source']
            assert before['object_attributes_signed16'][source][0] == 1
            assert current['object_attributes_signed16'][source][0] == 1
            client.command('save', slot=len(checks) + 1, description='Window drop regression')
            checks.append({'window': reference, 'target': target,
                           'feedback_dispatched': True, 'source_parent_preserved': True})
        client.close()
        result = {'result': 'PASS', 'game': args.game,
                  'exe_sha256': hashlib.sha256(exe.read_bytes()).hexdigest(),
                  'checks': checks, 'scope': 'native special-window rejection routing and save readiness'}
        args.root.with_suffix('.window-drops.json').write_text(json.dumps(result, indent=2))
        print(json.dumps(result))
    except BaseException:
        client.abort()
        raise


if __name__ == '__main__':
    main()
