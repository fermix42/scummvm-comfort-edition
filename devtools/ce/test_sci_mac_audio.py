#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Bounded native SCI Macintosh driver/mixer test; no reference equivalence claim."""
import argparse
import array
import hashlib
import json
from pathlib import Path
import subprocess
import time

from test_cli_client import Client


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--exe', type=Path, required=True)
    p.add_argument('--data', type=Path, required=True)
    p.add_argument('--root', type=Path, required=True)
    p.add_argument('--game', choices=['hoyle1', 'hoyle2', 'sq3', 'castlebrain'], required=True)
    p.add_argument('--music-driver', default='auto', choices=['auto', 'adlib',
                   'mac_sci_authentic', 'mac_sci_enhanced', 'mac_sci_enhanced_stereo', 'mt32'])
    p.add_argument('--extra', type=Path, help='Extra assets directory, including MT-32 ROMs when selected')
    p.add_argument('--seconds', type=int, default=8)
    a = p.parse_args()
    a.exe = a.exe.resolve(strict=True)
    a.data = a.data.resolve(strict=True)
    a.root = a.root.resolve()
    if not 2 <= a.seconds <= 30:
        p.error('--seconds must be between 2 and 30')
    repo = Path(__file__).resolve().parents[2]
    c = Client(a.exe, a.root, a.extra or repo / 'dists/engine-data', capture_audio=True)
    try:
        # Rejection happens before launch; the same controller remains usable.
        rejected = c.command('launch', path=str(a.data), platform='macintosh',
                             game=a.game, engine='sci', music_driver='windows', check=False)
        assert not rejected['ok'] and rejected['error'] == 'invalid_music_driver', rejected
        c.launch(a.data, 'macintosh', game=a.game, engine='sci', music_driver=a.music_driver)
        time.sleep(a.seconds)
        state = c.command('inspect')['adapter']
        expected = {'adlib': 5, 'mac_sci_authentic': 13, 'mac_sci_enhanced': 14, 'mt32': 17,
                    'mac_sci_enhanced_stereo': 15, 'auto': 15 if a.game == 'castlebrain' else 14}
        assert state['music_type'] == expected[a.music_driver] and state['sound']['ok'], state
        c.close()
    except BaseException:
        c.abort()
        raise
    capture = a.root / 'audio.raw'
    raw = capture.read_bytes()
    samples = array.array('h', raw)
    nonzero = sum(v != 0 for v in samples)
    # Hoyle II starts with sound disabled by its scripts. Silence is valid there.
    if state['sound']['enabled'] and a.game != 'hoyle2':
        assert nonzero > 0
    before = hashlib.sha256(raw).hexdigest()
    guard = subprocess.run([str(a.exe), '--test-cli', f'--test-root={a.root}',
                            '--test-audio=record'], input='', capture_output=True, text=True, timeout=15)
    assert guard.returncode == 64 and 'audio_capture_exists' in guard.stdout, guard
    assert hashlib.sha256(capture.read_bytes()).hexdigest() == before
    print(json.dumps({'game': a.game, 'music_type': state['music_type'],
                      'enabled': state['sound']['enabled'], 'bytes': len(raw),
                      'nonzero_samples': nonzero, 'exit_code': c.process.returncode,
                      'existing_capture_preserved': True}))


if __name__ == '__main__':
    main()
