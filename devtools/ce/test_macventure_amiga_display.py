#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check Amiga short command responses and genuine opening text paging.

Uses ordinary input and installed original game files. Does not auto-dismiss
continuation prompts during clothing assertions. Not full-game qualification.
"""
import argparse
import hashlib
import json
from pathlib import Path
import time

from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'data', 'root', 'extra'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--game', choices=('deja_vu', 'deja_vu2', 'shadowgate', 'uninvited'), default='deja_vu2')
    parser.add_argument('--render-expectations', type=Path,
                        help='Private independently reviewed console pixel-mask expectations')
    parser.add_argument('--held-selection-only', action='store_true',
                        help='Check DVII source selection while the mouse button is held')
    parser.add_argument('--press-policy-only', action='store_true',
                        help='Check DVII held selection, modified rectangle and background destination')
    args = parser.parse_args()
    render_expectations = json.loads(args.render_expectations.read_text()) if args.render_expectations else {}
    if render_expectations and (args.held_selection_only or args.press_policy_only):
        parser.error('Render expectations apply to the clothing display regression')
    rendered_checks = []
    if args.root.exists() and any(args.root.iterdir()):
        parser.error('--root must be fresh and empty')
    client = Client(args.exe.resolve(), args.root, args.extra.resolve())
    captures = []
    pages = []

    def state():
        response = client.command('inspect', timeout=15)
        assert 'adapter' in response, 'Engine returned to the launcher before the test completed; inspect the retained engine log'
        return response['adapter']

    def capture(label):
        directory = client.root / 'screenshots'
        before = set(directory.glob('*.png'))
        client.command('screenshot', label=label, timeout=10)
        captures.append(label)
        if label in render_expectations:
            from PIL import Image
            expectation = render_expectations[label]
            files = set(directory.glob('*.png')) - before
            assert len(files) == 1, 'Expected exactly one captured frame'
            with Image.open(files.pop()) as frame:
                viewport = frame.convert('RGB').resize((320, 200), Image.Resampling.NEAREST)
                pixels = viewport.crop(tuple(expectation['bounds'])).get_flattened_data()
                mask = bytes(int(min(pixel) > 180) for pixel in pixels)
            assert hashlib.sha256(mask).hexdigest() == expectation['mask_sha256'], label + ': rendered response mismatch'
            rendered_checks.append(label)


    def click(x, y):
        client.command('input', kind='mouse_move', x=x, y=y)
        for phase in ('down', 'up'):
            client.command('input', kind='mouse_button', x=x, y=y,
                           button=1, phase=phase)
            time.sleep(0.1)

    def idle(allow_paging=False):
        deadline = time.monotonic() + 60
        while time.monotonic() < deadline:
            current = state()
            if current.get('click_to_continue'):
                capture('opening-page' if allow_paging else 'unexpected-continue')
                if not allow_paging:
                    raise AssertionError('Unnecessary Continue during a short command response')
                interface = current['interface']
                # Title/explicit script pauses are distinct from text paging.
                if args.game == 'deja_vu':
                    pages.append({'legacy_page': len(pages)})
                elif (interface['console_history_reader'] != interface['console_history_writer']
                        and not current['console_explicit_pause']):
                    assert interface['console_history_reader'] != 0, 'First page was not consumed before waiting'
                    pages.append({'reader': interface['console_history_reader'],
                                  'writer': interface['console_history_writer']})
                click(220, 20)
            elif current.get('interface', {}).get('save_allowed'):
                return current
            time.sleep(0.15)
        raise AssertionError('Opening/action did not settle')

    def drag(source, target):
        client.command('input', kind='mouse_move', x=source[0], y=source[1])
        client.command('input', kind='mouse_button', x=source[0], y=source[1],
                       button=1, phase='down')
        time.sleep(0.15)
        client.command('input', kind='mouse_move', x=target[0], y=target[1])
        time.sleep(0.15)
        client.command('input', kind='mouse_button', x=target[0], y=target[1],
                       button=1, phase='up')
        idle()

    try:
        (client.root / 'profile.ini').write_text(
            '[scummvm]\nautosave_period=0\nconfirm_exit=false\n'
            'disable_saved_screenshot_osd=true\nenable_unsupported_game_warning=false\n\n'
            '[cli-game]\nengineid=macventure\ngameid=' + args.game + '\nplatform=amiga\n'
            'check_gamedata=false\npath=' + str(args.data.resolve()) + '\n', encoding='utf-8')
        client.launch(args.data.resolve(), 'amiga', args.game, engine='macventure')
        idle(allow_paging=True)
        assert pages, 'Opening did not exercise genuine paging'
        if args.held_selection_only or args.press_policy_only:
            assert args.game == 'deja_vu2', 'Held fixture is specific to DVII'
            client.command('input', kind='mouse_move', x=90, y=60)
            client.command('input', kind='mouse_button', button=1, x=90, y=60, phase='down')
            time.sleep(0.2)
            current = state()
            capture('held-source-selection')
            (client.root / 'held-state.json').write_text(json.dumps(current, indent=2))
            assert 1020 in current['selection'], 'Source selection was deferred until button release'
            assert not current['scripts']['frames'], 'World script ran during source capture'
            assert current['interface']['object_capture'], 'Source capture lost input ownership'
            for phase in ('down', 'up'):
                client.command('input', kind='key', key=286, ascii=0, phase=phase)
            response = client.command('inspect')
            assert not response.get('scummvm_dialog'), 'Capture admitted an ordinary save-dialog key'
            assert 1020 in response['adapter']['selection']
            client.command('input', kind='mouse_button', button=1, x=90, y=60, phase='up')
            if args.press_policy_only:
                # Let the previous press leave the configured double-click interval.
                time.sleep(1.6)
                drag((90, 60), (190, 65))
                drag((75, 65), (218, 80))
                click(190, 65)
                current = state()
                assert current['selection'] == [1020]
                client.command('input', kind='key', key=304, ascii=0, flags=4, phase='down')
                client.command('input', kind='mouse_move', x=245, y=115)
                client.command('input', kind='mouse_button', button=1, x=245, y=115, phase='down')
                client.command('input', kind='mouse_move', x=180, y=55)
                client.command('input', kind='mouse_button', button=1, x=180, y=55, phase='up')
                client.command('input', kind='key', key=304, ascii=0, flags=0, phase='up')
                current = state()
                assert current['selection'] == [946], 'Modified rectangle did not toggle its hit set'
                assert not current['command_ready'] and not current['scripts']['frames']
                capture('modified-rectangle-source')
                prior_text_count = len(current['scripts']['recent_text'])
                click(220, 30)
                click(245, 115)
                current = idle()
                capture('background-destination-response')
                (client.root / 'background-target-state.json').write_text(json.dumps(current, indent=2))
                # This longer action sequence reaches the authored four-choice wear response.
                new_text = current['scripts']['recent_text'][prior_text_count:]
                assert any(t['source'] == 946 and t['target'] == 1 and t['action'] == 11
                           and 3294 <= t['text'] <= 3297 for t in new_text)
                assert current['object_attributes_signed16'][946][0] == 1
            client.close()
            (client.root / 'held-result.json').write_text(json.dumps({
                'result': 'PASS', 'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                'modified_rectangle_and_background_target': args.press_policy_only,
                'scope': 'Ordinary DVII held-source selection before release; not full pointer qualification.'}, indent=2))
            return
        results = []
        if args.game == 'deja_vu':
            for command in range(12):
                click(275, 17)
                click(70, 70)
                current = idle()
                assert 'The stall door is already closed.' in current['console_tail']
                results.append({'command': command, 'continue': current['click_to_continue']})
            capture('legacy-repeated-short-responses')
        if args.game in ('shadowgate', 'uninvited'):
            for title in ('Open', 'Close', 'Open'):
                current = state()
                control = next(c for c in current['interface']['controls'] if c['title'] == title)
                left, top, right, bottom = control['bounds']
                click((left + right) // 2, (top + bottom) // 2)
                current = state()
                window = next(w for w in current['interface']['windows'] if w['reference'] == 131)
                left, top, right, bottom = window['inner_bounds']
                click((left + right) // 2, (top + bottom) // 2)
                current = idle()
                inventories = [w for w in current['interface']['windows']
                               if w['reference'] < 128 and w['object'] == 1 and w['visible']]
                assert bool(inventories) == (title == 'Open'), 'Inventory queue effect did not complete'
                assert not current['scripts']['frames'], 'Command still owns a suspended script'
                capture(args.game + '-' + title.lower() + '-self')
                results.append({'command': title, 'continue': current['click_to_continue'],
                                'inventory_visible': bool(inventories)})
        for label, obj, source, target, expected in (() if args.game != 'deja_vu2' else (
                ('pants', 1020, (90, 60), (190, 65), 'The pair of pants is now on you.'),
                ('coat', 946, (75, 65), (218, 80), 'You slip into the trenchcoat.'))):
            drag(source, target)
            click(220, 30)
            click(*target)
            click(302, 60)
            current = idle()
            assert expected in current['console_tail'], label
            assert current['object_attributes_signed16'][obj][0] == 1, label
            assert not current['console_explicit_pause'], label
            interface = current['interface']
            assert interface['console_history_reader'] == interface['console_history_writer'], label
            capture(label + '-immediate-response')
            results.append({'item': label, 'continue': current['click_to_continue'],
                            'reader': interface['console_history_reader'],
                            'writer': interface['console_history_writer']})
        assert set(render_expectations) == set(rendered_checks), 'Unexercised rendered expectation'
        client.close()
        receipt = {'result': 'PASS', 'opening_pages': pages, 'clothing': results,
                   'captures': captures, 'rendered_checks': rendered_checks, 'exit_code': client.process.returncode,
                   'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest()}
        (client.root / 'display-result.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
        print(json.dumps(receipt))
    except BaseException:
        client.abort()
        raise


if __name__ == '__main__':
    main()
