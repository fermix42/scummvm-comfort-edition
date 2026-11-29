#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check production manual/automatic save policy with real game resources.

Optional checkpoint is copied into the owned root; no original save is edited.
Gooka uses its existing GOOKA_TEST language to start a new game.
"""
import argparse
import hashlib
import json
import os
import shutil
import time
from pathlib import Path
from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'artifacts'):
        parser.add_argument('--' + name, type=Path, required=True)
    for name in ('engine', 'gameid', 'platform'):
        parser.add_argument('--' + name, required=True)
    parser.add_argument('--checkpoint', type=Path)
    parser.add_argument('--interval', type=int, default=4)
    parser.add_argument('--color-code-assist', action='store_true', help='Use the existing Cine color-code option only in this test profile')
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    run = args.artifacts / 'run'
    previous_hook = os.environ.get('GOOKA_TEST')
    if args.engine == 'gooka':
        os.environ['GOOKA_TEST'] = ('load:10;ticks:200;wait:60000;quit' if args.checkpoint
                                   else 'newgame;esc;ticks:200;wait:60000;quit')
    c = Client(args.exe, run, args.extra)
    try:
        if args.checkpoint:
            shutil.copy2(args.checkpoint, run / 'saves' / 'cli-game.010')
        (run / 'profile.ini').write_text(
            '[scummvm]\nconfirm_exit=false\nconsole=false\nenable_unsupported_game_warning=false\n'
            f'originalsaveload=false\ngui_saveload_chooser=list\nautosave_period={args.interval}\n'
            f'[cli-game]\nengineid={args.engine}\ngameid={args.gameid}\nplatform={args.platform}\n'
            f'path={args.game.resolve()}\ncheck_gamedata=false\n'
            + ('save_slot=10\n' if args.checkpoint else '')
            + ('accept_any_color_code=true\n' if args.color_code_assist else ''))
        c.launch(args.game, args.platform, args.gameid, args.engine)
        time.sleep(1)
        if args.engine == 'gooka':
            c.command('input', kind='key', key=27, ascii=27, phase='down')
            c.command('input', kind='key', key=27, ascii=27, phase='up')
        deadline = time.monotonic() + (90 if args.engine == 'cine' else 25)
        attempts = 0
        while time.monotonic() < deadline:
            response = c.command('save', slot=1, description='Policy manual', check=False)
            if response.get('ok'):
                break
            if args.engine == 'cine':
                if attempts % 20 == 0:
                    c.command('screenshot')
                for code in (27, 32, 13):
                    c.command('input', kind='key', key=code, ascii=code, phase='down')
                    time.sleep(.05)
                    c.command('input', kind='key', key=code, ascii=code, phase='up')
                plan_file = args.artifacts / 'input.json'
                clicks = json.loads(plan_file.read_text()) if plan_file.exists() else [[150, 187]]
                for x, y in clicks:
                    c.command('input', kind='mouse_button', x=x, y=y, button=1, phase='down')
                    time.sleep(.05)
                    c.command('input', kind='mouse_button', x=x, y=y, button=1, phase='up')
            attempts += 1
            time.sleep(.15)
        else:
            c.command('screenshot')
            raise AssertionError(('Manual save never became available', response))
        assert not c.command('save', slot=0, description='Forbidden manual', check=False)['ok']
        if args.engine == 'cine':
            # Starting from the real manual save avoids an intro-time missed
            # autosave postponing the timer for five minutes.
            c.close()
            profile = run / 'profile.ini'
            profile.write_text(profile.read_text() + '\nsave_slot=1\n')
            c = Client(args.exe, run, args.extra, transcript=args.artifacts / 'warm.jsonl')
            c.launch(args.game, args.platform, args.gameid, args.engine)
        deadline = time.monotonic() + args.interval + 8
        while time.monotonic() < deadline:
            saves = c.command('saves')['saves']
            autos = [s for s in saves if s['chooser_slot'] == 0 and s['autosave']]
            if autos:
                break
            if args.engine == 'gooka':
                c.command('input', kind='key', key=27, ascii=27, phase='down')
                c.command('input', kind='key', key=27, ascii=27, phase='up')
            time.sleep(.1)
        else:
            raise AssertionError(('No periodic autosave', saves))
        auto = autos[0]
        assert not auto['manual_allowed'] and auto['write_protected'] and auto['deletable'], auto
        manual = next(s for s in saves if s['chooser_slot'] == 1)
        assert manual['manual_allowed'] and not manual['write_protected'] and manual['deletable'], manual
        c.command('load', slot=1)
        auto_file = run / 'saves' / auto['file']
        auto_hash = hashlib.sha256(auto_file.read_bytes()).hexdigest()
        time.sleep(1.2)  # A wrongful pre-load save must change time metadata.
        c.command('load', slot=0)
        assert hashlib.sha256(auto_file.read_bytes()).hexdigest() == auto_hash, 'Loading autosave replaced itself'
        c.command('screenshot')
        c.close()
    except BaseException:
        c.abort()
        raise
    finally:
        if previous_hook is None:
            os.environ.pop('GOOKA_TEST', None)
        else:
            os.environ['GOOKA_TEST'] = previous_hook
    (args.artifacts / 'summary.json').write_text(json.dumps({
        'result': 'PASS', 'engine': args.engine, 'gameid': args.gameid,
        'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
        'manual_slot': manual, 'autosave_slot': auto,
        'manual_zero_rejected': True, 'manual_and_auto_loaded': True,
        'autosave_not_overwritten_by_restore': True}, indent=2) + '\n')
    print('PASS:', args.engine, 'manual save, reserved 0, autosave, metadata and restores')


if __name__ == '__main__':
    main()
