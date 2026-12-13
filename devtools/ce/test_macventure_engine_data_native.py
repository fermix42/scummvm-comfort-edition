#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Capture bounded native MacVenture resource frames for exact build comparison.

The supplied JSON lists game/platform/path objects for privately installed games.
No reference assets or full-game qualification are supplied or claimed.
"""
import argparse
import hashlib
import json
import time
from pathlib import Path
from PIL import Image
from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'games', 'root'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--baseline', type=Path)
    args = parser.parse_args()
    assert not args.root.exists(), 'Use a fresh owned native-test root'
    args.root.mkdir(parents=True)
    results = []
    baseline = {game['name']: game['frames'] for game in json.loads(args.baseline.read_text(encoding='utf-8'))['games']} if args.baseline else {}
    for game in json.loads(args.games.read_text(encoding='utf-8')):
        name = game['platform'] + '-' + game['game']
        client = Client(args.exe, args.root / name, args.extra, offscreen=True)
        try:
            (client.root / 'profile.ini').write_text(
                '[scummvm]\ndisable_saved_screenshot_osd=true\nautosave_period=0\n'
                'confirm_exit=false\nenable_unsupported_game_warning=false\n\n'
                '[cli-game]\nengineid=macventure\ngameid=' + game['game'] + '\nplatform=' + game['platform'] +
                '\ncheck_gamedata=false\nce_playthrough_tracking=true\npath=' + str(Path(game['path'])) + '\n', encoding='utf-8')
            client.launch(Path(game['path']), game['platform'], game=game['game'], engine='macventure')
            client.command('wait', field='adapter.available', equals=True, timeout_ms=15000)
            frames = []
            for stage in ('opening', 'after-click'):
                if stage == 'after-click':
                    client.command('input', kind='mouse_move', x=220, y=20)
                    for phase in ('down', 'up'):
                        client.command('input', kind='mouse_button', x=220, y=20, button=1, phase=phase)
                        time.sleep(0.1)
                time.sleep(3)
                state = client.command('inspect')['adapter']
                assert state['available'], state
                before = set((client.root / 'screenshots').glob('*.png'))
                client.command('screenshot', label=stage)
                captures = set((client.root / 'screenshots').glob('*.png')) - before
                assert len(captures) == 1
                def read_frame(capture):
                    with Image.open(capture) as image:
                        pixels = image.convert('RGB')
                        return dict(stage=stage, size=list(pixels.size),
                                    pixels_sha256=hashlib.sha256(pixels.tobytes()).hexdigest(),
                                    cursor=state.get('interface', {}).get('cursor'))
                frame = read_frame(captures.pop())
                if name in baseline:
                    expected = next(row for row in baseline[name] if row['stage'] == stage)
                    # Asynchronous presentation may be at a different phase.
                    # Require an entire matching frame; never mask it.
                    deadline = time.monotonic() + 15
                    while frame != expected and time.monotonic() < deadline:
                        time.sleep(0.15)
                        state = client.command('inspect')['adapter']
                        before = set((client.root / 'screenshots').glob('*.png'))
                        client.command('screenshot', label=stage + '-phase')
                        capture = set((client.root / 'screenshots').glob('*.png')) - before
                        assert len(capture) == 1
                        frame = read_frame(capture.pop())
                frames.append(frame)
            client.close()
            client = None
            results.append(dict(name=name, frames=frames))
            print(name, 'captured', flush=True)
        finally:
            if client is not None:
                client.abort()
    report = dict(exe_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(), games=results,
                  coverage='Two bounded native resource frames per game; no full gameplay route')
    if args.baseline:
        previous = json.loads(args.baseline.read_text(encoding='utf-8'))
        report['pixel_exact_baseline_comparison'] = previous['games'] == results
    (args.root / 'result.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    assert not args.baseline or report['pixel_exact_baseline_comparison'], 'Native frames or pointer state differ; inspect retained captures'


if __name__ == '__main__':
    main()
