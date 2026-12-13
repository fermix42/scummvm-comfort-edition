#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise real Macintosh menu input; no original-equivalence claim."""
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
    parser.add_argument('--game', required=True)
    parser.add_argument('--leave-initial-room', action='store_true')
    parser.add_argument('--carry-room-point', nargs=2, type=int, metavar=('X', 'Y'),
                        help='Drag an existing room object at this local point into the inventory')
    args = parser.parse_args()
    client = Client(args.exe.resolve(), args.root,
                    Path(__file__).resolve().parents[2] / 'dists/engine-data')

    def state():
        return client.command('inspect')['adapter']

    def click(x, y):
        client.command('input', kind='mouse_move', x=x, y=y)
        for phase in ('down', 'up'):
            client.command('input', kind='mouse_button', button=1, phase=phase, x=x, y=y)
            time.sleep(0.1)
        time.sleep(0.2)

    def center(bounds):
        left, top, right, bottom = bounds
        return (left + right) // 2, (top + bottom) // 2

    def settle():
        deadline = time.monotonic() + 40
        while time.monotonic() < deadline:
            current = state()
            if current['save_allowed']:
                return current
            if current.get('click_to_continue') and current.get('scripts', {}).get('recent_calls'):
                window = next(w for w in current['interface']['windows'] if w['reference'] == 128)
                click(*center(window['inner_bounds']))
            time.sleep(0.1)
        raise AssertionError('No coherent boundary after normal input')

    def control(title):
        ui = state()['interface']
        window = next(w for w in ui['windows'] if w['reference'] == 128)
        entry = next(c for c in ui['controls'] if c['title'] == title)
        x, y = center(entry['bounds'])
        click(window['inner_bounds'][0] + x, window['inner_bounds'][1] + y)

    def menu(title, item_title):
        ui = state()['interface']
        top = next(m for m in ui['menus'] if m['title'] == title)
        assert top['enabled'], title
        x, y = center(top['bounds'])
        client.command('input', kind='mouse_move', x=x, y=y)
        client.command('input', kind='mouse_button', button=1, phase='down', x=x, y=y)
        time.sleep(0.2)
        ui = state()['interface']
        top = next(m for m in ui['menus'] if m['title'] == title)
        index, entry = next((i, e) for i, e in enumerate(top['entries']) if e['title'] == item_title)
        assert entry['enabled'], (title, item_title)
        left, y, right, _ = top['dropdown_bounds']
        x, y = (left + right) // 2, y + index * top['row_height'] + top['row_height'] // 2
        client.command('input', kind='mouse_move', x=x, y=y)
        time.sleep(0.2)
        client.command('input', kind='mouse_button', button=1, phase='up', x=x, y=y)
        time.sleep(0.2)
        return settle()

    def non_positions(current):
        return [row[:1] + row[3:] for row in current['object_attributes_signed16']]

    try:
        client.launch(args.data.resolve(), 'macintosh', game=args.game, engine='macventure')
        current = settle()
        if args.leave_initial_room:
            room = current['room']
            exits = [a for a in current['object_attributes_signed16'] if a[0] == room and a[8] and not a[11]]
            assert len(exits) == 1
            position = exits[0][9:11]
            for title in ('Open', 'Go'):
                control(title)
                window = next(w for w in state()['interface']['windows'] if w['reference'] == 132)
                click(window['inner_bounds'][0] + position[0] + 5,
                      window['inner_bounds'][1] + position[1] + 5)
                current = settle()
            assert current['room'] != room
        control('Open')
        window = next(w for w in state()['interface']['windows'] if w['reference'] == 131)
        click(*center(window['inner_bounds']))
        current = settle()
        inventory = next(w for w in current['interface']['windows'] if w['object'] == 1)
        if args.carry_room_point:
            old_children = {i for i, a in enumerate(current['object_attributes_signed16']) if a[0] == 1}
            window = next(w for w in current['interface']['windows'] if w['reference'] == 129)
            x = window['inner_bounds'][0] + args.carry_room_point[0]
            y = window['inner_bounds'][1] + args.carry_room_point[1]
            client.command('screenshot')
            client.command('input', kind='mouse_move', x=x, y=y)
            client.command('input', kind='mouse_button', button=1, phase='down', x=x, y=y)
            time.sleep(0.2)
            x, y = center(inventory['inner_bounds'])
            client.command('input', kind='mouse_move', x=x, y=y)
            time.sleep(0.2)
            client.command('input', kind='mouse_button', button=1, phase='up', x=x, y=y)
            time.sleep(0.2)
            current = settle()
            new_children = {i for i, a in enumerate(current['object_attributes_signed16']) if a[0] == 1}
            assert new_children - old_children, 'No room object was carried through normal drag input'
        left, top, right, _ = inventory['bounds']
        click((left + right) // 2, top + 10)
        before = settle()
        children = [i for i, a in enumerate(before['object_attributes_signed16']) if a[0] == 1]
        assert state()['interface']['active_window'] == inventory['reference']
        clean = menu('Special', 'Clean Up')
        messy = menu('Special', 'Mess Up')
        assert non_positions(before) == non_positions(clean) == non_positions(messy)
        assert before['globals_signed16'] == clean['globals_signed16'] == messy['globals_signed16']
        changed = [i for i in children if clean['object_attributes_signed16'][i][1:3]
                   != messy['object_attributes_signed16'][i][1:3]]
        if children:
            assert changed, 'No inventory placement changed after Mess Up'
        fonts = [('Chicago', 0), ('Courier', 22), ('Geneva', 3), ('Helvetica', 21),
                 ('Monaco', 4), ('New York', 2), ('Palatino', 16), ('Symbol', 23), ('Times', 20)]
        for title, font_id in fonts:
            chosen = menu('Font', title)
            assert chosen['interface']['console_font'] == font_id
            for size in (12, 13, 18, 24):
                chosen = menu('FontSize', str(size))
                assert chosen['interface']['console_font_size'] == size
                assert chosen['object_attributes_signed16'] == messy['object_attributes_signed16']
                assert chosen['globals_signed16'] == messy['globals_signed16']
                assert chosen['console_tail'] == messy['console_tail']
        chosen = menu('Font', 'Palatino')
        assert chosen['interface']['console_font'] == 16
        chosen = menu('FontSize', '14')
        assert chosen['interface']['console_font_size'] == 14
        client.command('screenshot')
        client.command('save', slot=1, description='Menu interaction checkpoint')
        client.close()
        client = Client(args.exe.resolve(), args.root,
                        Path(__file__).resolve().parents[2] / 'dists/engine-data', startup_slot=1)
        client.launch(args.data.resolve(), 'macintosh', game=args.game, engine='macventure')
        restored = settle()
        assert restored['object_attributes_signed16'] == chosen['object_attributes_signed16']
        assert restored['console_tail'] == chosen['console_tail']
        assert restored['interface']['console_scroll'] == chosen['interface']['console_scroll']
        assert restored['interface']['console_font'] == 16
        assert restored['interface']['console_font_size'] == 14
        client.close()
        result = {'result': 'PASS', 'game': args.game,
                  'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                  'font_families': len(fonts), 'sizes_per_family': [12, 13, 18, 24],
                  'inventory_children': children, 'repositioned_children': changed,
                  'scope': 'Normal Special/Font/FontSize input, nine families at four sizes, text/world invariants and Palatino cold restore; no original equivalence'}
        args.root.with_suffix('.menus.json').write_text(json.dumps(result, indent=2))
        print(json.dumps(result))
    except BaseException:
        client.abort()
        raise


if __name__ == '__main__':
    main()
