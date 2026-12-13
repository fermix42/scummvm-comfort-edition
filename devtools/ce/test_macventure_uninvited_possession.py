# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise possession thresholds with ordinary Amiga Uninvited actions."""
import argparse
import hashlib
import json
import time
from pathlib import Path

from test_cli_client import Client


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--exe', type=Path, required=True)
    p.add_argument('--data', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    p.add_argument('--enabled', action='store_true')
    p.add_argument('--master-off', action='store_true')
    p.add_argument('--limit', type=int, default=570)
    args = p.parse_args()
    repo = Path(__file__).resolve().parents[2]
    c = Client(args.exe.resolve(), args.out, repo / 'dists/engine-data')
    (c.root / 'profile.ini').write_text(
        '[scummvm]\nautosave_period=0\nconfirm_exit=false\nenable_unsupported_game_warning=false\n'
        'disable_saved_screenshot_osd=true\n\n[cli-game]\nengineid=macventure\ngameid=uninvited\nplatform=amiga\n'
        f'path={args.data.resolve()}\nce_cheats_enabled={str(not args.master_off).lower()}\n'
        f'uninvited_disable_possession={str(args.enabled).lower()}\n')
    protected = args.enabled and not args.master_off
    warnings = set()
    turns = []

    def state():
        return c.command('inspect')['adapter']

    def click(x, y):
        for phase in ('down', 'up'):
            c.command('input', kind='mouse_button', x=x, y=y, button=1, phase=phase)
        time.sleep(.03)

    def settle(expected=None):
        deadline = time.monotonic() + 45
        while time.monotonic() < deadline:
            s = state()
            if 'click_to_continue' not in s:
                time.sleep(.03)
                continue
            warnings.update(t['text'] for t in s['scripts']['recent_text'] if t['text'] in (2022, 2023, 2024, 2025))
            assert not protected or not warnings, ('Possession warning with cheat enabled', sorted(warnings))
            if s['game_state'] == 3:
                return s
            if s['click_to_continue'] and s['console_tail']:
                click(220, 20)
            elif s['save_allowed'] and (expected is None or s['globals_signed16'][4] >= expected):
                return s
            time.sleep(.01)
        raise AssertionError('No settled action boundary')

    def door_action(name, s):
        control = next(v for v in s['interface']['controls'] if v['title'] == name)
        l, t, r, b = control['bounds']
        selected = bool(s['selection'])
        click((l + r) // 2, (t + b) // 2)
        if not selected:
            w = next(v for v in s['interface']['windows'] if v['reference'] == 132)
            a = s['object_attributes_signed16'][110]
            click(w['inner_bounds'][0] + a[9] + 2, w['inner_bounds'][1] + a[10] + 2)
        return settle(s['globals_signed16'][4] + 1)

    try:
        c.launch(args.data.resolve(), 'amiga', 'uninvited', engine='macventure')
        s = settle()
        s = door_action('Open', s)
        s = door_action('Go', s)
        assert s['room'] != 3, 'Must leave the burning car before testing possession'
        while s['globals_signed16'][4] < args.limit and s['game_state'] != 3:
            before = s['globals_signed16'][4]
            if s['selection'] and s['selection'] != [1]:
                click(293, 60)
                click(218, 17)
            else:
                click(218, 17)
                if not s['selection']:
                    click(293, 60)
            s = settle(before + 1)
            count = s['globals_signed16'][4]
            assert count == before + 1, (before, count)
            turns.append(count)
            if count % 50 == 0:
                print(f'turn {count}, state {s["game_state"]}, warnings {sorted(warnings)}', flush=True)
        count = s['globals_signed16'][4]
        if protected:
            assert count == args.limit and s['game_state'] != 3 and not warnings
        elif args.limit >= 565:
            assert count == 565 and s['game_state'] == 3 and 2025 in warnings
        else:
            assert count == args.limit and 2022 in warnings and s['game_state'] != 3
        c.command('screenshot', label='possession-result')
        c.close()
        (c.root / 'result.json').write_text(json.dumps({
            'result': 'PASS', 'enabled': args.enabled, 'master_off': args.master_off,
            'final_turn': count, 'game_state': s['game_state'], 'warning_ids': sorted(warnings),
            'turns': turns, 'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest()
        }, indent=2) + '\n')
    finally:
        if c.process.poll() is None:
            c.abort()


if __name__ == '__main__':
    main()
