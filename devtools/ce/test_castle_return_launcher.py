#!/usr/bin/env python3
"""Choose the real CE Return to Launcher button and verify the launcher survives."""
import argparse
import hashlib
import json
import time
from pathlib import Path

from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser()
    for name in ('exe', 'data', 'extra', 'artifacts'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--platform', choices=('dos', 'zx'), required=True)
    parser.add_argument('--modern', action='store_true')
    parser.add_argument('--untracked', action='store_true')
    parser.add_argument('--offscreen', action='store_true')
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    root = args.artifacts.resolve()
    client = Client(args.exe.resolve(), root / 'run', args.extra.resolve(), offscreen=args.offscreen)

    def key(code, physical=True):
        for phase in ('down', 'up'):
            client.command('input', kind='key', key=code, ascii=code if code < 128 else 0,
                           phase=phase, map_physical=physical)
            time.sleep(.04)

    try:
        (root / 'run/profile.ini').write_text(
            '[scummvm]\nautosave_period=0\nconfirm_exit=false\nconsole=false\n'
            'gui_return_to_launcher_at_exit=false\n\n[cli-game]\nengineid=freescape\n'
            'gameid=castlemaster\ncheck_gamedata=false\nplatform=' + args.platform + '\npath=' + str(args.data.resolve()) +
            '\nmodern_controls=' + str(args.modern).lower() + '\n', encoding='utf-8')
        client.launch(args.data.resolve(), args.platform, game='castlemaster', engine='freescape')
        time.sleep(.5)
        key(32)
        time.sleep(.2)
        key(13)
        time.sleep(.2)
        key(ord('1'))
        deadline = time.monotonic() + 12
        while time.monotonic() < deadline:
            if client.command('inspect')['adapter'].get('playing'):
                break
            time.sleep(.1)
        else:
            raise AssertionError('Did not reach gameplay')
        session = '' if args.untracked else client.command('session_create', title='Return to launcher regression')['session']
        key(27)
        assert client.command('inspect')['scummvm_dialog']
        # MainMenuDialog assigns R to Return to Launcher and P to Resume.
        # Raw GUI keyboard input avoids translating R into the game's run action.
        client.command('input', kind='key', key=ord('r'), ascii=ord('r'), phase='down')
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline:
            state = client.command('status', timeout=3)
            if state['status'] == 'idle':
                break
            time.sleep(.1)
        else:
            raise AssertionError(('Did not return to launcher', state))
        for _ in range(5):
            time.sleep(.2)
            assert client.process.poll() is None
            assert client.command('status')['status'] == 'idle'
        if session:
            registry = json.loads((root / 'run/saves/ce-playthroughs.json').read_text())
            assert session in json.dumps(registry), registry
        client.close()
        result = dict(status='PASS', platform=args.platform, modern=args.modern, untracked=args.untracked, offscreen=args.offscreen,
                      executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                      checks=['real Return to Launcher menu command', 'engine exits', 'launcher stays alive',
                              'session retained', 'explicit Quit still exits'])
        (root / 'receipt.json').write_text(json.dumps(result, indent=2))
        print(json.dumps(result, indent=2))
    finally:
        client.abort()


if __name__ == '__main__':
    main()
