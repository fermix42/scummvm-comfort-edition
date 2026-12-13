#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check Amiga window move/resize input and captured outline previews.

Requires Pillow, installed game data and a fresh native-test root. This checks
CE interaction contracts; retained captures require separate fidelity review.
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

    def mouse(x, y, phase=None):
        client.command('input', kind='mouse_move', x=x, y=y)
        if phase:
            client.command('input', kind='mouse_button', x=x, y=y,
                           button=1, phase=phase)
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

    def inventory():
        return next(w for w in state()['interface']['windows']
                    if w['visible'] and w['reference'] < 128 and w['object'] == 1)

    def bounds(reference):
        return next(w['bounds'] for w in state()['interface']['windows']
                    if w['reference'] == reference)

    def resize_window(reference, width, height, label, requested=None):
        original = bounds(reference)
        left, top, right, bottom = original
        mouse(left + 20, top + 4, 'down')
        mouse(left + 20, top + 4, 'up')
        mouse(right - 5, bottom - 5, 'down')
        target_width, target_height = requested or (width, height)
        mouse(left + target_width - 5, top + target_height - 5)
        capture(label + '-held')
        if bounds(reference) != original:
            raise AssertionError('Resize changed window geometry before release')
        mouse(left + width - 5, top + height - 5, 'up')
        capture(label + '-released')
        expected = [left, top, left + width, top + height]
        if bounds(reference) != expected:
            raise AssertionError(('Incorrect size limit', bounds(reference), expected))

    def gesture(label, press, delta, expected):
        before_bounds = inventory()['bounds']
        mouse(*press, 'down')
        before = capture(label + '-pressed')
        target = (press[0] + delta[0], press[1] + delta[1])
        mouse(*target)
        held = capture(label + '-held')
        if inventory()['bounds'] != before_bounds:
            raise AssertionError('Window geometry changed before release')
        left, top, right, _ = expected
        # Resize shares the old top edge; sample its moved bottom edge instead.
        edge_y = expected[3] - 1 if label == 'resize' else top
        changed = 0
        for index in range(1, 20):
            x = left + index * (right - left - 1) // 20
            px = min(held.width - 1, int((x + 0.5) * held.width / 320))
            py = min(held.height - 1, int((edge_y + 0.5) * held.height / 200))
            changed += before.getpixel((px, py)) != held.getpixel((px, py))
        if changed < 8:
            raise AssertionError('Captured outline preview is missing')
        mouse(*target, 'up')
        capture(label + '-released')
        if inventory()['bounds'] != expected:
            raise AssertionError(('Incorrect released geometry', inventory()['bounds'], expected))

    try:
        client.launch(args.data, 'amiga', args.game, engine='macventure')
        time.sleep(4)
        deadline = time.monotonic() + 60
        while time.monotonic() < deadline:
            current = state()
            if current['click_to_continue']:
                for phase in ('down', 'up'):
                    client.command('input', kind='key', key=13, ascii=13, phase=phase)
            elif (not current['waiting_for_sound'] and not current['sound_playing']
                  and not current['pending_text_count']
                  and any(w['reference'] == 129 and w['object']
                          for w in current['interface']['windows'])):
                break
            time.sleep(0.4)
        else:
            raise AssertionError('Opening did not settle')
        old_layout = args.game in ('deja_vu', 'uninvited')
        root_reference = inventory()['reference']
        minimums = ((root_reference, (30, 30) if old_layout else (45, 45)),
                    (130, (80, 30) if old_layout else (108, 54)))
        for reference, minimum in minimums:
            original = bounds(reference)
            resize_window(reference, *minimum, 'minimum-' + str(reference), requested=(20, 20))
            client.command('save', slot=901 if reference == root_reference else 902,
                           description='Minimum window geometry')
            resize_window(reference, original[2] - original[0], original[3] - original[1],
                          'restore-' + str(reference))
        left, top, right, bottom = inventory()['bounds']
        command = next(c for c in state()['interface']['controls'] if c['title'] == 'Open')
        l, t, r, b = command['bounds']
        mouse((l + r) // 2, (t + b) // 2, 'down')
        mouse((l + r) // 2, (t + b) // 2, 'up')
        baseline = state()
        if baseline['selected_action'] != command['action']:
            raise AssertionError('Open control did not become selected')
        mouse(left, bottom - 3, 'down')
        mouse(left, bottom - 3, 'up')
        current = state()
        if (current['selected_action'] != baseline['selected_action']
                or current['selection'] != baseline['selection']
                or current['console_tail'] != baseline['console_tail']):
            raise AssertionError('Window frame click dispatched a game command')
        capture('frame-activation-only')
        moved = [left - 20, top + 12, right - 20, bottom + 12]
        gesture('move', (left + 30, top + 4), (-20, 12), moved)
        left, top, right, bottom = moved
        moved = [left - 10, top + 5, right - 10, bottom + 5]
        gesture('move-right-title', (right - 5, top + 4), (-10, 5), moved)
        left, top, right, bottom = moved
        gesture('resize', (right - 5, bottom - 5), (-12, 10),
                [left, top, right - 12, bottom + 10])
        left, top, _, _ = inventory()['bounds']
        idle = capture('close-idle')
        mouse(left + 13, top + 5, 'down')
        pressed = capture('close-held-inside')
        px = int((left + 0.5) * idle.width / 320)
        py = int((top + 0.5) * idle.height / 200)
        if idle.getpixel((px, py)) == pressed.getpixel((px, py)):
            raise AssertionError('Close boundary press has no captured feedback')
        mouse(left - 8, top + 5)
        outside = capture('close-held-outside')
        if idle.getpixel((px, py)) != outside.getpixel((px, py)):
            raise AssertionError('Close feedback did not clear outside the gadget')
        mouse(left - 8, top + 5, 'up')
        inventory()  # Cancelling must leave the window visible.
        capture('close-cancelled')

        gameplay = state()
        original = inventory()['bounds']
        left, top, right, bottom = original
        mouse(left + 20, top + 4, 'down')
        mouse(319, 199)
        capture('screen-edge-held')
        if inventory()['bounds'] != original:
            raise AssertionError('Movement changed geometry before release')
        edge_left, edge_top = 320 - (right - left), 200 - (bottom - top)
        # Reversing one pixel must move one pixel immediately after clamping.
        mouse(edge_left + 19, edge_top + 4)
        mouse(edge_left + 19, edge_top + 4, 'up')
        expected = [edge_left - 1, edge_top, 319, 200]
        if inventory()['bounds'] != expected:
            raise AssertionError(('Pointer reversal did not follow the edge',
                                  inventory()['bounds'], expected))
        capture('screen-edge-reversed')
        mouse(edge_left + 19, edge_top + 4, 'down')
        mouse(left + 20, top + 4)
        mouse(left + 20, top + 4, 'up')
        if inventory()['bounds'] != original:
            raise AssertionError('Window did not return from the screen edge')
        after = state()
        for key in ('object_attributes_signed16', 'globals_signed16', 'game_state'):
            if after[key] != gameplay[key]:
                raise AssertionError('Window gestures changed gameplay: ' + key)

        exits = next(w for w in state()['interface']['windows'] if w['reference'] == 132)
        left, top, right, bottom = exits['bounds']
        mouse(right - 2, top + 4, 'down')
        mouse(right - 2, top + 4, 'up')
        active = capture('exits-title-active').resize((320, 200), Image.Resampling.NEAREST)
        commands = next(w for w in state()['interface']['windows'] if w['reference'] == 128)
        l, t, _, _ = commands['bounds']
        mouse(l + 20, t + 4, 'down')
        mouse(l + 20, t + 4, 'up')
        inactive = capture('exits-title-inactive').resize((320, 200), Image.Resampling.NEAREST)
        ink = active.getpixel((0, 10))
        title_box = (left + 3, top + 1, left + 31, top + 9)
        active_ink = sum(pixel == ink for pixel in active.crop(title_box).getdata())
        inactive_ink = sum(pixel == ink for pixel in inactive.crop(title_box).getdata())
        if not 0 < inactive_ink < active_ink:
            raise AssertionError(('Inactive title has no captured stipple', active_ink, inactive_ink))
        result = {'result': 'PASS', 'game': args.game,
                  'exe_sha256': hashlib.sha256(exe.read_bytes()).hexdigest(),
                  'world_sha256': hashlib.sha256(json.dumps(
                      {key: gameplay[key] for key in ('object_attributes_signed16', 'globals_signed16')},
                      sort_keys=True).encode()).hexdigest(),
                  'checks': ['frame activates without command', 'held geometry stable', 'captured outline preview',
                             'release commits move', 'right title remains draggable',
                             'resize preserves grab offset', 'close press feedback',
                             'close outside cancellation', 'platform size limits',
                             'minimum window snapshots accepted',
                             'screen-edge pointer reversal', 'window input preserves gameplay',
                             'captured inactive title stipple'],
                  'limit': 'Other window controls and original equivalence require separate review',
                  'frames': frames}
        (client.root / 'windows-result.json').write_text(json.dumps(result, indent=2) + '\n')
        print(json.dumps(result))
    finally:
        client.close()
        if client.process.returncode != 0:
            raise AssertionError('Native process did not exit normally')


if __name__ == '__main__':
    main()
