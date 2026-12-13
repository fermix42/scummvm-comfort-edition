#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise shared Macintosh controls and speech through normal native input.

Supply installed game data and a fresh isolated root. This is a focused CE
regression, not original-interpreter equivalence or full-game qualification.
"""
import argparse
import array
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
    parser.add_argument('--leave-initial-room', action='store_true',
                        help='Open and use the sole visible exit before testing timed starting scenes')
    parser.add_argument('--capture-audio', action='store_true',
                        help='Record the first run through the native SDL software-audio sink')
    parser.add_argument('--setup-explicit-pauses', type=int, default=0,
                        help='Independently verified explicit script pauses during initial-room exit')
    parser.add_argument('--self-examine-pages', type=int, default=0,
                        help='Reviewed overflow pages for the Self examination plus ambient turn text')
    args = parser.parse_args()
    if args.root.exists() and any(args.root.iterdir()):
        parser.error('--root must be fresh and empty')
    exe = args.exe.resolve()
    extra = Path(__file__).resolve().parents[2] / 'dists/engine-data'
    client = Client(exe, args.root, extra, capture_audio=args.capture_audio)

    def state():
        return client.command('inspect')['adapter']

    def click(x, y):
        client.command('input', kind='mouse_move', x=x, y=y)
        for phase in ('down', 'up'):
            client.command('input', kind='mouse_button', x=x, y=y,
                           button=1, phase=phase)
            time.sleep(0.1)
        time.sleep(0.4)

    def key(code):
        for phase in ('down', 'up'):
            client.command('input', kind='key', key=code,
                           ascii=code if code < 128 else 0, phase=phase)

    def settle(allow_continue=False, explicit_pauses=0, paging=0):
        deadline = time.monotonic() + 40
        while time.monotonic() < deadline:
            current = state()
            if current.get('save_allowed'):
                assert explicit_pauses == 0 and paging == 0, 'Expected continuation was not observed'
                return current
            if current.get('click_to_continue') and current.get('scripts', {}).get('recent_calls'):
                client.command('screenshot', label='continuation-before-input')
                if not allow_continue:
                    if explicit_pauses > 0 and current['console_explicit_pause']:
                        explicit_pauses -= 1
                    else:
                        assert paging > 0 and current['console_paging'] and not current['console_explicit_pause'], 'Unexpected Continue during Macintosh interaction'
                        paging -= 1
                window = next(w for w in current['interface']['windows'] if w['reference'] == 128)
                left, top, right, bottom = window['inner_bounds']
                click((left + right) // 2, (top + bottom) // 2)
            time.sleep(0.1)
        raise AssertionError('No coherent save boundary after normal input')

    def select_control(title):
        current = state()
        window = next(w for w in current['interface']['windows'] if w['reference'] == 128)
        x, y = window['inner_bounds'][:2]
        control = next(c for c in current['interface']['controls'] if c['title'] == title)
        left, top, right, bottom = control['bounds']
        click(x + (left + right) // 2, y + (top + bottom) // 2)

    def self_command(title):
        select_control(title)
        current = state()
        window = next(w for w in current['interface']['windows'] if w['reference'] == 131)
        left, top, right, bottom = window['inner_bounds']
        click((left + right) // 2, (top + bottom) // 2)

    def assert_pending():
        current = state()
        assert current['text_entry_pending'] and current['scripts']['frames']
        assert current['interface'].get('dialog') and not current['save_allowed']

    def assert_finished(explicit_pauses=0, paging=0):
        current = settle(explicit_pauses=explicit_pauses, paging=paging)
        assert not current['text_entry_pending'] and not current['scripts']['frames']
        assert not current['selection'] and not current['interface'].get('dialog')
        return current

    def snapshot(current):
        interface = current['interface']
        windows = json.loads(json.dumps(interface['windows']))
        # Loading deliberately labels the console with the save description.
        for window in windows:
            if window['reference'] == 130:
                window['title'] = 'Saved console'
        ui = (windows, interface['window_order'], interface['console_font'],
              interface['console_font_size'], interface['console_scroll'])
        return (current['globals_signed16'], current['object_attributes_signed16'],
                current['random_seed'], current['console_tail'], ui)

    try:
        client.launch(args.data.resolve(), 'macintosh', game=args.game, engine='macventure')
        current = settle(allow_continue=True)
        initial_coverage = client.command('macventure_coverage')
        if args.leave_initial_room:
            initial_room = current['room']
            exits = [attributes for attributes in current['object_attributes_signed16']
                     if attributes[0] == initial_room and attributes[8] and not attributes[11]]
            assert len(exits) == 1, 'Setup requires a single visible exit'
            exit_position = exits[0][9:11]
            for title in ('Open', 'Go'):
                current = state()
                exits = [attributes for attributes in current['object_attributes_signed16']
                         if attributes[0] == initial_room and attributes[8] and not attributes[11]
                         and attributes[9:11] == exit_position]
                assert len(exits) == 1, 'Setup exit changed ambiguously'
                window = next(w for w in current['interface']['windows'] if w['reference'] == 132)
                x, y = window['inner_bounds'][:2]
                select_control(title)
                click(x + exit_position[0] + 5, y + exit_position[1] + 5)
                assert_finished(explicit_pauses=args.setup_explicit_pauses if title == 'Go' else 0)
            assert state()['room'] != initial_room
        self_command('Open')
        current = assert_finished()
        inventory = next(w for w in current['interface']['windows'] if w['object'] == 1)
        left, top, _, _ = inventory['bounds']
        click(left + 17, top + 11)
        assert_finished()
        self_command('Open')
        assert_finished()
        self_command('Speak')
        assert_pending()
        key(27)
        assert_finished()
        self_command('Examine')
        assert_finished(paging=args.self_examine_pages)
        self_command('Speak')
        assert_pending()
        for code in map(ord, 'abc'):
            key(code)
        for code in (276, 8, ord('x')):
            key(code)
        dialog = state()['interface']['dialog']
        assert any(element['text'] == 'axc' for element in dialog['elements']), dialog
        key(13)
        assert_finished()
        self_command('Speak')
        assert_pending()
        dialog = state()['interface']['dialog']
        for code in map(ord, 'stay gypq'):
            key(code)
        dialog = state()['interface']['dialog']
        assert any(element['text'] == 'stay gypq' for element in dialog['elements']), dialog
        client.command('screenshot')
        args.root.with_suffix('.speech-state.json').write_text(json.dumps(state(), indent=2))
        element = next(e for e in dialog['elements'] if e['action'] == dialog['cancel_action'])
        click(element['x'] + element['width'] // 2, element['y'] + element['height'] // 2)
        assert_finished()
        client.command('save', slot=1, description='Shared interaction checkpoint')
        baseline = snapshot(assert_finished())
        coverage = client.command('macventure_coverage')
        assert not coverage['truncated']
        assert coverage['instructions'] > initial_coverage['instructions']
        initial_branches = {(row['script'], row['offset']): row
                            for row in initial_coverage['branches']}
        for branch in coverage['branches']:
            previous = initial_branches.get((branch['script'], branch['offset']))
            if previous:
                for field in ('opcode', 'fallthrough', 'target'):
                    assert branch[field] == previous[field]
                for field in ('taken_count', 'fallthrough_count'):
                    assert branch[field] >= previous[field]
        alternatives = sum(row['opcode'] >= 0xb2 and row['taken_count'] > 0
                           and row['fallthrough_count'] > 0 for row in coverage['branches'])
        assert alternatives > 0, 'No conditional site observed with both decisions'
        args.root.with_suffix('.coverage.json').write_text(json.dumps(coverage, indent=2))
        client.close()
        client = Client(exe, args.root, extra, startup_slot=1)
        client.launch(args.data.resolve(), 'macintosh', game=args.game, engine='macventure')
        assert snapshot(assert_finished()) == baseline
        client.close()
        result = {'result': 'PASS', 'game': args.game,
                  'exe_sha256': hashlib.sha256(exe.read_bytes()).hexdigest(),
                  'conditional_sites_with_both_decisions': alternatives,
                  'scope': 'inventory close-box queue completion, shared controls, speech editing/submit/cancel and cold restore'}
        if args.capture_audio:
            audio = args.root / 'audio.raw'
            data = audio.read_bytes()
            assert len(data) > 0 and len(data) % 4 == 0
            samples = array.array('h')
            samples.frombytes(data)
            result['software_audio'] = {
                'bytes': len(data), 'sha256': hashlib.sha256(data).hexdigest(),
                'nonzero_samples': sum(sample != 0 for sample in samples),
                'peak': max(abs(sample) for sample in samples),
                'scope': 'Native software-mixer capture; no original-audio or complete sound-format equivalence'}
        args.root.with_suffix('.interactions.json').write_text(json.dumps(result, indent=2))
        print(json.dumps(result))
    except BaseException:
        client.abort()
        raise


if __name__ == '__main__':
    main()
