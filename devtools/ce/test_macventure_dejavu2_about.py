#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the normal Deja Vu II About menu and modal lifecycle.

Native CE checks only; this does not establish original presentation equivalence.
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
    parser.add_argument('--mode', choices=('full', 'opening', 'fragment', 'credits', 'quit'), default='full')
    parser.add_argument('--capture-frames', action='store_true')
    args = parser.parse_args()
    args.root = args.root.resolve()
    assert not args.root.exists(), 'Use a fresh isolated root'
    extra = Path(__file__).resolve().parents[2] / 'dists/engine-data'
    client = Client(args.exe.resolve(), args.root, extra, capture_audio=True)
    result = dict(result='RUNNING', mode=args.mode, exe_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(), observations=[])
    receipt = args.root.with_suffix('.about.json')

    def save_receipt():
        receipt.write_text(json.dumps(result, indent=2), encoding='utf-8')

    def state():
        return client.command('inspect')['adapter']

    def mouse(phase, x, y):
        if phase == 'move':
            client.command('input', kind='mouse_move', x=x, y=y)
        else:
            client.command('input', kind='mouse_button', button=1, phase=phase, x=x, y=y)
        time.sleep(.1)

    def click(x, y):
        for phase in ('move', 'down', 'up'):
            mouse(phase, x, y)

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
            time.sleep(.1)
        raise AssertionError('No coherent gameplay boundary')

    def world(current):
        return [current[k] for k in ('room', 'globals_signed16', 'object_attributes_signed16', 'random_kind', 'random_seed', 'console_tail')] + [current['interface']['console_scroll']]

    def wait_phase(phase):
        deadline = time.monotonic() + 120
        while time.monotonic() < deadline:
            current = state()
            assert current['interface']['about_playing'], current['interface']
            about = current['interface'].get('about', {})
            if about.get('phase') == phase and (phase != 4 or about.get('credits_presented', 0) > 0):
                result['observations'].append(about)
                save_receipt()
                return about
            if args.capture_frames and about.get('phase') == 2:
                client.command('screenshot')
                shot = sorted((args.root / 'screenshots').glob('*.png'))[-1]
                observed = state()['interface'].get('about', {})
                stable = observed.get('phase') == 2 and observed.get('fragment_frames') == about.get('fragment_frames')
                result.setdefault('frame_captures', []).append(dict(frame=about['fragment_frames'], stable=stable,
                    screenshot=str(shot), screenshot_sha256=hashlib.sha256(shot.read_bytes()).hexdigest()))
                save_receipt()
            time.sleep(.05)
        raise AssertionError(('About phase deadline', phase))

    try:
        (args.root / 'profile.ini').write_text('[scummvm]\ndisable_saved_screenshot_osd=true\nenable_unsupported_game_warning=false\nconsole=false\nconfirm_exit=false\ngui_return_to_launcher_at_exit=false\nautosave_period=0\nce_achievements_popups_enabled=false\n\n[cli-game]\nengineid=macventure\ngameid=deja_vu2\nplatform=macintosh\ncheck_gamedata=false\npath=' + str(args.data.resolve()) + '\n', encoding='utf-8')
        client.launch(args.data.resolve(), 'macintosh', game='deja_vu2', engine='macventure')
        before = settle()
        client.command('save', slot=17, description='Before About')
        previous_save = args.root / 'saves/cli-game.017'
        previous_digest = hashlib.sha256(previous_save.read_bytes()).hexdigest()
        menu = next(m for m in before['interface']['menus'] if any(e['action'] == 0 and e['title'].startswith('About ') for e in m['entries']))
        x, y = center(menu['bounds'])
        mouse('move', x, y)
        mouse('down', x, y)
        current = state()
        menu = next(m for m in current['interface']['menus'] if m['title'] == menu['title'])
        index = next(i for i, e in enumerate(menu['entries']) if e['action'] == 0 and e['title'].startswith('About '))
        left, top, right, _ = menu['dropdown_bounds']
        x, y = (left + right) // 2, top + index * menu['row_height'] + menu['row_height'] // 2
        mouse('move', x, y)
        mouse('up', x, y)
        about = wait_phase(1)
        if args.capture_frames:
            mouse('move', 500, 0)
        current = state()
        assert not current['save_allowed']
        rejected = client.command('save', slot=17, description='Must reject modal save', check=False)
        assert not rejected.get('ok') and rejected.get('error') == 'save_load_not_allowed', rejected
        assert hashlib.sha256(previous_save.read_bytes()).hexdigest() == previous_digest
        result['modal_save_rejection'] = rejected
        if args.mode == 'quit':
            client.close()
        else:
            if args.mode in ('fragment', 'credits'):
                about = wait_phase(2 if args.mode == 'fragment' else 4)
                client.command('screenshot')
            if args.mode == 'full':
                about = wait_phase(3)
                assert about['credits_presented'] == 16 and about['fragment_frames'] > 0
                result['confirmation'] = about
                client.command('screenshot')
                click(0, 0)
                assert state()['interface']['about']['confirmation_ready']
                for phase in ('down', 'up'):
                    client.command('input', kind='key', key=120, ascii=120, phase=phase)
                assert state()['interface']['about']['confirmation_ready']
                click(*center(about['button_bounds']))
            else:
                for phase in ('down', 'up'):
                    client.command('input', kind='key', key=27, ascii=27, phase=phase)
            after = settle()
            assert not after['interface']['about_playing']
            assert world(after) == world(before), 'About changed gameplay or saved viewport state'
            assert hashlib.sha256(previous_save.read_bytes()).hexdigest() == previous_digest
            client.command('save', slot=18, description='After About')
            saved = args.root / 'saves/cli-game.018'
            saved_digest = hashlib.sha256(saved.read_bytes()).hexdigest()
            client.close()
            client = Client(args.exe.resolve(), args.root, extra, startup_slot=18)
            client.launch(args.data.resolve(), 'macintosh', game='deja_vu2', engine='macventure')
            restored = settle()
            assert world(restored) == world(after), 'Cold restore changed post-About state'
            assert hashlib.sha256(saved.read_bytes()).hexdigest() == saved_digest
            assert hashlib.sha256(previous_save.read_bytes()).hexdigest() == previous_digest
            client.close()
            result['cold_restore_exact'] = True
        assert hashlib.sha256(previous_save.read_bytes()).hexdigest() == previous_digest
        audio = args.root / 'audio.raw'
        assert audio.is_file() and audio.stat().st_size > 0
        result.update(result='PASS', software_audio_bytes=audio.stat().st_size,
                      scope='Native CE normal-menu About lifecycle, protected modal save and unchanged gameplay RNG/world/text/viewport with cold restore where applicable; no original equivalence')
        save_receipt()
        print(json.dumps(result))
    except BaseException as error:
        result.update(result='FAIL', error=repr(error))
        save_receipt()
        client.abort()
        raise


if __name__ == '__main__':
    main()
