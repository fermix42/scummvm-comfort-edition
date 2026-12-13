# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise Amiga torch protection and counter displays using ordinary actions."""
import argparse
import hashlib
import json
import time
from pathlib import Path

from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exe', type=Path, required=True)
    parser.add_argument('--data', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--enabled', action='store_true')
    parser.add_argument('--master-off', action='store_true')
    parser.add_argument('--counter', action='store_true', help='Test the turn counter display instead of torch protection')
    parser.add_argument('--game', choices=('shadowgate', 'uninvited', 'deja_vu2'), default='shadowgate')
    parser.add_argument('--pillow', type=Path, help='Pillow module directory for counter image checks')
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[2]
    c = Client(args.exe.resolve(), args.out, repo / 'dists/engine-data')
    (c.root / 'profile.ini').write_text(
        '[scummvm]\nautosave_period=0\nconfirm_exit=false\ndisable_saved_screenshot_osd=true\n'
        'enable_unsupported_game_warning=false\n'
        '\n[cli-game]\nengineid=macventure\ngameid=shadowgate\nplatform=amiga\n'
        f'path={args.data.resolve()}\nce_cheats_enabled={str(not args.master_off).lower()}\n'
        f'{args.game + "_turn_counter" if args.counter else "shadowgate_eternal_initial_torch"}={str(args.enabled).lower()}\n')
    profile = c.root / 'profile.ini'
    profile.write_text(profile.read_text().replace('gameid=shadowgate', 'gameid=' + args.game))

    def title_mask(label):
        import sys
        if args.pillow:
            sys.path.insert(0, str(args.pillow))
        from PIL import Image
        prior = set((c.root / 'screenshots').glob('*.png'))
        c.command('screenshot', label=label)
        capture = (set((c.root / 'screenshots').glob('*.png')) - prior).pop()
        with Image.open(capture) as source:
            frame = source.convert('RGB').resize((320, 200), Image.Resampling.NEAREST)
            background = frame.getpixel((130, 1))
            pixels = list(frame.crop((130, 0, 195, 10)).get_flattened_data())
        assert any(pixel != background for pixel in pixels) == (args.enabled and not args.master_off)
        return hashlib.sha256(bytes(channel for pixel in pixels for channel in pixel)).hexdigest()

    def click(x, y):
        for phase in ('down', 'up'):
            c.command('input', kind='mouse_button', x=x, y=y, button=1, phase=phase)
        time.sleep(.15)

    def settle():
        deadline = time.monotonic() + 45
        while time.monotonic() < deadline:
            s = c.command('inspect')['adapter']
            if not s.get('available') or 'click_to_continue' not in s:
                time.sleep(.1)
                continue
            if s['click_to_continue'] and s['console_tail']:
                click(220, 20)
            elif s['save_allowed'] or s['game_state'] == 3:
                return s
            time.sleep(.1)
        raise AssertionError('No settled gameplay boundary')

    try:
        c.launch(args.data.resolve(), 'amiga', args.game, engine='macventure')
        initial = settle()
        counters = [] if args.counter else [initial['globals_signed16'][64]]
        turns = [initial['globals_signed16'][4]]
        masks = [title_mask('initial-counter')] if args.counter else []
        if not args.counter:
            assert args.game == 'shadowgate' and counters[0] > 0
        protected = args.enabled and not args.master_off
        for index in range(4 if args.counter else 16):
            if args.game == 'shadowgate':
                click(250 if index % 2 == 0 else 277, 20)
                click(95, 90)
            else:
                selected = c.command('inspect')['adapter']['selection']
                click(218, 17)
                if not selected:
                    click(293, 60)
            s = settle()
            if not args.counter:
                counters.append(s['globals_signed16'][64])
            turns.append(s['globals_signed16'][4])
            if args.counter:
                assert turns[-1] == turns[-2] + 1, turns
                masks.append(title_mask(f'turn-{index + 1}'))
            elif protected:
                assert counters[-1] == counters[0], counters
                assert s['game_state'] != 3
            elif counters[-1] <= 0:
                break
        if args.counter:
            assert len(set(masks)) == (len(masks) if protected else 1), masks
        elif not protected:
            assert min(counters) <= 0, counters
        c.command('screenshot', label='torch-result')
        c.close()
        (c.root / 'result.json').write_text(json.dumps({
            'result': 'PASS', 'enabled': args.enabled, 'master_off': args.master_off,
            'counters': counters, 'turns': turns, 'counter_display': args.counter, 'title_masks': masks,
            'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest()
        }, indent=2) + '\n')
    finally:
        if c.process.poll() is None:
            c.abort()


if __name__ == '__main__':
    main()
